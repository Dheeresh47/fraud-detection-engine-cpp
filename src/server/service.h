// The application layer: owns the fraud engine and the database, and speaks JSON.
#pragma once
#include "fraud_engine.h"
#include <cstdint>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <random>
#include <stdexcept>
#include <string>

struct sqlite3;

namespace fraud
{
using Json = nlohmann::json;

struct ApiError : std::runtime_error
{
    int status;
    ApiError(int code, const std::string &message) : std::runtime_error(message), status(code) {}
};

class Service
{
public:
    Service(const std::string &databasePath, std::string metricsPath);
    ~Service();
    Service(const Service &) = delete;
    Service &operator=(const Service &) = delete;

    Json score(const Json &body);
    Json review(std::int64_t id, const Json &body);
    Json simulate(const Json &body);
    Json reset();

    Json transaction(std::int64_t id);
    Json transactions(const std::string &decision, int limit);
    Json cases();
    Json stats();
    Json graph();
    Json rulesList() const;
    Json model() const;

private:
    void createSchema();
    void replay();
    Json record(const Transaction &t, const std::string &scenario);
    Json findTransaction(std::int64_t id);

    sqlite3 *db_ = nullptr;
    std::string metricsPath_;
    std::unique_ptr<Engine> engine_;
    std::mt19937 random_{std::random_device{}()};
    std::mutex mutex_; // one engine and one connection, so requests take turns
};
} // namespace fraud
