#pragma once

#include <nlohmann/json.hpp>

#include "moveout/report_generator.hpp"

namespace moveout {

// The engine response object (CLAUDE.md section 7, schema_version 1).
class JsonReport : public ReportGenerator {
public:
    std::string generate(const AnalysisResult& result) const override;  // compact, ASCII-only JSON text
    std::string format() const override;

    nlohmann::json build(const AnalysisResult& result) const;
};

}  // namespace moveout
