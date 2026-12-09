#include "moveout/engine_session.hpp"

#include <iostream>

namespace moveout {

EngineSession::EngineSession() : EngineSession(std::cerr) {}

EngineSession::EngineSession(std::ostream& log) : log_(log), start_(std::chrono::steady_clock::now()) {}

EngineSession::~EngineSession() {
    try {
        const auto ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_).count();
        log_ << "moveout_engine: " << accounts_ << " accounts in " << ms << " ms\n";
        log_.flush();
    } catch (...) {
        // A destructor must never throw.
    }
}

void EngineSession::setAccountCount(int count) { accounts_ = count; }

}  // namespace moveout
