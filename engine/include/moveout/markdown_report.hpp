#pragma once

#include "moveout/report_generator.hpp"

namespace moveout {

// Human-readable report: details, summary, distribution, needs action, resolved, account details, method,
// limitations. Same information as HtmlReport.
class MarkdownReport : public ReportGenerator {
public:
    std::string generate(const AnalysisResult& result) const override;
    std::string format() const override;
    std::string fileExtension() const override;
    std::string mimeType() const override;

    // Escapes Markdown control characters (| ` [ ] * _ < > and more) and flattens newlines, so names from
    // unknown senders cannot break a table or inject links or HTML.
    static std::string escape(const std::string& s);
};

}  // namespace moveout
