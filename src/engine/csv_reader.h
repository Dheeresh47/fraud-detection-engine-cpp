#pragma once
#include "transaction.h"
#include <istream>
#include <vector>

namespace fraud
{
struct CsvResult
{
    std::vector<Transaction> rows;
    std::vector<int> badLines; // 1-based line numbers that could not be parsed
};

// Expects a header line, then user_id,device_id,ip,amount,timestamp.
CsvResult readCsv(std::istream &in);
} // namespace fraud
