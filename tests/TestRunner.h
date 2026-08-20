#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace testing {

inline int& FailureCount() { static int n = 0; return n; }
inline int& CheckCount()   { static int n = 0; return n; }

inline void ReportFailure(const char* file, int line, const char* expr) {
    ++FailureCount();
    std::printf("  FAIL %s:%d  %s\n", file, line, expr);
}

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& Registry() { static std::vector<TestCase> r; return r; }

struct Registrar {
    Registrar(const char* name, void (*fn)()) { Registry().push_back({name, fn}); }
};

inline int RunAll() {
    for (const auto& t : Registry()) {
        int before = FailureCount();
        std::printf("[ RUN ] %s\n", t.name);
        t.fn();
        if (FailureCount() == before) {
            std::printf("[  OK ] %s\n", t.name);
        } else {
            std::printf("[FAILED] %s\n", t.name);
        }
    }
    std::printf("\n%d checks, %d failures\n", CheckCount(), FailureCount());
    return FailureCount() == 0 ? 0 : 1;
}

}  // namespace testing

#define TEST(name)                                                        \
    static void name();                                                   \
    static testing::Registrar name##_registrar(#name, name);              \
    static void name()

#define CHECK(expr)                                                       \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!(expr)) testing::ReportFailure(__FILE__, __LINE__, #expr);   \
    } while (0)

#define CHECK_EQ(a, b)                                                    \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!((a) == (b))) testing::ReportFailure(__FILE__, __LINE__, #a " == " #b); \
    } while (0)

#define CHECK_LT(a, b)                                                    \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!((a) < (b))) testing::ReportFailure(__FILE__, __LINE__, #a " < " #b); \
    } while (0)
