#pragma once

#include "moveout/report_generator.hpp"

namespace moveout {

// Human-readable report: summary, unresolved by priority, resolved, methodology, disclaimer.
class MarkdownReport : public ReportGenerator {
public:
    std::string generate(const AnalysisResult& result) const override;
    std::string format() const override;

    // Escapes Markdown control characters so names from unknown senders cannot inject links.
    static std::string escape(const std::string& s);
};

}  // namespace moveout
