#include <algorithm>
#include <regex>
#include <string>

#include <cctype>
#include <map>
#include <memory>
#include <vector>

#include "moveout/errors.hpp"
#include "moveout/html_report.hpp"
#include "moveout/json_report.hpp"
#include "moveout/markdown_report.hpp"
#include "moveout/report_factory.hpp"
#include "moveout/request.hpp"
#include "moveout/report_generator.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

namespace {
using moveout::HtmlReport;
using moveout::MarkdownReport;
using moveout::ReportFactory;
using moveout::ReportGenerator;

const std::string kSyntheticHeader = "SYNTHETIC DEMO DATA \xE2\x80\x94 NOT A REAL SCAN";
const std::string kHostile = "<img src=x onerror=alert(1)> & \"x\"";

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }
// HTML reports write non-ASCII characters as numeric entities; accept either form of a plain-text phrase.
bool has(const std::string& hay, const std::string& plain) {
    return contains(hay, plain) || contains(hay, HtmlReport::escape(plain));
}

th::json mixedRequest() {
    th::json r = th::baseRequest("email");
    r["breach_check"] = "checked";
    r["deadline"] = "2027-01-31";
    r["reports"] = th::json::array({"markdown", "html"});
    r["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your verification code", th::daysBefore(7), true));
    r["evidence"].push_back(th::emailItem("Spotify <no-reply@spotify.com>", "Welcome to Spotify", th::daysBefore(730)));
    r["evidence"].push_back(th::breachItem("LinkedIn", "2016-05-01", th::json::array({"Email addresses", "Passwords"})));
    r["user_states"]["spotify"] = {{"status", "migrated"}};
    return r;
}

std::string markdown(const th::json& req) { return th::engine().run(req)["report_markdown"].get<std::string>(); }
std::string html(const th::json& req) { return th::engine().run(req)["report_html"].get<std::string>(); }

std::string withoutDisclaimer(std::string s) {
    const std::string d = moveout::kDisclaimer;
    for (auto pos = s.find(d); pos != std::string::npos; pos = s.find(d)) s.erase(pos, d.size());
    return moveout::text::toLower(s);
}
}  // namespace

TEST_CASE(report_factory_creates_each_subclass_and_rejects_unknown) {
    CHECK(dynamic_cast<moveout::JsonReport*>(ReportFactory::create("json").get()) != nullptr);
    CHECK(dynamic_cast<MarkdownReport*>(ReportFactory::create("markdown").get()) != nullptr);
    CHECK(dynamic_cast<HtmlReport*>(ReportFactory::create("html").get()) != nullptr);
    CHECK_THROWS(ReportFactory::create("pdf"), moveout::ValidationError);
    CHECK_THROWS(ReportFactory::create(""), moveout::ValidationError);
    CHECK_THROWS(ReportFactory::create("HTML"), moveout::ValidationError);
    CHECK(ReportFactory::formats() == std::vector<std::string>({"json", "markdown", "html"}));
}

TEST_CASE(report_generators_through_base_pointers) {
    std::vector<std::unique_ptr<ReportGenerator>> all;
    for (const auto& f : ReportFactory::formats()) all.push_back(ReportFactory::create(f));
    const moveout::AnalysisResult result =
        th::engine().analyze(moveout::RequestParser::parse(mixedRequest()));
    const std::vector<std::vector<std::string>> expected = {
        {"json", ".json", "application/json", "{\""},
        {"markdown", ".md", "text/markdown; charset=utf-8", "# MoveOut migration report"},
        {"html", ".html", "text/html; charset=utf-8", "<!DOCTYPE html>"}};
    for (std::size_t i = 0; i < all.size(); ++i) {
        const ReportGenerator& g = *all[i];  // virtual calls through the base class
        CHECK_EQ(g.format(), expected[i][0]);
        CHECK_EQ(g.fileExtension(), expected[i][1]);
        CHECK_EQ(g.mimeType(), expected[i][2]);
        CHECK(g.generate(result).rfind(expected[i][3], 0) == 0);
    }
}

