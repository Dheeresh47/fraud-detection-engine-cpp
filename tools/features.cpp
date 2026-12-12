// Replays a labelled CSV through the engine and writes the features the engine computed, so the
// model is trained on exactly the numbers it will see when serving.
// Input : user_id,device_id,ip,amount,timestamp,is_fraud
// Output: <features...>,rule_flagged,is_fraud
#include "fraud_engine.h"
#include <iostream>
#include <sstream>

int main()
{
    fraud::Engine engine;
    for (const char *name : fraud::FEATURE_NAMES)
        std::cout << name << ",";
    std::cout << "rule_flagged,is_fraud\n";

    std::string line;
    std::getline(std::cin, line); // header
    while (std::getline(std::cin, line))
    {
        std::istringstream in(line);
        std::string user, device, ip, amount, time, label;
        std::getline(in, user, ',');
        std::getline(in, device, ',');
        std::getline(in, ip, ',');
        std::getline(in, amount, ',');
        std::getline(in, time, ',');
        std::getline(in, label, ',');
        try
        {
            const auto d = engine.process({std::stoi(user), device, ip, std::stoll(amount), std::stoll(time)});
            for (double value : d.features)
                std::cout << value << ",";
            std::cout << (d.decision != "ALLOW") << "," << std::stoi(label) << "\n";
        }
        catch (const std::exception &e)
        {
            std::cerr << "Bad row: " << line << " (" << e.what() << ")\n";
            return 1;
        }
    }
    return 0;
}
