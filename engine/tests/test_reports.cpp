#include <algorithm>
#include <string>

#include "moveout/markdown_report.hpp"
#include "moveout/report_generator.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

namespace {
const std::string kSyntheticHeader = "SYNTHETIC DEMO DATA \xE2\x80\x94 NOT A REAL SCAN";
const std::string kSimulatedLine = "Verification: simulated \xE2\x80\x94 ownership not proven";

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

th::json mixedRequest() {
    th::json r = th::baseRequest("email");
    r["breach_check"] = "checked";
    r["deadline"] = "2027-01-31";
    r["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your verification code", th::daysBefore(7), true));
    r["evidence"].push_back(th::emailItem("Spotify <no-reply@spotify.com>", "Welcome to Spotify", th::daysBefore(730)));
    r["evidence"].push_back(th::breachItem("LinkedIn", "2016-05-01", th::json::array({"Email addresses", "Passwords"})));
    r["user_states"]["spotify"] = {{"status", "migrated"}};
    return r;
}

std::string markdown(const th::json& req) { return th::engine().run(req)["report_markdown"].get<std::string>(); }
}  // namespace

TEST_CASE(report_synthetic_header_only_when_synthetic) {
    th::json req = mixedRequest();
    CHECK(!contains(markdown(req), "SYNTHETIC DEMO DATA"));
    req["synthetic"] = true;
    const th::json res = th::engine().run(req);
    CHECK(contains(res["report_markdown"].get<std::string>(), kSyntheticHeader));
    CHECK_EQ(res["synthetic"].get<bool>(), true);
}

TEST_CASE(report_simulated_line_only_when_simulated) {
    th::json req = mixedRequest();
    CHECK(!contains(markdown(req), "ownership not proven"));
    req["verification"] = "none";
    CHECK(!contains(markdown(req), "ownership not proven"));
    req["verification"] = "simulated";
    const th::json res = th::engine().run(req);
    CHECK(contains(res["report_markdown"].get<std::string>(), kSimulatedLine));
    CHECK_EQ(res["verification"].get<std::string>(), std::string("simulated"));
}

TEST_CASE(report_disclaimer_present_and_forbidden_phrases_absent) {
    const std::string disclaimer = moveout::kDisclaimer;
    th::json allDone = mixedRequest();
    allDone["user_states"]["revolut"] = {{"status", "closed"}};
    allDone["user_states"]["linkedin"] = {{"status", "unrelated"}};
    for (const th::json& req : {mixedRequest(), allDone, th::baseRequest("phone")}) {
        const th::json res = th::engine().run(req);
        std::string md = res["report_markdown"].get<std::string>();
        CHECK(contains(md, disclaimer));
        CHECK_EQ(res["disclaimer"].get<std::string>(), disclaimer);
        CHECK(contains(md, "Heuristic prototype, not a validated risk model."));
        const auto pos = md.find(disclaimer);
        if (pos != std::string::npos) md.erase(pos, disclaimer.size());
        std::string everything = moveout::text::toLower(md + " " + res["next_action"].get<std::string>());
        for (const auto& a : res["accounts"]) everything += " " + moveout::text::toLower(a["recommendation"].get<std::string>());
        for (const char* phrase : {"guarantee that it is safe", "all accounts", "certificate", "safe to abandon",
                                   "guaranteed"}) {
            CHECK(!contains(everything, phrase));
        }
    }
    const th::json done = th::engine().run(allDone);
    CHECK(contains(done["next_action"].get<std::string>(), "Discovery may be incomplete"));
}

TEST_CASE(report_sections_and_escaping) {
    th::json req = mixedRequest();
    req["evidence"].push_back(th::smsItem("[click](evil)", "Your code", th::daysBefore(1), true));
    const std::string md = markdown(req);
    for (const char* section : {"# MoveOut migration report", "## Summary", "## Unresolved accounts (by priority)",
                                "## Resolved accounts", "## Methodology", "## Disclaimer"}) {
        CHECK(contains(md, section));
    }
    CHECK(contains(md, "Spotify"));                // resolved section lists the migrated account
    CHECK(!contains(md, "[click](evil)"));         // names from unknown senders cannot inject links
    CHECK(contains(md, "\\[click\\]\\(evil\\)"));
    CHECK_EQ(moveout::MarkdownReport::escape("a*b_c"), std::string("a\\*b\\_c"));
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
