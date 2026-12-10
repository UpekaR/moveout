#include "moveout/report_factory.hpp"

#include "moveout/errors.hpp"
#include "moveout/html_report.hpp"
#include "moveout/json_report.hpp"
#include "moveout/markdown_report.hpp"

namespace moveout {

std::unique_ptr<ReportGenerator> ReportFactory::create(const std::string& format) {
    if (format == "json") return std::make_unique<JsonReport>();
    if (format == "markdown") return std::make_unique<MarkdownReport>();
    if (format == "html") return std::make_unique<HtmlReport>();
    throw ValidationError("unknown report format (expected json, markdown or html)");  // never echoes the value
}

std::vector<std::string> ReportFactory::formats() { return {"json", "markdown", "html"}; }

}  // namespace moveout
