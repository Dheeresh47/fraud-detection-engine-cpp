#pragma once
#include <string>

namespace fraud
{
struct Transaction
{
    int user_id = 0;
    std::string device_id;
    std::string ip;
    long long amount = 0;    // rupees
    long long timestamp = 0; // seconds since the Unix epoch
};
} // namespace fraud
