// A very small test harness, so the C++ tests need no third-party framework.
#pragma once
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace check
{
inline std::vector<std::pair<std::string, std::function<void()>>> &tests()
{
    static std::vector<std::pair<std::string, std::function<void()>>> all;
    return all;
}
inline int &failures()
{
    static int count = 0;
    return count;
}
struct Register
{
    Register(const char *name, std::function<void()> fn) { tests().emplace_back(name, std::move(fn)); }
};
inline int runAll()
{
    for (auto &[name, fn] : tests())
    {
        const int before = failures();
        try
        {
            fn();
        }
        catch (const std::exception &e)
        {
            std::cerr << "  unexpected exception: " << e.what() << "\n";
            ++failures();
        }
        std::cout << (failures() == before ? "ok   " : "FAIL ") << name << "\n";
    }
    std::cout << tests().size() << " tests, " << failures() << " failed checks\n";
    return failures() == 0 ? 0 : 1;
}
} // namespace check

#define TEST(name)                                       \
    static void name();                                  \
    static check::Register register_##name(#name, name); \
    static void name()

#define CHECK(condition)                                                                    \
    do                                                                                      \
    {                                                                                       \
        if (!(condition))                                                                   \
        {                                                                                   \
            std::cerr << "  " << __FILE__ << ":" << __LINE__ << " CHECK(" #condition ")\n"; \
            ++check::failures();                                                            \
        }                                                                                   \
    } while (0)
