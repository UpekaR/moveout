#include <algorithm>
#include <exception>
#include <iostream>

#include "test_runner.hpp"

int main() {
    int failedTests = 0;
    const auto& tests = mtest::registry();
    for (const auto& t : tests) {
        mtest::stats().currentTestFailures = 0;
        try {
            t.fn();
        } catch (const std::exception& e) {
            mtest::fail(t.name, 0, std::string("uncaught exception: ") + e.what());
        } catch (...) {
            mtest::fail(t.name, 0, "uncaught non-standard exception");
        }
        const bool ok = mtest::stats().currentTestFailures == 0;
        if (!ok) ++failedTests;
        std::cout << (ok ? "[ ok ] " : "[FAIL] ") << t.name << "\n";
    }
    std::cout << tests.size() << " tests, " << mtest::stats().checks << " checks, " << failedTests << " failures\n";
    return std::min(failedTests, 255);
}
