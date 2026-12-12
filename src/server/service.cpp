#include "service.h"
#include "db.h"
#include "model_weights.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <limits>
#include <set>

namespace fraud
{
namespace
{
const std::string SELECT =
    "SELECT t.id, t.user_id, t.device_id, t.ip, t.amount, t.created_at, t.rule_risk, t.model_risk, "
    "t.final_risk, t.decision, t.signals, t.latency_us, t.scenario, r.verdict, r.note, r.reviewed_at "
    "FROM transactions t LEFT JOIN reviews r ON r.transaction_id = t.id";

Json toJson(const Statement &row)
{
    Json item{{"id", row.integer(0)},         {"user_id", row.integer(1)},    {"device_id", row.text(2)},
              {"ip", row.text(3)},            {"amount", row.integer(4)},     {"timestamp", row.integer(5)},
              {"rule_risk", row.integer(6)},  {"model_risk", row.integer(7)}, {"final_risk", row.integer(8)},
              {"decision", row.text(9)},      {"signals", Json::parse(row.text(10))},
              {"latency_us", row.real(11)},   {"scenario", row.text(12)},     {"review", nullptr}};
    if (!row.text(13).empty())
        item["review"] = {{"verdict", row.text(13)}, {"note", row.text(14)}, {"reviewed_at", row.integer(15)}};
    return item;
}

Json rows(Statement &statement)
{
    Json items = Json::array();
    while (statement.step())
        items.push_back(toJson(statement));
    return items;
}

void requireObject(const Json &body)
{
    if (!body.is_object())
        throw ApiError(400, "Body must be a JSON object");
}

long long integerField(const Json &body, const char *name)
{
    if (!body.contains(name) || !body[name].is_number_integer())
        throw ApiError(400, std::string(name) + " must be a whole number");
    const Json &value = body[name];
    if (value.is_number_unsigned() &&
        value.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<long long>::max()))
        throw ApiError(400, std::string(name) + " is out of range");
    return value.get<long long>();
}

std::string textField(const Json &body, const char *name)
{
    if (!body.contains(name) || !body[name].is_string())
        throw ApiError(400, std::string(name) + " must be text");
    return body[name].get<std::string>();
}
} // namespace

Service::Service(const std::string &databasePath, std::string metricsPath)
    : metricsPath_(std::move(metricsPath)), engine_(std::make_unique<Engine>())
{
    if (sqlite3_open(databasePath.c_str(), &db_) != SQLITE_OK)
    {
        const std::string message = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        throw std::runtime_error("Cannot open database: " + message);
    }
    execute(db_, "PRAGMA foreign_keys = ON; PRAGMA journal_mode = WAL;");
    createSchema();
    replay();
}

Service::~Service() { sqlite3_close(db_); }

void Service::createSchema()
{
    execute(db_, R"sql(
        CREATE TABLE IF NOT EXISTS transactions (
            id         INTEGER PRIMARY KEY AUTOINCREMENT,
            user_id    INTEGER NOT NULL CHECK (user_id > 0),
            device_id  TEXT    NOT NULL,
            ip         TEXT    NOT NULL,
            amount     INTEGER NOT NULL CHECK (amount > 0),
            created_at INTEGER NOT NULL,
            rule_risk  INTEGER NOT NULL,
            model_risk INTEGER NOT NULL,
            final_risk INTEGER NOT NULL,
            decision   TEXT    NOT NULL CHECK (decision IN ('ALLOW', 'CHALLENGE', 'BLOCK')),
            signals    TEXT    NOT NULL,
            latency_us REAL    NOT NULL,
            scenario   TEXT    NOT NULL DEFAULT ''
        );
        CREATE INDEX IF NOT EXISTS transactions_by_decision ON transactions (decision, id);
        CREATE INDEX IF NOT EXISTS transactions_by_user ON transactions (user_id, id);
        CREATE INDEX IF NOT EXISTS transactions_by_device ON transactions (device_id, user_id);

        -- The audit log of analyst verdicts. Rows can be added, never changed or removed.
        CREATE TABLE IF NOT EXISTS reviews (
            id                   INTEGER PRIMARY KEY AUTOINCREMENT,
            transaction_id       INTEGER NOT NULL UNIQUE REFERENCES transactions (id),
            verdict              TEXT    NOT NULL CHECK (verdict IN ('fraud', 'legit')),
            note                 TEXT    NOT NULL DEFAULT '',
            after_transaction_id INTEGER NOT NULL,
            reviewed_at          INTEGER NOT NULL
        );
        CREATE TRIGGER IF NOT EXISTS reviews_no_update BEFORE UPDATE ON reviews
        BEGIN SELECT RAISE(ABORT, 'reviews are append-only'); END;
        CREATE TRIGGER IF NOT EXISTS reviews_no_delete BEFORE DELETE ON reviews
        BEGIN SELECT RAISE(ABORT, 'reviews are append-only'); END;
    )sql");
}

