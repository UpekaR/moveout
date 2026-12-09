#pragma once

#include <string>

#include "moveout/analysis_result.hpp"

namespace moveout {

// The disclaimer used by every report (CLAUDE.md section 2 rule 7).
extern const char* const kDisclaimer;

// Abstract base of the report formats.
class ReportGenerator {
public:
    virtual ~ReportGenerator() = default;
    virtual std::string generate(const AnalysisResult& result) const = 0;
    virtual std::string format() const = 0;  // "json" | "markdown"
};

}  // namespace moveout
