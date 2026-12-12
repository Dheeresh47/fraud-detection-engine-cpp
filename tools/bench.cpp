// Measures how many payments per second the engine can score on one core.
// This times the engine alone: no HTTP, no database.
#include "fraud_engine.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <vector>

int main()
{
    constexpr int COUNT = 1'000'000, USERS = 50'000;
    std::mt19937 random(42);
    std::vector<fraud::Transaction> payments;
    payments.reserve(COUNT);
    for (int i = 0; i < COUNT; ++i)
    {
        const int user = 1 + random() % USERS;
        payments.push_back({user, "device-" + std::to_string(user * 2 + random() % 2),
                            "ip-" + std::to_string(user * 2 + random() % 2),
                            static_cast<long long>(100 + random() % 5000), 1'700'000'000LL + i});
    }

    fraud::Engine engine;
    std::vector<double> micros;
    micros.reserve(COUNT);
    const auto begin = std::chrono::steady_clock::now();
    for (const auto &t : payments)
    {
        const auto start = std::chrono::steady_clock::now();
        engine.process(t);
        micros.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count());
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    std::sort(micros.begin(), micros.end());
    std::cout << "Payments: " << COUNT << "  Users: " << USERS << "\n"
              << "Throughput: " << static_cast<long long>(COUNT / seconds) << " per second\n"
              << "Latency p50: " << micros[COUNT / 2] << " us  p99: " << micros[COUNT * 99 / 100] << " us\n";
}
