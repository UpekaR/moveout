#include "moveout/html_report.hpp"

#include <cctype>
#include <initializer_list>
#include <sstream>

namespace moveout {

namespace {
using namespace report;

const char* const kLevels[] = {"critical", "high", "medium", "low"};

// Inline style only: the file must open from disk with no network and print cleanly to A4.
// Print rules (Phase 5): nothing is position:fixed, nothing is clipped (no overflow:hidden, no fixed or maximum
// heights on content), long words wrap. Page furniture lives in @page margin boxes (see pageRules), which never
// overlap the content area. The only sized element is the empty, decorative risk bar (min-height); the numbers
// it shows are repeated in the text table below it.
const char* const kStyle = R"CSS(
* { box-sizing: border-box; -webkit-print-color-adjust: exact; print-color-adjust: exact; }
html { background: #fff; }
body { font: 10.5pt/1.45 "Hanken Grotesk", system-ui, -apple-system, "Segoe UI", Roboto, Arial, sans-serif; color: #111; margin: 0 auto; max-width: 900px; padding: 24px 20px 32px; background: #fff; }
h1 { font-size: 22pt; line-height: 1.2; margin: 0 0 2mm; letter-spacing: -0.01em; }
h1 .mark { background: #ffd400; padding: 0 2mm; }
h2 { font-size: 13pt; line-height: 1.3; margin: 8mm 0 2mm; padding-bottom: 1mm; border-bottom: 2px solid #111; break-after: avoid; page-break-after: avoid; }
h3 { font-size: 11pt; line-height: 1.35; margin: 5mm 0 1.5mm; break-after: avoid; page-break-after: avoid; }
p, ul { margin: 1.5mm 0; }
p, li, td, th, h1, h2, h3 { overflow-wrap: anywhere; }
li { margin: 0.6mm 0; }
.synth { border: 2px solid #111; background: repeating-linear-gradient(45deg, #ffd400 0 10px, #fff3a8 10px 20px); font-weight: 800; text-align: center; padding: 2.5mm; margin: 3mm 0; letter-spacing: 0.04em; }
.note { border-left: 4px solid #ffd400; background: #f6f6f6; padding: 2mm 3mm; margin: 3mm 0; }
table { width: 100%; table-layout: fixed; border-collapse: collapse; margin: 2mm 0 3mm; font-size: 10pt; line-height: 1.4; }
thead { display: table-header-group; }
tr { break-inside: avoid; page-break-inside: avoid; }
th, td { border: 1px solid #b4b4b4; padding: 4pt 5pt; text-align: left; vertical-align: top; }
th { background: #111; color: #fff; font-weight: 700; }
tbody tr:nth-child(even) td { background: #f3f3f3; }
td.num, th.num { text-align: right; }
.details td:first-child { font-weight: 600; }
.badge { display: inline-block; border: 1.5px solid #111; border-radius: 3px; padding: 0 1.4mm; font-weight: 700; font-size: 8.5pt; line-height: 1.5; white-space: nowrap; }
.lv-critical { background: #111; color: #fff; }
.lv-high { background: #ffd400; color: #111; }
.lv-medium { background: #fff; color: #111; }
.lv-low { background: #fff; color: #444; border-style: dashed; }
.bar { display: flex; min-height: 6mm; border: 1.5px solid #111; margin: 2mm 0; }
.seg-critical { background: #111; } .seg-high { background: #ffd400; } .seg-medium { background: #8a8a8a; } .seg-low { background: repeating-linear-gradient(45deg, #fff 0 3px, #777 3px 5px); }
.generic { display: inline-block; border: 1px solid #777; border-radius: 3px; padding: 0 1.2mm; font-size: 8.5pt; color: #333; white-space: nowrap; }
.appendix { break-before: page; page-break-before: always; }
.account, .keep { break-inside: avoid; page-break-inside: avoid; }
.muted { color: #555; }
.url { font-family: ui-monospace, Consolas, monospace; font-size: 9pt; overflow-wrap: anywhere; }
.end { margin-top: 8mm; padding-top: 2mm; border-top: 1px solid #b4b4b4; font-size: 9pt; color: #444; }
col.c-rank { width: 7%; } col.c-service { width: 16%; } col.c-level { width: 11%; } col.c-score { width: 9%; }
col.c-conf { width: 13%; } col.c-top { width: 13%; } col.c-rec { width: 21%; } col.c-status { width: 10%; }
col.c-factor { width: 19%; } col.c-small { width: 9%; } col.c-expl { width: 54%; }
col.c-key { width: 32%; } col.c-val { width: 68%; } col.c-half { width: 50%; } col.c-quarter { width: 25%; }
col.c-wide { width: 45%; } col.c-mid { width: 20%; } col.c-narrow { width: 15%; } col.c-name { width: 75%; }
@media print { body { max-width: none; padding: 0; } }
)CSS";

// CSS string literal: anything but letters, digits and spaces as a hex escape, so no value can end the string.
std::string cssString(const std::string& in) {
    static const char* const hex = "0123456789ABCDEF";
    std::string out = "\"";
    for (const unsigned char c : in) {
        if (std::isalnum(c) || c == ' ') {
            out += static_cast<char>(c);
        } else if (c < 0x80) {
            out += '\\';
            out += hex[c >> 4];
            out += hex[c & 0xF];
            out += ' ';
        }  // UTF-8 bytes are dropped here; callers pass ASCII or use the escapes below
    }
    return out + "\"";
}

// @page with margin boxes: footer on every page, page numbers, and the synthetic marking at the top.
std::string pageRules(const std::string& generated, bool synthetic) {
    std::string css = "@page { size: A4; margin: 18mm 14mm 20mm;\n"
                      "  @bottom-left { content: \"MoveOut \\00B7  generated \" " + cssString(generated) +
                      "; font: 8.5pt system-ui, sans-serif; color: #444; }\n"
                      "  @bottom-right { content: \"Page \" counter(page) \" of \" counter(pages); "
                      "font: 8.5pt system-ui, sans-serif; color: #444; }\n";
    if (synthetic) {
        css += "  @top-center { content: \"SYNTHETIC DEMO DATA \\2014  NOT A REAL SCAN\"; "
               "font: 700 9pt system-ui, sans-serif; color: #111; }\n";
    }
    return css + "}\n";
}

std::string cols(std::initializer_list<const char*> classes) {
    std::string out = "<colgroup>";
    for (const char* c : classes) out += std::string("<col class=\"") + c + "\">";
    return out + "</colgroup>";
}

std::string badge(const std::string& level) {
    return "<span class=\"badge lv-" + level + "\">" + levelLabel(level) + "</span>";
}
}  // namespace

std::string HtmlReport::format() const { return "html"; }
std::string HtmlReport::fileExtension() const { return ".html"; }
std::string HtmlReport::mimeType() const { return "text/html; charset=utf-8"; }

// Also writes every non-ASCII character as a numeric entity, so the report is pure ASCII and survives any
// console encoding (Windows PowerShell 5.1 re-encodes redirected output). Invalid UTF-8 becomes U+FFFD.
std::string HtmlReport::escape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c < 0x80) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                case '\'': out += "&#39;"; break;
                default: out += static_cast<char>(c);
            }
            ++i;
            continue;
        }
        const int len = c >= 0xF0 && c < 0xF5 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
        unsigned long cp = len == 4 ? (c & 0x07u) : len == 3 ? (c & 0x0Fu) : (c & 0x1Fu);
        bool ok = len > 0 && i + static_cast<std::size_t>(len) <= in.size();
        for (int k = 1; ok && k < len; ++k) {
            const unsigned char cc = static_cast<unsigned char>(in[i + static_cast<std::size_t>(k)]);
            if ((cc & 0xC0u) != 0x80u) ok = false;
            cp = (cp << 6) | (cc & 0x3Fu);
        }
        if (ok && ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
                   (cp >= 0xD800 && cp <= 0xDFFF))) {
            ok = false;  // overlong forms and surrogates
        }
        out += "&#" + std::to_string(ok ? cp : 0xFFFDul) + ";";
        i += ok ? static_cast<std::size_t>(len) : 1;
    }
    return out;
}

std::string HtmlReport::generate(const AnalysisResult& r) const {
    std::ostringstream h;
    const Summary& s = r.summary;
    const std::string& type = r.meta.identifierType;
    const auto e = [](const std::string& x) { return escape(x); };
    const std::string generated = displayDate(r.meta.today);

    h << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
      << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
      << "<meta name=\"referrer\" content=\"no-referrer\">\n"
      << "<title>" << (r.meta.synthetic ? "SYNTHETIC " : "") << e(kTitle) << " " << e(generated) << "</title>\n"
      << "<style>\n" << pageRules(generated, r.meta.synthetic) << kStyle << "</style>\n</head>\n<body>\n";

    h << "<h1><span class=\"mark\">MoveOut</span> migration report</h1>\n";
    if (r.meta.synthetic) h << "<div class=\"synth\">" << e(kSyntheticBanner) << "</div>\n";
    h << "<div class=\"note\"><p><b>" << e(kSensitiveWarning) << "</b></p><p>" << e(kNoIdentifier) << "</p></div>\n";

    h << "<h2>Details</h2>\n<table class=\"details\">" << cols({"c-key", "c-val"}) << "<tbody>\n";
    const auto detail = [&](const char* k, const std::string& v) {
        h << "<tr><td>" << k << "</td><td>" << e(v) << "</td></tr>\n";
    };
    detail("Generated on", generated);
    detail("Identifier type", identifierTypeLabel(type));
    detail("Scenario", scenarioLabel(r.meta.scenario));
    detail("Retirement date", deadlineText(r));
    detail("Data source", sourceLabel(r.meta.source));
    detail("Verification", verificationLabel(r.meta.verification, r.meta.source));
    detail("Breach check", breachLabel(r.meta.breachCheck));
    h << "</tbody></table>\n";

    h << "<h2>Summary</h2>\n<ul>\n";
    h << "<li><b>Potential accounts found: " << s.total
      << "</b> <span class=\"muted\">(based on the messages scanned; some accounts may be missing)</span></li>\n";
    h << "<li>Critical: " << s.byLevel.at("critical") << " &middot; High: " << s.byLevel.at("high")
      << " &middot; Medium: " << s.byLevel.at("medium") << " &middot; Low: " << s.byLevel.at("low") << "</li>\n";
    h << "<li>Unresolved critical: " << s.unresolvedCritical << " &middot; Unresolved high: " << s.unresolvedHigh
      << "</li>\n";
    h << "<li>Resolved: " << s.resolved << " of " << s.total << " (" << s.progressPct << "%)</li>\n";
    if (s.pacePerWeek) h << "<li>Critical and high accounts to handle per week: " << *s.pacePerWeek << "</li>\n";
    h << "<li>Next action: " << e(r.nextAction) << "</li>\n";
    h << "<li>" << e(r.identifierNote) << "</li>\n";
    h << "<li class=\"muted\">Counts: " << e(countsLine(s)) << "</li>\n</ul>\n";

    h << "<div class=\"keep\">\n<h2>Risk distribution</h2>\n<div class=\"bar\" aria-hidden=\"true\">";
    for (const char* lv : kLevels) {
        const int n = s.byLevel.at(lv);
        if (n > 0 && s.total > 0) {
            h << "<span class=\"seg-" << lv << "\" style=\"width:" << (n * 10000 / s.total) / 100.0 << "%\"></span>";
        }
    }
    h << "</div>\n<table>" << cols({"c-half", "c-quarter", "c-quarter"}) << "<thead><tr><th>Level</th><th class=\"num\">Accounts</th><th class=\"num\">Share</th></tr>"
         "</thead><tbody>\n";
    for (const char* lv : kLevels) {
        const int n = s.byLevel.at(lv);
        h << "<tr><td>" << badge(lv) << "</td><td class=\"num\">" << n << "</td><td class=\"num\">"
          << sharePct(n, s.total) << "%</td></tr>\n";
    }
    h << "</tbody></table>\n</div>\n";

    h << "<h2>Needs action</h2>\n";
    bool any = false;
    for (const auto& a : r.accounts) {
        if (a.account->isResolved()) continue;
        if (!any) {
            h << "<table>" << cols({"c-rank", "c-service", "c-level", "c-score", "c-conf", "c-top", "c-rec", "c-status"})
              << "<thead><tr><th class=\"num\">Rank</th><th>Service</th><th>Level</th><th class=\"num\">Score"
                 "</th><th>Confidence</th><th>Strongest factor</th><th>Recommendation</th><th>Status</th></tr>"
                 "</thead><tbody>\n";
            any = true;
        }
        const FactorResult& top = strongestFactor(a.risk);
        h << "<tr><td class=\"num\">" << a.priorityRank << "</td><td><b>" << e(a.account->name()) << "</b></td><td>"
          << badge(a.risk.level) << "</td><td class=\"num\">" << a.risk.score << "/100</td><td>"
          << e(confidenceLabel(a.account->confidence(), type)) << "</td><td>" << e(factorLabel(top.name)) << " ("
          << points(top.pointsHundredths) << " pts)</td><td>" << e(a.recommendation) << "</td><td>"
          << e(statusLabel(a.account->status())) << "</td></tr>\n";
    }
    h << (any ? "</tbody></table>\n" : "<p>None in this analysis.</p>\n");

    h << "<h2>Resolved</h2>\n";
    any = false;
    for (const auto& a : r.accounts) {
        if (!a.account->isResolved()) continue;
        if (!any) {
            h << "<table>" << cols({"c-wide", "c-mid", "c-narrow", "c-mid"}) << "<thead><tr><th>Service</th><th>Level</th><th class=\"num\">Score</th><th>Status</th></tr>"
                 "</thead><tbody>\n";
            any = true;
        }
        h << "<tr><td>" << e(a.account->name()) << "</td><td>" << badge(a.risk.level) << "</td><td class=\"num\">"
          << a.risk.score << "/100</td><td>" << e(statusLabel(a.account->status())) << "</td></tr>\n";
    }
    h << (any ? "</tbody></table>\n" : "<p>None yet.</p>\n");

    h << "<section class=\"appendix\">\n<h2>Account details</h2>\n";
    for (const auto& a : r.accounts) {
        h << "<div class=\"account\">\n<h3>" << a.priorityRank << ". " << e(a.account->name()) << " "
          << badge(a.risk.level) << " " << a.risk.score << "/100</h3>\n"
          << "<table>" << cols({"c-factor", "c-small", "c-small", "c-small", "c-expl"})
          << "<thead><tr><th>Factor</th><th class=\"num\">Value</th><th class=\"num\">Weight</th>"
             "<th class=\"num\">Points</th><th>Explanation</th></tr></thead><tbody>\n";
        for (const auto& f : a.risk.factors) {
            h << "<tr><td>" << e(factorLabel(f.name)) << "</td><td class=\"num\">" << f.valueHundredths
              << "</td><td class=\"num\">" << f.weight << "</td><td class=\"num\">" << points(f.pointsHundredths)
              << "</td><td>" << e(f.explanation) << "</td></tr>\n";
        }
        h << "</tbody></table>\n<ul>\n";
        for (const auto& src : a.account->evidenceSummary()) h << "<li>Evidence: " << e(evidenceLine(src)) << "</li>\n";
        h << "<li>How to change it: " << e(a.how)
          << (a.howIsGeneric ? " <span class=\"generic\">General guidance</span>" : "") << "</li>\n";
        if (!a.url.empty()) h << "<li>Site (plain text): <span class=\"url\">" << e(a.url) << "</span></li>\n";
        h << "</ul>\n</div>\n";
    }
    h << "</section>\n";

    h << "<h2>Method</h2>\n<table>" << cols({"c-name", "c-quarter"}) << "<thead><tr><th>Factor</th><th class=\"num\">Weight</th></tr></thead><tbody>\n";
    for (const auto& w : r.method.weights) {
        h << "<tr><td>" << e(factorLabel(w.first)) << "</td><td class=\"num\">" << w.second << "</td></tr>\n";
    }
    h << "</tbody></table>\n<p>Score = sum of weight &times; value (values 0&ndash;100), divided by 100 and rounded. "
      << "Levels: Critical " << r.method.critical << " and above, High " << r.method.high << "&ndash;"
      << r.method.critical - 1 << ", Medium " << r.method.medium << "&ndash;" << r.method.high - 1 << ", Low below "
      << r.method.medium << ". Migration status never changes the score.</p>\n<p><b>" << e(kMethodNote)
      << "</b></p>\n";

    h << "<h2>Limitations and disclaimer</h2>\n<ul>\n<li>" << e(kIncomplete) << "</li>\n<li>" << e(kNoIdentifier)
      << "</li>\n<li>" << e(kIndirect)
      << "</li>\n<li>" << e(kDisclaimer) << "</li>\n</ul>\n";

    h << "<p class=\"end\">";
    if (r.meta.synthetic) h << "<b>" << e(kSyntheticBanner) << "</b> &middot; ";
    h << "MoveOut &middot; generated " << e(generated) << "</p>\n</body>\n</html>\n";
    return h.str();
}

}  // namespace moveout
