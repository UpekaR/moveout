#include "moveout/markdown_report.hpp"

#include <initializer_list>
#include <sstream>

namespace moveout {

namespace {
using namespace report;

const char* const kLevels[] = {"critical", "high", "medium", "low"};
const char* const kDash = "\xE2\x80\x94";  // em dash (UTF-8)

void row(std::ostringstream& md, std::initializer_list<std::string> cells) {
    md << "|";
    for (const auto& c : cells) md << " " << c << " |";
    md << "\n";
}
}  // namespace

std::string MarkdownReport::format() const { return "markdown"; }
std::string MarkdownReport::fileExtension() const { return ".md"; }
std::string MarkdownReport::mimeType() const { return "text/markdown; charset=utf-8"; }

std::string MarkdownReport::escape(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c == '\r' || c == '\n' || c == '\t') {
            out += ' ';  // a newline would end a table row or start a new block
            continue;
        }
        // ( ) need no escape: with [ and ] escaped no link can form, and plain parentheses stay readable.
        if (std::string("\\`*_{}[]<>#+!|~").find(c) != std::string::npos) out += '\\';
        out += c;
    }
    return out;
}

std::string MarkdownReport::generate(const AnalysisResult& r) const {
    std::ostringstream md;
    const Summary& s = r.summary;
    const std::string& type = r.meta.identifierType;
    const auto e = [](const std::string& x) { return escape(x); };

    md << "# " << kTitle << "\n\n";
    if (r.meta.synthetic) md << "**" << kSyntheticBanner << "**\n\n";
    md << "> " << e(kSensitiveWarning) << "\n>\n> " << e(kNoIdentifier) << "\n\n";

    md << "## Details\n\n";
    row(md, {"Item", "Value"});
    md << "|---|---|\n";
    row(md, {"Generated on", e(displayDate(r.meta.today))});
    row(md, {"Identifier type", e(identifierTypeLabel(type))});
    row(md, {"Scenario", e(scenarioLabel(r.meta.scenario))});
    row(md, {"Retirement date", e(deadlineText(r))});
    row(md, {"Data source", e(sourceLabel(r.meta.source))});
    row(md, {"Verification", e(verificationLabel(r.meta.verification, r.meta.source))});
    row(md, {"Breach check", e(breachLabel(r.meta.breachCheck))});

    md << "\n## Summary\n\n";
    md << "- Potential accounts found: " << s.total << " "
       << e("(based on the messages scanned; some accounts may be missing)") << "\n";
    md << "- Critical: " << s.byLevel.at("critical") << " · High: " << s.byLevel.at("high")
       << " · Medium: " << s.byLevel.at("medium") << " · Low: " << s.byLevel.at("low") << "\n";
    md << "- Unresolved critical: " << s.unresolvedCritical << " · Unresolved high: " << s.unresolvedHigh << "\n";
    md << "- Resolved: " << s.resolved << " of " << s.total << " (" << s.progressPct << "%)\n";
    if (s.pacePerWeek) md << "- Critical and high accounts to handle per week: " << *s.pacePerWeek << "\n";
    md << "- Next action: " << e(r.nextAction) << "\n";
    md << "- " << e(r.identifierNote) << "\n";
    md << "- Counts: " << e(countsLine(s)) << "\n\n";

    md << "## Risk distribution\n\n";
    row(md, {"Level", "Accounts", "Share"});
    md << "|---|---:|---:|\n";
    for (const char* lv : kLevels) {
        const int n = s.byLevel.at(lv);
        row(md, {levelLabel(lv), std::to_string(n), std::to_string(sharePct(n, s.total)) + "%"});
    }

    md << "\n## Needs action\n\n";
    bool any = false;
    for (const auto& a : r.accounts) {
        if (a.account->isResolved()) continue;
        if (!any) {
            row(md, {"Rank", "Service", "Level", "Score", "Confidence", "Strongest factor", "Recommendation", "Status"});
            md << "|---:|---|---|---:|---|---|---|---|\n";
            any = true;
        }
        const FactorResult& top = strongestFactor(a.risk);
        row(md, {std::to_string(a.priorityRank), e(a.account->name()), levelLabel(a.risk.level),
                 std::to_string(a.risk.score) + "/100", e(confidenceLabel(a.account->confidence(), type)),
                 e(factorLabel(top.name) + " (" + points(top.pointsHundredths) + " pts)"), e(a.recommendation),
                 e(statusLabel(a.account->status()))});
    }
    if (!any) md << "None in this analysis.\n";

    md << "\n## Resolved\n\n";
    any = false;
    for (const auto& a : r.accounts) {
        if (!a.account->isResolved()) continue;
        if (!any) {
            row(md, {"Service", "Level", "Score", "Status"});
            md << "|---|---|---:|---|\n";
            any = true;
        }
        row(md, {e(a.account->name()), levelLabel(a.risk.level), std::to_string(a.risk.score) + "/100",
                 e(statusLabel(a.account->status()))});
    }
    if (!any) md << "None yet.\n";

    md << "\n## Account details\n";
    for (const auto& a : r.accounts) {
        md << "\n### " << a.priorityRank << ". " << e(a.account->name()) << " " << kDash << " "
           << levelLabel(a.risk.level) << ", " << a.risk.score << "/100\n\n";
        row(md, {"Factor", "Value", "Weight", "Points", "Explanation"});
        md << "|---|---:|---:|---:|---|\n";
        for (const auto& f : a.risk.factors) {
            row(md, {factorLabel(f.name), std::to_string(f.valueHundredths), std::to_string(f.weight),
                     points(f.pointsHundredths), e(f.explanation)});
        }
        md << "\n";
        for (const auto& src : a.account->evidenceSummary()) md << "- Evidence: " << e(evidenceLine(src)) << "\n";
        md << "- How to change it" << (a.howIsGeneric ? " (General guidance)" : "") << ": " << e(a.how) << "\n";
        if (!a.url.empty()) md << "- Site (plain text): " << e(a.url) << "\n";
    }

    md << "\n## Method\n\n";
    row(md, {"Factor", "Weight"});
    md << "|---|---:|\n";
    for (const auto& w : r.method.weights) row(md, {factorLabel(w.first), std::to_string(w.second)});
    md << "\nScore = sum of weight x value (values 0-100), divided by 100 and rounded. Levels: Critical "
       << r.method.critical << " and above, High " << r.method.high << "-" << r.method.critical - 1 << ", Medium "
       << r.method.medium << "-" << r.method.high - 1 << ", Low below " << r.method.medium
       << ". Migration status never changes the score.\n\n"
       << e(kMethodNote) << "\n";

    md << "\n## Limitations and disclaimer\n\n";
    md << "- " << e(kIncomplete) << "\n";
    md << "- " << e(kNoIdentifier) << "\n";
    md << "- " << e(kIndirect) << "\n";
    md << "- " << e(kDisclaimer) << "\n";
    return md.str();
}

}  // namespace moveout
