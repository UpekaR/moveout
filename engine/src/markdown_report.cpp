#include "moveout/markdown_report.hpp"

#include <algorithm>
#include <sstream>

namespace moveout {

const char* const kDisclaimer =
    "Heuristic prototype. Discovery may be incomplete. This report does not guarantee that the identifier is "
    "safe to abandon.";

namespace {
const char* const kDash = "\xE2\x80\x94";  // em dash (UTF-8)

std::string points(int hundredths) {
    std::ostringstream o;
    o << hundredths / 100 << '.' << (hundredths % 100) / 10;
    return o.str();
}

std::string factorLabel(const std::string& name) {
    std::string s = name;
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

std::string breachLabel(const std::string& state) {
    if (state == "checked") return "checked";
    if (state == "unavailable") return "unavailable (breach history unknown)";
    return "not run (breach history unknown)";
}
}  // namespace

std::string MarkdownReport::format() const { return "markdown"; }

std::string MarkdownReport::escape(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c == '\r' || c == '\n' || c == '\t') {
            out += ' ';
            continue;
        }
        if (std::string("\\`*_{}[]()<>#+!|~").find(c) != std::string::npos) out += '\\';
        out += c;
    }
    return out;
}

std::string MarkdownReport::generate(const AnalysisResult& r) const {
    std::ostringstream md;
    const Summary& s = r.summary;
    md << "# MoveOut migration report\n\n";
    if (r.meta.synthetic) md << "**SYNTHETIC DEMO DATA " << kDash << " NOT A REAL SCAN**\n\n";
    md << "Generated: " << r.meta.today << "\n\n";
    if (r.meta.verification == "simulated") {
        md << "Verification: simulated " << kDash << " ownership not proven\n\n";
    } else if (r.meta.verification == "email_otp") {
        md << "Verification: ownership confirmed with an emailed code\n\n";
    } else {
        md << "Verification: none\n\n";
    }
    md << "Identifier type: " << r.meta.identifierType << " | Scenario: " << r.meta.scenario << "\n\n";
    if (!r.meta.deadline || !s.daysRemaining) {
        md << "Deadline: not set\n\n";
    } else if (*s.daysRemaining < 0) {
        md << "Deadline: " << *r.meta.deadline << " (passed " << -*s.daysRemaining << " days ago)\n\n";
    } else {
        md << "Deadline: " << *r.meta.deadline << " (" << *s.daysRemaining << " days remaining)\n\n";
    }
    md << "Breach check: " << breachLabel(r.meta.breachCheck) << "\n\n";

    md << "## Summary\n\n";
    md << "- Potential accounts found: " << s.total << "\n";
    md << "- Critical: " << s.byLevel.at("critical") << " | High: " << s.byLevel.at("high")
       << " | Medium: " << s.byLevel.at("medium") << " | Low: " << s.byLevel.at("low") << "\n";
    md << "- Resolved: " << s.resolved << " of " << s.total << " (" << s.progressPct << "%)\n";
    md << "- Unresolved critical: " << s.unresolvedCritical << " | Unresolved high: " << s.unresolvedHigh << "\n";
    if (s.pacePerWeek) md << "- Critical and high accounts to handle per week: " << *s.pacePerWeek << "\n";
    md << "- Next action: " << escape(r.nextAction) << "\n";
    md << "- " << escape(r.identifierNote) << "\n\n";

    md << "## Unresolved accounts (by priority)\n\n";
    bool anyUnresolved = false;
    for (const auto& a : r.accounts) {
        if (a.account->isResolved()) continue;
        anyUnresolved = true;
        md << a.priorityRank << ". **" << escape(a.account->name()) << "** " << kDash << " score " << a.risk.score
           << " (" << a.risk.level << "), status " << toString(a.account->status()) << ", confidence "
           << toString(a.account->confidence()) << " (" << strengthBand(a.account->confidenceStrengthHundredths())
           << ")\n";
        std::vector<FactorResult> top = a.risk.factors;
        std::stable_sort(top.begin(), top.end(), [](const FactorResult& x, const FactorResult& y) {
            return x.pointsHundredths > y.pointsHundredths;
        });
        md << "   - Top factors: ";
        for (std::size_t i = 0; i < top.size() && i < 3; ++i) {
            if (i) md << "; ";
            md << factorLabel(top[i].name) << " " << points(top[i].pointsHundredths) << " pts (" << top[i].explanation
               << ")";
        }
        md << "\n   - Recommendation: " << escape(a.recommendation) << "\n";
    }
    if (!anyUnresolved) md << "None in this analysis.\n";
    md << "\n## Resolved accounts\n\n";
    bool anyResolved = false;
    for (const auto& a : r.accounts) {
        if (!a.account->isResolved()) continue;
        anyResolved = true;
        md << "- **" << escape(a.account->name()) << "** " << kDash << " " << toString(a.account->status())
           << " (score " << a.risk.score << ", " << a.risk.level << ")\n";
    }
    if (!anyResolved) md << "None yet.\n";

    md << "\n## Methodology\n\n"
       << "Heuristic prototype, not a validated risk model. Potential accounts are found from email senders, SMS "
          "senders and wording, and breach records. Each account is scored 0-100 from six weighted factors: "
          "recovery dependency, sensitivity, financial impact, breach exposure, recency and uncertainty. "
          "Levels: critical 70 and above, high 50-69, medium 30-49, low below 30. Migration status never "
          "changes the score.\n\n";
    md << "## Disclaimer\n\n" << kDisclaimer << "\n";
    return md.str();
}

}  // namespace moveout
