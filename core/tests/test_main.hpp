#pragma once
// Tiny self-contained test harness so the core builds with zero extra dependencies.

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace dplc_test {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

}  // namespace dplc_test

#define DPLC_CONCAT2(a, b) a##b
#define DPLC_CONCAT(a, b) DPLC_CONCAT2(a, b)
#define TEST(name)                                                                       \
    static void name();                                                                  \
    static ::dplc_test::Registrar DPLC_CONCAT(reg_, name)(#name, name);                  \
    static void name()

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);              \
            ++::dplc_test::failures();                                                   \
        }                                                                                \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                            \
    do {                                                                                 \
        const double _a = (a), _b = (b);                                                 \
        if (std::fabs(_a - _b) > (eps)) {                                                \
            std::printf("    FAIL %s:%d: %s = %g, expected %g\n", __FILE__, __LINE__, #a, \
                        _a, _b);                                                         \
            ++::dplc_test::failures();                                                   \
        }                                                                                \
    } while (0)
