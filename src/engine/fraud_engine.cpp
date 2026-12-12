#include "fraud_engine.h"
#include "model_weights.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace fraud
{
namespace
{
const Rule HIGH_AMOUNT{"HIGH_AMOUNT", "Amount is over 3x the user's average", 40};
const Rule ABSOLUTE_LIMIT{"ABSOLUTE_LIMIT", "Amount is over the Rs 80,000 limit", 50};
const Rule VELOCITY{"VELOCITY", "More than 3 transactions in 2 minutes", 30};
const Rule NEW_DEVICE{"NEW_DEVICE", "Device not seen for this user", 20};
const Rule NEW_IP{"NEW_IP", "IP address not seen for this user", 15};
const Rule AMOUNT_SPIKE{"AMOUNT_SPIKE", "Amount is over 2x the average of 3+ payments", 25};
const Rule SHARED_DEVICE{"SHARED_DEVICE", "Device already used by 2 or more other accounts", 35};
const Rule KNOWN_FRAUD_DEVICE{"KNOWN_FRAUD_DEVICE", "Device was confirmed as fraud by an analyst", 80};
const Rule RECENT_RISK{"RECENT_RISK", "Risk carried over from this user's recent activity", 0};

double modelProbability(const Features &x)
{
    double z = model::BIAS;
    for (std::size_t i = 0; i < FEATURE_COUNT; ++i)
        z += model::WEIGHT[i] * (x[i] - model::MEAN[i]) / model::SCALE[i];
    return 1.0 / (1.0 + std::exp(-z));
}
} // namespace

const std::array<const char *, FEATURE_COUNT> FEATURE_NAMES{
    "log_amount", "log_amount_vs_average", "payments_in_window", "new_device",
    "new_ip",     "other_users_on_device", "log_history_length", "log_seconds_since_last"};

const std::vector<Rule> &rules()
{
    static const std::vector<Rule> all{HIGH_AMOUNT,  ABSOLUTE_LIMIT, VELOCITY,          NEW_DEVICE, NEW_IP,
                                       AMOUNT_SPIKE, SHARED_DEVICE,  KNOWN_FRAUD_DEVICE};
    return all;
}

std::string validate(const Transaction &t)
{
    if (t.user_id <= 0)
        return "user_id must be a positive integer";
    if (t.device_id.empty() || t.device_id.size() > config::MAX_TEXT)
        return "device_id must be 1-64 characters";
    if (t.ip.empty() || t.ip.size() > config::MAX_TEXT)
        return "ip must be 1-64 characters";
    if (t.amount <= 0 || t.amount > config::MAX_AMOUNT)
        return "amount must be between 1 and 1000000000";
    if (t.timestamp <= 0)
        return "timestamp must be positive";
    return "";
}

Decision Engine::process(const Transaction &t)
{
    if (const auto error = validate(t); !error.empty())
        throw std::invalid_argument(error);

    User &user = users_[t.user_id];
    Decision result;

    auto raise = [&result](const Rule &rule) {
        result.signals.push_back({rule.code, rule.label, rule.points});
        result.ruleRisk += rule.points;
    };

    // Risk left over from earlier payments fades with each payment, faster after a quiet spell.
    int carried = 0;
    if (user.lastSeen != 0)
    {
        double risk = user.risk;
        if (t.timestamp - user.lastSeen > config::COOLDOWN_SECONDS)
            risk *= config::COOLDOWN_DECAY;
        carried = static_cast<int>(risk * config::DECAY);
    }

    const double average = user.count > 0 ? static_cast<double>(user.total) / user.count : 0;
    if (user.count > 0 && t.amount > average * 3)
        raise(HIGH_AMOUNT);
    if (t.amount > config::ABSOLUTE_LIMIT)
        raise(ABSOLUTE_LIMIT);

    // Sliding window: drop timestamps that have aged out, then count this payment.
    while (!user.recent.empty() && t.timestamp - user.recent.front() > config::WINDOW_SECONDS)
        user.recent.pop_front();
    user.recent.push_back(t.timestamp);
    if (user.recent.size() > config::VELOCITY_LIMIT)
        raise(VELOCITY);

    const bool newDevice = !user.devices.empty() && !user.devices.count(t.device_id);
    const bool newIp = !user.ips.empty() && !user.ips.count(t.ip);
    if (newDevice)
        raise(NEW_DEVICE);
    if (newIp)
        raise(NEW_IP);
    if (user.count >= 3 && t.amount > average * 2)
        raise(AMOUNT_SPIKE);

    auto &accounts = deviceUsers_[t.device_id];
    const std::size_t others = accounts.size() - accounts.count(t.user_id);
    if (others >= 2 && !accounts.count(t.user_id))
        raise(SHARED_DEVICE);
    if (fraudDevices_.count(t.device_id))
        raise(KNOWN_FRAUD_DEVICE);

    const long long gap = user.lastSeen != 0 ? std::max(0LL, t.timestamp - user.lastSeen) : 30LL * 86400;
    result.features = {std::log10(static_cast<double>(t.amount)),
                       average > 0 ? std::log(t.amount / average) : 0.0,
                       static_cast<double>(std::min<std::size_t>(user.recent.size(), 20)),
                       newDevice ? 1.0 : 0.0,
                       newIp ? 1.0 : 0.0,
                       static_cast<double>(std::min<std::size_t>(others, 10)),
                       std::log1p(static_cast<double>(user.count)),
                       std::log1p(static_cast<double>(gap))};
    result.modelRisk = model::TRAINED ? static_cast<int>(std::lround(100 * modelProbability(result.features))) : 0;

    if (carried > 0)
        result.signals.push_back({RECENT_RISK.code, RECENT_RISK.label, carried});
    result.finalRisk = std::min(100, carried + result.ruleRisk);
    result.decision = result.finalRisk >= config::BLOCK_AT       ? "BLOCK"
                      : result.finalRisk >= config::CHALLENGE_AT ? "CHALLENGE"
                                                                 : "ALLOW";

    // Every attempt counts towards account sharing, but only an allowed payment
    // may change what the engine treats as normal for this user.
    accounts.insert(t.user_id);
    user.risk = result.finalRisk;
    user.lastSeen = t.timestamp;
    if (result.decision == "ALLOW")
        trust(user, t);
    return result;
}

void Engine::trust(User &user, const Transaction &t)
{
    user.total += t.amount;
    ++user.count;
    user.devices.insert(t.device_id);
    user.ips.insert(t.ip);
}

void Engine::confirmLegit(const Transaction &t)
{
    User &user = users_[t.user_id];
    trust(user, t);
    user.risk = 0;
    fraudDevices_.erase(t.device_id);
}

void Engine::confirmFraud(const Transaction &t) { fraudDevices_.insert(t.device_id); }
} // namespace fraud