TEST_CASE(report_synthetic_banner_only_when_synthetic) {
    th::json req = mixedRequest();
    CHECK(!contains(markdown(req), "SYNTHETIC"));
    CHECK(!contains(html(req), "SYNTHETIC"));
    CHECK(!contains(html(req), "@top-center"));
    req["synthetic"] = true;
    req["verification"] = "none";
    const th::json res = th::engine().run(req);
    CHECK(contains(res["report_markdown"].get<std::string>(), "**" + kSyntheticHeader + "**"));
    const std::string h = res["report_html"].get<std::string>();
    CHECK(contains(h, "<div class=\"synth\">" + HtmlReport::escape(kSyntheticHeader)));
    CHECK(contains(h, "<p class=\"end\"><b>" + HtmlReport::escape(kSyntheticHeader)));  // closing line
    CHECK(contains(h, "@top-center { content: \"SYNTHETIC DEMO DATA \\2014  NOT A REAL SCAN\""));  // every page
    CHECK_EQ(res["source"].get<std::string>(), std::string("demo"));
}

TEST_CASE(report_verification_and_source_wordings) {
    struct Case { const char* verification; bool synthetic; const char* source; const char* label; const char* sourceLabel; };
    const Case cases[] = {
        {"email_otp", false, "live", "Inbox access verified by email code", "Live mailbox scan"},
        {"simulated", false, "live", "Simulated verification \xE2\x80\x94 ownership not proven", "Live mailbox scan"},
        {"none", false, "import", "Imported file \xE2\x80\x94 ownership not verified", "Imported file"},
        {"none", true, "demo", "Demo \xE2\x80\x94 no verification (synthetic data)", "Synthetic demo"}};
    for (const auto& c : cases) {
        th::json req = mixedRequest();
        req["verification"] = c.verification;
        req["synthetic"] = c.synthetic;
        req["source"] = c.source;
        const th::json res = th::engine().run(req);
        const std::string md = res["report_markdown"].get<std::string>();
        const std::string h = res["report_html"].get<std::string>();
        CHECK(contains(md, std::string("| Verification | ") + c.label + " |"));
        CHECK(contains(h, std::string("<td>Verification</td><td>") + HtmlReport::escape(c.label) + "</td>"));
        CHECK(contains(md, std::string("| Data source | ") + c.sourceLabel + " |"));
        for (const std::string& text : {md, h}) {
            CHECK(!contains(text, "Ownership verified"));  // an emailed code shows inbox access, not legal ownership
            CHECK(!contains(text, "ownership verified"));
        }
    }
}

TEST_CASE(report_deadline_states) {
    th::json req = mixedRequest();
    CHECK(contains(markdown(req), "| Retirement date | 31 Jan 2027 (52 days remaining) |"));
    req["deadline"] = th::daysBefore(5);
    CHECK(contains(markdown(req), "deadline passed 5 days ago"));
    CHECK(contains(html(req), "5 Dec 2026 (deadline passed 5 days ago)"));
    req["deadline"] = nullptr;
    CHECK(contains(markdown(req), "| Retirement date | No date set |"));
    CHECK(contains(html(req), "<td>Retirement date</td><td>No date set</td>"));
}

TEST_CASE(report_sections_warning_and_no_identifier_statement) {
    const th::json res = th::engine().run(mixedRequest());
    const std::string md = res["report_markdown"].get<std::string>();
    const std::string h = res["report_html"].get<std::string>();
    for (const char* section : {"# MoveOut migration report", "## Details", "## Summary", "## Risk distribution",
                                "## Needs action", "## Resolved", "## Account details", "## Method",
                                "## Limitations and disclaimer"}) {
        CHECK(contains(md, section));
    }
    for (const char* section : {"<h2>Details</h2>", "<h2>Summary</h2>", "<h2>Risk distribution</h2>",
                                "<h2>Needs action</h2>", "<h2>Resolved</h2>", "<h2>Account details</h2>",
                                "<h2>Method</h2>", "<h2>Limitations and disclaimer</h2>"}) {
        CHECK(contains(h, section));
    }
    for (const std::string& text : {md, h}) {
        CHECK(has(text, moveout::report::kSensitiveWarning));
        CHECK(has(text, moveout::report::kNoIdentifier));
        CHECK(has(text, "Discovery may be incomplete."));
        CHECK(has(text, moveout::kDisclaimer));
        CHECK(has(text, "Heuristic prototype \xE2\x80\x94 not a validated risk model."));
        CHECK(contains(text, "merged_duplicates") || contains(text, "merged\\_duplicates"));
        CHECK(!contains(text, "dropped_self_sent"));  // not known to the engine
    }
    CHECK(contains(md, "| Spotify | Medium | 32/100 | Migrated |"));  // resolved table
    CHECK(contains(md, "Recovery dependency (27.0 pts)"));            // strongest factor of Revolut
}