// The engine keeps its state in memory. After a restart it is rebuilt by feeding it the stored
// payments in their original order, applying each analyst verdict at the point it was given.
void Service::replay()
{
    auto fromRow = [](const Statement &row, int first) {
        return Transaction{static_cast<int>(row.integer(first)), row.text(first + 1), row.text(first + 2),
                           row.integer(first + 3), row.integer(first + 4)};
    };
    Statement verdicts(db_, "SELECT r.after_transaction_id, r.verdict, t.user_id, t.device_id, t.ip, t.amount, "
                            "t.created_at FROM reviews r JOIN transactions t ON t.id = r.transaction_id ORDER BY r.id");
    bool pending = verdicts.step();

    Statement payments(db_, "SELECT id, user_id, device_id, ip, amount, created_at FROM transactions ORDER BY id");
    while (payments.step())
    {
        engine_->process(fromRow(payments, 1));
        while (pending && verdicts.integer(0) <= payments.integer(0))
        {
            const Transaction reviewed = fromRow(verdicts, 2);
            if (verdicts.text(1) == "legit")
                engine_->confirmLegit(reviewed);
            else
                engine_->confirmFraud(reviewed);
            pending = verdicts.step();
        }
    }
}

Json Service::record(const Transaction &t, const std::string &scenario)
{
    const auto started = std::chrono::steady_clock::now();
    const Decision d = engine_->process(t);
    const std::chrono::duration<double, std::micro> latency = std::chrono::steady_clock::now() - started;

    Json signals = Json::array();
    for (const auto &s : d.signals)
        signals.push_back({{"code", s.code}, {"label", s.label}, {"points", s.points}});

    Statement insert(db_, "INSERT INTO transactions (user_id, device_id, ip, amount, created_at, rule_risk, "
                          "model_risk, final_risk, decision, signals, latency_us, scenario) "
                          "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    insert.bind(static_cast<long long>(t.user_id)).bind(t.device_id).bind(t.ip).bind(t.amount).bind(t.timestamp);
    insert.bind(static_cast<long long>(d.ruleRisk)).bind(static_cast<long long>(d.modelRisk));
    insert.bind(static_cast<long long>(d.finalRisk)).bind(d.decision).bind(signals.dump());
    insert.bind(latency.count()).bind(scenario);
    insert.step();
    return findTransaction(sqlite3_last_insert_rowid(db_));
}

Json Service::findTransaction(std::int64_t id)
{
    Statement query(db_, SELECT + " WHERE t.id = ?");
    query.bind(static_cast<long long>(id));
    if (!query.step())
        throw ApiError(404, "No such transaction");
    return toJson(query);
}

Json Service::score(const Json &body)
{
    requireObject(body);
    const long long user = integerField(body, "user_id");
    if (user <= 0 || user > std::numeric_limits<int>::max())
        throw ApiError(400, "user_id must be a positive integer");

    const long long when =
        body.contains("timestamp") ? integerField(body, "timestamp") : static_cast<long long>(std::time(nullptr));
    const Transaction t{static_cast<int>(user), textField(body, "device_id"), textField(body, "ip"),
                        integerField(body, "amount"), when};
    if (const auto error = validate(t); !error.empty())
        throw ApiError(400, error);

    std::lock_guard<std::mutex> lock(mutex_);
    return record(t, "");
}

Json Service::review(std::int64_t id, const Json &body)
{
    requireObject(body);
    const std::string verdict = textField(body, "verdict");
    if (verdict != "fraud" && verdict != "legit")
        throw ApiError(400, "verdict must be 'fraud' or 'legit'");
    const std::string note = body.contains("note") ? textField(body, "note") : "";
    if (note.size() > 500)
        throw ApiError(400, "note must be at most 500 characters");

    std::lock_guard<std::mutex> lock(mutex_);
    const Json item = findTransaction(id);
    if (item["decision"] == "ALLOW")
        throw ApiError(409, "Only challenged or blocked payments are reviewed");
    if (!item["review"].is_null())
        throw ApiError(409, "This payment has already been reviewed");

    Statement insert(db_, "INSERT INTO reviews (transaction_id, verdict, note, after_transaction_id, reviewed_at) "
                          "VALUES (?, ?, ?, (SELECT MAX(id) FROM transactions), ?)");
    insert.bind(static_cast<long long>(id)).bind(verdict).bind(note).bind(static_cast<long long>(std::time(nullptr)));
    insert.step();

    const Transaction t{item["user_id"], item["device_id"], item["ip"], item["amount"], item["timestamp"]};
    if (verdict == "legit")
        engine_->confirmLegit(t);
    else
        engine_->confirmFraud(t);
    return findTransaction(id);
}

Json Service::simulate(const Json &body)
{
    requireObject(body);
    const std::string scenario = textField(body, "scenario");
    if (scenario != "normal" && scenario != "account_takeover" && scenario != "card_testing" && scenario != "mule_ring")
        throw ApiError(400, "Unknown scenario");

    std::lock_guard<std::mutex> lock(mutex_);
    auto between = [this](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random_); };
    auto address = [&] {
        return std::to_string(between(11, 223)) + "." + std::to_string(between(0, 255)) + "." +
               std::to_string(between(0, 255)) + "." + std::to_string(between(1, 254));
    };
    auto device = [&](const char *kind) { return std::string(kind) + "-" + std::to_string(between(100000, 999999)); };

    Statement next(db_, "SELECT COALESCE(MAX(user_id), 1000) + 1 FROM transactions");
    next.step();
    const int user = static_cast<int>(std::min<long long>(next.integer(0), std::numeric_limits<int>::max() - 10));
    const long long now = std::time(nullptr);

    Json items = Json::array();
    auto pay = [&](int who, const std::string &dev, const std::string &ip, int amount, long long when) {
        items.push_back(record({who, dev, ip, amount, when}, scenario));
    };
    // A few days of ordinary payments, so the engine knows what "normal" looks like for this user.
    auto history = [&](int who, const std::string &dev, const std::string &ip, int payments) {
        for (int i = payments; i > 0; --i)
            pay(who, dev, ip, between(400, 4000), now - i * 86400LL - between(0, 3600));
    };

    if (scenario == "normal")
    {
        const std::string dev = device("android"), ip = address();
        history(user, dev, ip, 6);
        pay(user, dev, ip, between(400, 4000), now);
    }
    else if (scenario == "account_takeover")
    {
        history(user, device("iphone"), address(), 4);
        const std::string dev = device("windows"), ip = address();
        pay(user, dev, ip, between(30000, 60000), now);
        pay(user, dev, ip, between(120000, 200000), now + 40);
    }
    else if (scenario == "card_testing")
    {
        history(user, device("android"), address(), 3);
        const std::string dev = device("emulator"), ip = address();
        for (int i = 0; i < 7; ++i)
            pay(user, dev, ip, between(10, 99), now + i * 5);
    }
    else // mule_ring: separate accounts that all pay out from one device
    {
        const std::string shared = device("android");
        for (int i = 0; i < 5; ++i)
        {
            const std::string own = device("iphone"), ip = address();
            history(user + i, own, ip, 2);
            pay(user + i, shared, ip, between(15000, 40000), now + i * 30);
        }
    }
    return {{"items", items}};
}

