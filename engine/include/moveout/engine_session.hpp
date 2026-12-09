#pragma once

#include <chrono>
#include <iosfwd>

namespace moveout {

// RAII timer for one engine run. The destructor writes exactly one line to stderr:
// "moveout_engine: <n> accounts in <ms> ms" (nothing personal).
class EngineSession {
public:
    EngineSession();                          // logs to std::cerr
    explicit EngineSession(std::ostream& log);
    ~EngineSession();

    EngineSession(const EngineSession&) = delete;
    EngineSession& operator=(const EngineSession&) = delete;

    void setAccountCount(int count);

private:
    std::ostream& log_;
    std::chrono::steady_clock::time_point start_;
    int accounts_ = 0;
};

}  // namespace moveout