TEST_CASE(report_forbidden_phrases_absent) {
    th::json allDone = mixedRequest();
    allDone["user_states"]["revolut"] = {{"status", "closed"}};
    allDone["user_states"]["linkedin"] = {{"status", "unrelated"}};
    th::json phone = th::baseRequest("phone");
    phone["reports"] = th::json::array({"markdown", "html"});
    for (const th::json& req : {mixedRequest(), allDone, phone}) {
        const th::json res = th::engine().run(req);
        for (const char* key : {"report_markdown", "report_html"}) {
            const std::string text = withoutDisclaimer(res[key].get<std::string>());
            for (const char* phrase : {"guarantee that it is safe", "all accounts", "certificate", "safe to abandon",
                                       "guaranteed"}) {
                CHECK(!contains(text, phrase));
            }
        }
    }
}

TEST_CASE(report_html_escapes_and_has_no_active_content) {
    th::json req = mixedRequest();
    req["evidence"].push_back(th::smsItem(kHostile, "Your code", th::daysBefore(1), true));
    const std::string h = html(req);
    CHECK(contains(h, "&lt;img src=x onerror=alert(1)&gt; &amp; &quot;x&quot;"));
    CHECK(!contains(h, "<img"));
    CHECK(!contains(h, "<script"));
    CHECK(!contains(h, "<a "));
    CHECK(!contains(h, "href"));
    CHECK(!contains(h, "src=\""));
    CHECK(!contains(h, "@import"));
    CHECK(!contains(h, "url("));
    CHECK(contains(h, "https://www.revolut.com/"));  // site addresses appear as escaped plain text only
    CHECK(std::all_of(h.begin(), h.end(), [](char ch) { return static_cast<unsigned char>(ch) < 0x80; }));  // ASCII
    CHECK_EQ(HtmlReport::escape("\xC3\xA9\xE2\x80\x94\xF0\x9F\x8E\x89"), std::string("&#233;&#8212;&#127881;"));
    CHECK_EQ(HtmlReport::escape("a\xFF" "b\xC0\xAF"), std::string("a&#65533;b&#65533;&#65533;"));  // invalid UTF-8
    CHECK_EQ(HtmlReport::escape("<a href='x'>&\"</a>"),
             std::string("&lt;a href=&#39;x&#39;&gt;&amp;&quot;&lt;/a&gt;"));
}

TEST_CASE(report_markdown_escapes_table_breakers) {
    th::json req = mixedRequest();
    req["evidence"].push_back(th::smsItem("[click](evil)", "Your code", th::daysBefore(1), true));
    req["evidence"].push_back(th::smsItem("Pipe|Name`x*y_z<b>", "Your code", th::daysBefore(1), true));
    const std::string md = markdown(req);
    CHECK(!contains(md, "[click](evil)"));
    CHECK(contains(md, "\\[click\\](evil)"));
    CHECK(!contains(md, "Pipe|Name"));
    CHECK(contains(md, "Pipe\\|Name\\`x\\*y\\_z\\<b\\>"));
    CHECK_EQ(MarkdownReport::escape("a|b`c[d]e\nf"), std::string("a\\|b\\`c\\[d\\]e f"));
    CHECK_EQ(MarkdownReport::escape("a*b_c"), std::string("a\\*b\\_c"));
}

TEST_CASE(report_method_reads_weights_from_loaded_config) {
    th::TempDir tmp("report_weights");
    tmp.copyConfig();
    th::json weights = th::loadJson(tmp.file("risk_weights.json"));
    weights["weights"]["recovery_dependency"] = 35;
    weights["weights"]["uncertainty"] = 0;
    weights["levels"]["critical"] = 75;
    th::writeFile(tmp.file("risk_weights.json"), weights.dump());
    const moveout::Engine custom(tmp.path());
    const th::json res = custom.run(mixedRequest());
    const std::string md = res["report_markdown"].get<std::string>();
    CHECK(contains(md, "| Recovery dependency | 35 |"));
    CHECK(contains(md, "| Uncertainty | 0 |"));
    CHECK(contains(md, "Levels: Critical 75 and above, High 50-74"));
    CHECK(contains(res["report_html"].get<std::string>(), "<tr><td>Recovery dependency</td><td class=\"num\">35</td></tr>"));
    CHECK(contains(markdown(mixedRequest()), "| Recovery dependency | 30 |"));  // the real config is unchanged
}