Json Service::reset()
{
    std::lock_guard<std::mutex> lock(mutex_);
    execute(db_, "BEGIN; DROP TABLE reviews; DROP TABLE transactions; COMMIT;");
    createSchema();
    engine_ = std::make_unique<Engine>();
    return {{"ok", true}};
}

Json Service::transaction(std::int64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Json item = findTransaction(id);
    Statement history(db_, SELECT + " WHERE t.user_id = ? AND t.id < ? ORDER BY t.id DESC LIMIT 8");
    history.bind(item["user_id"].get<long long>()).bind(static_cast<long long>(id));
    item["history"] = rows(history);
    return item;
}

Json Service::transactions(const std::string &decision, int limit)
{
    if (!decision.empty() && decision != "ALLOW" && decision != "CHALLENGE" && decision != "BLOCK")
        throw ApiError(400, "decision must be ALLOW, CHALLENGE or BLOCK");
    std::lock_guard<std::mutex> lock(mutex_);
    Statement query(db_, SELECT + (decision.empty() ? "" : " WHERE t.decision = ?") + " ORDER BY t.id DESC LIMIT ?");
    if (!decision.empty())
        query.bind(decision);
    query.bind(static_cast<long long>(std::clamp(limit, 1, 500)));
    return {{"items", rows(query)}};
}

