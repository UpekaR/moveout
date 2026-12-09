#pragma once

#include <iosfwd>

namespace moveout {

constexpr const char* kEngineVersion = "0.2.0";

// Whole command-line program, testable without a process:
//   moveout_engine [--config-dir <path>] < request.json > response.json
//   moveout_engine --version
// Returns the exit code: 0 ok, 2 ValidationError, 3 ConfigError, 1 anything else.
// On a non-zero code `out` holds only {"error": "<safe message>", "code": n}. Never throws.
int runCli(int argc, char** argv, std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace moveout