TEST_CASE(report_markdown_and_html_list_same_accounts_in_same_order) {
    th::json req = mixedRequest();
    req["evidence"].push_back(th::emailItem("PayPal <service@paypal.com>", "Reset your password", th::daysBefore(20), true));
    req["evidence"].push_back(th::emailItem("GitHub <noreply@github.com>", "Welcome", th::daysBefore(400)));
    const th::json res = th::engine().run(req);
    const std::string md = res["report_markdown"].get<std::string>();
    const std::string h = res["report_html"].get<std::string>();
    for (const std::string& text : {md, h}) {
        std::size_t last = text.find("Account details");
        CHECK(last != std::string::npos);
        for (const auto& acc : res["accounts"]) {  // engine priority order
            const std::size_t pos = text.find(acc["name"].get<std::string>(), last);
            CHECK(pos != std::string::npos && pos > last);
            last = pos;
        }
    }
}

TEST_CASE(report_json_has_every_required_key) {
    const th::json res = th::engine().run(mixedRequest());
    for (const char* key : {"schema_version", "summary", "accounts", "next_action", "identifier_note",
                            "report_markdown", "disclaimer", "verification", "synthetic", "breach_check", "today"}) {
        CHECK(res.contains(key));
    }
    CHECK_EQ(res["schema_version"].get<int>(), 1);
    for (const char* key : {"total", "by_level", "by_status", "unresolved_critical", "unresolved_high",
                            "days_remaining", "progress_pct", "pace_per_week", "ignored_personal"}) {
        CHECK(res["summary"].contains(key));
    }
    for (const char* level : {"critical", "high", "medium", "low"}) CHECK(res["summary"]["by_level"].contains(level));
    for (const char* st : {"pending", "in_progress", "migrated", "closed", "unrelated", "needs_check"}) {
        CHECK(res["summary"]["by_status"].contains(st));
    }
    CHECK_EQ(res["accounts"].size(), static_cast<std::size_t>(3));
    for (const auto& acc : res["accounts"]) {
        for (const char* key : {"id", "name", "category", "in_catalog", "confidence", "confidence_strength",
                                "evidence", "score", "level", "status", "factors", "recommendation", "priority_rank"}) {
            CHECK(acc.contains(key));
        }
        CHECK_EQ(acc["factors"].size(), static_cast<std::size_t>(6));
        for (const auto& f : acc["factors"]) {
            for (const char* key : {"name", "value", "weight", "points", "explanation"}) CHECK(f.contains(key));
        }
        for (const auto& e : acc["evidence"]) {
            for (const char* key : {"source", "count", "first", "last", "has_code"}) CHECK(e.contains(key));
        }
    }
    const th::json* linkedin = th::findAccount(res, "linkedin");
    CHECK(linkedin != nullptr);
    if (linkedin) {
        CHECK_EQ((*linkedin)["confidence"].get<std::string>(), std::string("breach_history"));
        CHECK_EQ(th::factorValue(*linkedin, "breach_exposure"), 100);
    }
    CHECK_EQ(res["accounts"][0]["id"].get<std::string>(), std::string("revolut"));  // highest unresolved first
}

namespace {
std::string styleOf(const std::string& h) {
    const auto a = h.find("<style>");
    const auto b = h.find("</style>");
    return a == std::string::npos || b == std::string::npos ? std::string() : h.substr(a + 7, b - a - 7);
}
std::string squash(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c) != 0; }), s.end());
    return s;
}
}  // namespace

// Phase 5 print layout: nothing may hide or cover content when the report is printed.
TEST_CASE(report_limitations_warn_about_indirect_identification) {
    const th::json res = th::engine().run(mixedRequest());
    for (const char* key : {"report_markdown", "report_html"}) {
        const std::string text = res[key].get<std::string>();
        CHECK(contains(text, "the list of services and domains can reveal an institution"));
        CHECK(contains(text, "Do not commit or share this file casually."));
    }
}

