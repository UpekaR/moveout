#pragma once

#include <memory>
#include <string>
#include <vector>

#include "moveout/report_generator.hpp"

namespace moveout {

// Creates report generators by format name. Callers only ever see the ReportGenerator base class.
class ReportFactory {
public:
    static std::unique_ptr<ReportGenerator> create(const std::string& format);  // throws ValidationError
    static std::vector<std::string> formats();                                  // {"json", "markdown", "html"}
};

}  // namespace moveout
