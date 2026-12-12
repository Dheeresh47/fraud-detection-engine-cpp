#pragma once
#include "transaction.h"
#include <array>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fraud
{
namespace config
{
constexpr long long ABSOLUTE_LIMIT = 80000;
constexpr std::size_t VELOCITY_LIMIT = 3; // more than this inside the window is "high velocity"
constexpr long long WINDOW_SECONDS = 120;
constexpr long long COOLDOWN_SECONDS = 600;
constexpr double DECAY = 0.9;
constexpr double COOLDOWN_DECAY = 0.7;
constexpr int CHALLENGE_AT = 50;
constexpr int BLOCK_AT = 80;
constexpr std::size_t MAX_TEXT = 64;
constexpr long long MAX_AMOUNT = 1'000'000'000;
} // namespace config

struct Rule
{
    const char *code;
    const char *label;
    int points;
};

// Every rule the engine can raise. The API serves this list to the dashboard.
const std::vector<Rule> &rules();

struct Signal
{
    std::string code;
    std::string label;
    int points;
};

constexpr std::size_t FEATURE_COUNT = 8;
using Features = std::array<double, FEATURE_COUNT>;
extern const std::array<const char *, FEATURE_COUNT> FEATURE_NAMES;

struct Decision
{
    int ruleRisk = 0;  // points raised by this transaction alone
    int modelRisk = 0; // shadow model, 0-100; never changes the decision
    int finalRisk = 0; // ruleRisk plus risk carried over from earlier, 0-100
    std::string decision;
    std::vector<Signal> signals; // their points add up to finalRisk (before the cap)
    Features features{};
};

// Returns an empty string when the transaction is valid.
std::string validate(const Transaction &t);

class Engine
{
public:
    Decision process(const Transaction &t); // throws std::invalid_argument
    void confirmLegit(const Transaction &t);
    void confirmFraud(const Transaction &t);

private:
    struct User
    {
        long long total = 0;
        long long count = 0;
        std::unordered_set<std::string> devices;
        std::unordered_set<std::string> ips;
        std::deque<long long> recent; // timestamps inside the velocity window
        int risk = 0;
        long long lastSeen = 0;
    };

    void trust(User &user, const Transaction &t);

    std::unordered_map<int, User> users_;
    std::unordered_map<std::string, std::unordered_set<int>> deviceUsers_;
    std::unordered_set<std::string> fraudDevices_;
};
} // namespace fraud