TEST_CASE(report_html_print_css_never_clips_or_overlaps) {
    th::json req = mixedRequest();
    req["synthetic"] = true;
    req["verification"] = "none";
    const std::string h = html(req);
    const std::string css = styleOf(h);
    const std::string flat = squash(css);
    CHECK(!css.empty());
    CHECK(!contains(flat, "position:fixed"));
    CHECK(!contains(flat, "position:absolute"));
    CHECK(!contains(flat, "overflow:hidden"));
    CHECK(!contains(flat, "overflow:clip"));
    CHECK(!contains(flat, "max-height"));
    CHECK(!contains(flat, "text-overflow"));
    CHECK(contains(flat, "@page{size:A4;margin:18mm14mm20mm;"));
    CHECK(contains(css, "@bottom-left { content: \"MoveOut \\00B7  generated \" \"10 Dec 2026\""));
    CHECK(contains(css, "@bottom-right { content: \"Page \" counter(page) \" of \" counter(pages)"));
    CHECK(contains(flat, "thead{display:table-header-group;}"));
    CHECK(contains(flat, "table-layout:fixed"));
    CHECK(contains(flat, "overflow-wrap:anywhere"));
    CHECK(contains(flat, ".appendix{break-before:page;"));
    CHECK(contains(flat, ".account,.keep{break-inside:avoid;"));
    CHECK(contains(flat, "print-color-adjust:exact"));

    // Heights: content elements never get one. The single allowed sizing rule is min-height on the empty,
    // decorative risk bar (aria-hidden; its numbers are in the text table below it). line-height is typography.
    const std::regex rule(R"(([^{}]+)\{([^{}]*)\})");
    const std::regex heightDecl(R"((^|[;\s])((max-|min-)?height)\s*:)");
    int sized = 0;
    for (auto it = std::sregex_iterator(css.begin(), css.end(), rule); it != std::sregex_iterator(); ++it) {
        const std::string body = (*it)[2].str();
        std::smatch m;
        if (!std::regex_search(body, m, heightDecl)) continue;
        std::string sel = (*it)[1].str();
        sel = sel.substr(sel.find_first_not_of(" \n"));
        sel = sel.substr(0, sel.find_last_not_of(" \n") + 1);
        CHECK_EQ(sel, std::string(".bar"));
        CHECK_EQ(m[2].str(), std::string("min-height"));
        ++sized;
    }
    CHECK_EQ(sized, 1);
    const auto bar = h.find("<div class=\"bar\" aria-hidden=\"true\">");
    CHECK(bar != std::string::npos);
    const std::string inner = h.substr(bar, h.find("</div>", bar) - bar);
    CHECK(std::regex_replace(inner, std::regex("<[^>]*>"), "").empty());  // decorative only: no text inside

    // Every table carries explicit column widths that add up to 100 %.
    std::size_t tables = 0, groups = 0;
    for (auto p = h.find("<table"); p != std::string::npos; p = h.find("<table", p + 1)) ++tables;
    for (auto p = h.find("<colgroup>"); p != std::string::npos; p = h.find("<colgroup>", p + 1)) ++groups;
    CHECK(tables > 3);
    CHECK_EQ(groups, tables);
    const std::regex width(R"(col\.(c-[a-z]+) \{ width: (\d+)%; \})");
    std::map<std::string, int> widths;
    for (auto it = std::sregex_iterator(css.begin(), css.end(), width); it != std::sregex_iterator(); ++it) {
        widths[(*it)[1].str()] = std::stoi((*it)[2].str());
    }
    const std::regex group(R"(<colgroup>(.*?)</colgroup>)");
    const std::regex col(R"re(<col class="(c-[a-z]+)">)re");
    for (auto it = std::sregex_iterator(h.begin(), h.end(), group); it != std::sregex_iterator(); ++it) {
        const std::string g = (*it)[1].str();
        int sum = 0;
        for (auto c = std::sregex_iterator(g.begin(), g.end(), col); c != std::sregex_iterator(); ++c) {
            CHECK(widths.count((*c)[1].str()) == 1);
            sum += widths[(*c)[1].str()];
        }
        CHECK_EQ(sum, 100);
    }
}
