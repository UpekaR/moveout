#pragma once

#include "moveout/report_generator.hpp"

namespace moveout {

// Self-contained, print-ready HTML report: inline <style> only, no scripts, no external resources,
// no links (site addresses are escaped plain text). Every dynamic string passes through escape().
class HtmlReport : public ReportGenerator {
public:
    std::string generate(const AnalysisResult& result) const override;
    std::string format() const override;
    std::string fileExtension() const override;
    std::string mimeType() const override;

    // Escapes & < > " ' so names from senders an attacker controls stay text.
    static std::string escape(const std::string& s);
};

}  // namespace moveout
