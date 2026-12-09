#pragma once

// Tiny self-written test framework (no downloads).
//   TEST_CASE(name) { CHECK(expr); CHECK_EQ(a, b); CHECK_THROWS(expr, Type); }
// test_main.cpp runs every registered test and prints "N tests, M checks, F failures".
// Exit code = number of failed tests, capped at 255.

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace mtest {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Stats {
    int checks = 0;
    int failedChecks = 0;
    int currentTestFailures = 0;
};

inline Stats& stats() {
    static Stats s;
    return s;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline void fail(const char* file, int line, const std::string& message) {
    ++stats().failedChecks;
    ++stats().currentTestFailures;
    std::cout << "    FAIL " << file << ":" << line << ": " << message << "\n";
}

template <typename T>
std::string show(const T& v) {
    std::ostringstream o;
    o << v;
    return o.str();
}
inline std::string show(const std::string& v) { return "\"" + v + "\""; }
inline std::string show(const char* v) { return v ? "\"" + std::string(v) + "\"" : "null"; }
inline std::string show(bool v) { return v ? "true" : "false"; }

}  // namespace mtest

#define MTEST_CONCAT_(a, b) a##b
#define MTEST_CONCAT(a, b) MTEST_CONCAT_(a, b)

#define TEST_CASE(name)                                                      \
    static void name();                                                      \
    static const ::mtest::Registrar MTEST_CONCAT(name, _registrar)(#name, &name); \
    static void name()

#define CHECK(expr)                                                  \
    do {                                                             \
        ++::mtest::stats().checks;                                   \
        if (!(expr)) ::mtest::fail(__FILE__, __LINE__, "CHECK(" #expr ")"); \
    } while (0)

#define CHECK_EQ(a, b)                                                                              \
    do {                                                                                            \
        ++::mtest::stats().checks;                                                                  \
        const auto mtest_a_ = (a); /* copies: (a) may be a temporary */                             \
        const auto mtest_b_ = (b);                                                                  \
        if (!(mtest_a_ == mtest_b_)) {                                                              \
            ::mtest::fail(__FILE__, __LINE__,                                                       \
                          "CHECK_EQ(" #a ", " #b "): " + ::mtest::show(mtest_a_) + " != " + ::mtest::show(mtest_b_)); \
        }                                                                                           \
    } while (0)

#define CHECK_THROWS(expr, ExceptionType)                                                         \
    do {                                                                                          \
        ++::mtest::stats().checks;                                                                \
        bool mtest_thrown_ = false;                                                               \
        try {                                                                                     \
            (void)(expr);                                                                         \
        } catch (const ExceptionType&) {                                                          \
            mtest_thrown_ = true;                                                                 \
        } catch (...) {                                                                           \
            ::mtest::fail(__FILE__, __LINE__, "CHECK_THROWS(" #expr "): wrong exception type");   \
            mtest_thrown_ = true;                                                                 \
        }                                                                                         \
        if (!mtest_thrown_) ::mtest::fail(__FILE__, __LINE__, "CHECK_THROWS(" #expr "): nothing thrown"); \
    } while (0)
