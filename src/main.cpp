// Command-line runner: scores a CSV of transactions and explains each decision.
#include "csv_reader.h"
#include "fraud_engine.h"
#include <fstream>
#include <iostream>

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "data/sample_transactions.csv";
    std::ifstream file(path);
    if (!file)
    {
        std::cerr << "Could not open " << path << "\n";
        return 1;
    }

    const auto csv = fraud::readCsv(file);
    for (int line : csv.badLines)
        std::cerr << "Skipped malformed line " << line << "\n";

    fraud::Engine engine;
    int total = 0, flagged = 0;
    for (const auto &t : csv.rows)
    {
        if (const auto error = fraud::validate(t); !error.empty())
        {
            std::cerr << "Skipped transaction for user " << t.user_id << ": " << error << "\n";
            continue;
        }
        const auto d = engine.process(t);
        ++total;
        flagged += d.decision != "ALLOW";
        std::cout << "User " << t.user_id << " | Rs " << t.amount << " | risk " << d.finalRisk << " | " << d.decision
                  << "\n";
        for (const auto &signal : d.signals)
            std::cout << "    +" << signal.points << "  " << signal.label << "\n";
    }
    std::cout << "\nTransactions: " << total << "  Flagged: " << flagged << "\n";
    return total > 0 ? 0 : 1;
}
