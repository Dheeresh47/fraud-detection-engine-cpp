#include "check.h"
#include "csv_reader.h"
#include "fraud_engine.h"
#include <sstream>
#include <stdexcept>

using namespace fraud;

namespace
{
Transaction txn(int user, const std::string &device, const std::string &ip, long long amount, long long time)
{
    return {user, device, ip, amount, time};
}
bool has(const Decision &d, const std::string &code)
{
    for (const auto &s : d.signals)
        if (s.code == code)
            return true;
    return false;
}
bool rejects(Engine &e, const Transaction &t)
{
    try
    {
        e.process(t);
    }
    catch (const std::invalid_argument &)
    {
        return true;
    }
    return false;
}
} // namespace

TEST(first_transaction_is_allowed_with_no_signals)
{
    Engine e;
    const auto d = e.process(txn(1, "phone", "1.1.1.1", 1000, 1000));
    CHECK(d.decision == "ALLOW");
    CHECK(d.finalRisk == 0);
    CHECK(d.signals.empty());
}

TEST(new_device_and_ip_add_named_points)
{
    Engine e;
    e.process(txn(1, "phone", "1.1.1.1", 1000, 1000));
    const auto d = e.process(txn(1, "laptop", "2.2.2.2", 1000, 2000));
    CHECK(has(d, "NEW_DEVICE"));
    CHECK(has(d, "NEW_IP"));
    CHECK(d.ruleRisk == 35);
}

TEST(amount_over_absolute_limit_is_flagged)
{
    Engine e;
    const auto d = e.process(txn(1, "phone", "1.1.1.1", 80001, 1000));
    CHECK(has(d, "ABSOLUTE_LIMIT"));
    CHECK(d.decision == "CHALLENGE");
}

TEST(fourth_transaction_within_the_window_is_high_velocity)
{
    Engine e;
    for (int i = 0; i < 3; ++i)
        CHECK(!has(e.process(txn(1, "phone", "1.1.1.1", 100, 1000 + i)), "VELOCITY"));
    CHECK(has(e.process(txn(1, "phone", "1.1.1.1", 100, 1003)), "VELOCITY"));
    CHECK(!has(e.process(txn(1, "phone", "1.1.1.1", 100, 5000)), "VELOCITY"));
}

TEST(third_account_on_one_device_is_flagged)
{
    Engine e;
    e.process(txn(1, "kiosk", "1.1.1.1", 100, 1000));
    CHECK(!has(e.process(txn(2, "kiosk", "1.1.1.2", 100, 1001)), "SHARED_DEVICE"));
    CHECK(has(e.process(txn(3, "kiosk", "1.1.1.3", 100, 1002)), "SHARED_DEVICE"));
}

TEST(blocked_device_does_not_become_trusted)
{
    Engine e;
    e.process(txn(1, "phone", "1.1.1.1", 1000, 1000));
    CHECK(e.process(txn(1, "evil", "6.6.6.6", 200000, 2000)).decision == "BLOCK");
    const auto again = e.process(txn(1, "evil", "6.6.6.6", 200000, 9000));
    CHECK(has(again, "NEW_DEVICE"));
    CHECK(has(again, "NEW_IP"));
}

TEST(blocked_amount_does_not_raise_the_users_average)
{
    Engine e;
    e.process(txn(1, "phone", "1.1.1.1", 1000, 1000));
    e.process(txn(1, "evil", "6.6.6.6", 200000, 2000));
    CHECK(has(e.process(txn(1, "phone", "1.1.1.1", 4000, 100000)), "HIGH_AMOUNT"));
}

TEST(carried_risk_is_shown_as_a_signal)
{
    Engine e;
    e.process(txn(1, "phone", "1.1.1.1", 200000, 1000));
    const auto d = e.process(txn(1, "phone", "1.1.1.1", 100, 9000));
    CHECK(has(d, "RECENT_RISK"));
    int total = 0;
    for (const auto &s : d.signals)
        total += s.points;
    CHECK(d.finalRisk == (total > 100 ? 100 : total));
}

TEST(analyst_confirming_legit_trusts_the_device_and_clears_risk)
{
    Engine e;
    e.process(txn(1, "phone", "1.1.1.1", 1000, 1000));
    const auto flagged = txn(1, "newphone", "2.2.2.2", 90000, 2000);
    CHECK(e.process(flagged).decision == "BLOCK");
    e.confirmLegit(flagged);
    const auto d = e.process(txn(1, "newphone", "2.2.2.2", 1000, 9000));
    CHECK(d.decision == "ALLOW");
    CHECK(d.signals.empty());
}

TEST(analyst_confirming_fraud_marks_the_device_for_every_account)
{
    Engine e;
    const auto bad = txn(1, "evil", "6.6.6.6", 200000, 1000);
    e.process(bad);
    e.confirmFraud(bad);
    const auto d = e.process(txn(2, "evil", "7.7.7.7", 10, 2000));
    CHECK(has(d, "KNOWN_FRAUD_DEVICE"));
    CHECK(d.decision == "BLOCK");
}

TEST(invalid_transactions_are_rejected_without_changing_state)
{
    Engine e;
    CHECK(rejects(e, txn(1, "phone", "1.1.1.1", 0, 1000)));
    CHECK(rejects(e, txn(1, "", "1.1.1.1", 10, 1000)));
    CHECK(rejects(e, txn(1, "phone", "", 10, 1000)));
    CHECK(rejects(e, txn(0, "phone", "1.1.1.1", 10, 1000)));
    CHECK(rejects(e, txn(1, "phone", "1.1.1.1", 10, 0)));
    CHECK(rejects(e, txn(1, std::string(200, 'x'), "1.1.1.1", 10, 1000)));
    CHECK(e.process(txn(1, "other", "1.1.1.1", 10, 1000)).signals.empty());
}

TEST(csv_reader_skips_bad_rows_and_reports_their_line_numbers)
{
    std::istringstream in("user_id,device_id,ip,amount,timestamp\r\n"
                          "1,phone,1.1.1.1,500,1000\r\n"
                          "1,phone,1.1.1.1,abc,1001\n"
                          "1,phone\n"
                          "\n"
                          "2,ios,2.2.2.2,700,1002\n"
                          "2,ios,2.2.2.2,700xyz,1003\n");
    const auto result = readCsv(in);
    CHECK(result.rows.size() == 2);
    CHECK((result.badLines == std::vector<int>{3, 4, 7}));
    CHECK(result.rows[1].amount == 700);
}

int main() { return check::runAll(); }