Json Service::cases()
{
    std::lock_guard<std::mutex> lock(mutex_);
    Statement query(db_, SELECT + " WHERE t.decision <> 'ALLOW' AND r.id IS NULL "
                                  "ORDER BY t.final_risk DESC, t.amount DESC, t.id DESC LIMIT 200");
    return {{"items", rows(query)}};
}

Json Service::stats()
{
    std::lock_guard<std::mutex> lock(mutex_);
    Statement totals(db_, "SELECT COUNT(*), "
                          "COALESCE(SUM(decision = 'ALLOW'), 0), COALESCE(SUM(decision = 'CHALLENGE'), 0), "
                          "COALESCE(SUM(decision = 'BLOCK'), 0), "
                          "COALESCE(SUM(CASE WHEN decision = 'BLOCK' THEN amount END), 0), "
                          "COALESCE(AVG(latency_us), 0) FROM transactions");
    totals.step();
    Json result{{"total", totals.integer(0)},          {"allowed", totals.integer(1)},
                {"challenged", totals.integer(2)},     {"blocked", totals.integer(3)},
                {"blocked_amount", totals.integer(4)}, {"avg_latency_us", totals.real(5)}};

    Statement verdicts(db_, "SELECT COALESCE(SUM(verdict = 'fraud'), 0), COALESCE(SUM(verdict = 'legit'), 0) "
                            "FROM reviews");
    verdicts.step();
    result["confirmed_fraud"] = verdicts.integer(0);
    result["confirmed_legit"] = verdicts.integer(1);

    Statement signals(db_, "SELECT json_extract(s.value, '$.code'), json_extract(s.value, '$.label'), COUNT(*) "
                           "FROM transactions t, json_each(t.signals) s GROUP BY 1, 2 ORDER BY 3 DESC, 1");
    result["signals"] = Json::array();
    while (signals.step())
        result["signals"].push_back(
            {{"code", signals.text(0)}, {"label", signals.text(1)}, {"count", signals.integer(2)}});
    return result;
}

// Accounts that are linked because they used the same device.
Json Service::graph()
{
    std::lock_guard<std::mutex> lock(mutex_);
    Statement query(db_, R"sql(
        WITH shared AS (
            SELECT device_id FROM transactions GROUP BY device_id
            HAVING COUNT(DISTINCT user_id) > 1 ORDER BY MAX(id) DESC LIMIT 6
        )
        SELECT t.device_id, t.user_id, MAX(t.final_risk), COUNT(*), SUM(t.amount)
        FROM transactions t JOIN shared s ON s.device_id = t.device_id
        GROUP BY t.device_id, t.user_id ORDER BY t.device_id, t.user_id
    )sql");

    Json nodes = Json::array(), edges = Json::array();
    std::set<std::string> seen;
    while (query.step())
    {
        const std::string device = "d:" + query.text(0);
        const std::string user = "u:" + std::to_string(query.integer(1));
        if (seen.insert(device).second)
            nodes.push_back({{"id", device}, {"type", "device"}, {"label", query.text(0)}});
        if (seen.insert(user).second)
            nodes.push_back({{"id", user}, {"type", "user"}, {"label", std::to_string(query.integer(1))}});
        edges.push_back({{"source", user},
                         {"target", device},
                         {"risk", query.integer(2)},
                         {"payments", query.integer(3)},
                         {"amount", query.integer(4)}});
    }
    return {{"nodes", nodes}, {"edges", edges}};
}

Json Service::rulesList() const
{
    Json list = Json::array();
    for (const auto &rule : rules())
        list.push_back({{"code", rule.code}, {"label", rule.label}, {"points", rule.points}});
    return {{"rules", list},
            {"challenge_at", config::CHALLENGE_AT},
            {"block_at", config::BLOCK_AT},
            {"decay", config::DECAY},
            {"cooldown_decay", config::COOLDOWN_DECAY},
            {"cooldown_seconds", config::COOLDOWN_SECONDS}};
}

Json Service::model() const
{
    Json result{{"trained", model::TRAINED}, {"weights", Json::array()}, {"metrics", nullptr}};
    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
        result["weights"].push_back({{"feature", FEATURE_NAMES[i]}, {"weight", model::WEIGHT[i]}});
    if (std::ifstream file(metricsPath_); file)
    {
        const Json metrics = Json::parse(file, nullptr, false);
        if (!metrics.is_discarded())
            result["metrics"] = metrics;
    }
    return result;
}
} // namespace fraud
