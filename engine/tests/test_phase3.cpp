// Phase 3: empty evidence, scenario wording and combinations, alias dedup and merged_duplicates,
// ordering across levels, evidence-based explanations, forbidden-word check.
#include <string>

#include "moveout/errors.hpp"
#include "moveout/request.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using nlohmann::json;

namespace {
json run(const json& req) { return th::engine().run(req); }

json withScenario(const std::string& type, const std::string& scenario) {
    json r = th::baseRequest(type);
    r["scenario"] = scenario;
    return r;
}

const json* accountById(const json& out, const std::string& id) {
    for (const auto& a : out["accounts"]) {
        if (a["id"] == id) return &a;
    }
    return nullptr;
}

std::string factorExplanation(const json& acc, const std::string& name) {
    for (const auto& f : acc["factors"]) {
        if (f["name"] == name) return f["explanation"].get<std::string>();
    }
    return "";
}

// Every engine-written sentence of a response, lower-cased.
std::string allEngineText(const json& out) {
    std::string t = out["next_action"].get<std::string>() + "\n" + out["identifier_note"].get<std::string>();
    for (const auto& a : out["accounts"]) {
        t += "\n" + a["recommendation"].get<std::string>();
        for (const auto& f : a["factors"]) t += "\n" + f["explanation"].get<std::string>();
    }
    return moveout::text::toLower(t);
}

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }
}  // namespace

TEST_CASE(phase3_empty_evidence_accepted) {
    json req = withScenario("email", "closing_email");
    req["deadline"] = th::daysBefore(-30);
    const json out = run(req);
    CHECK_EQ(out["summary"]["total"].get<int>(), 0);
    CHECK_EQ(out["summary"]["progress_pct"].get<int>(), 0);
    CHECK_EQ(out["summary"]["days_remaining"].get<int>(), 30);
    CHECK_EQ(out["summary"]["merged_duplicates"].get<int>(), 0);
    CHECK(contains(out["next_action"].get<std::string>(), "this email address"));
}

TEST_CASE(phase3_scenario_wording_per_identifier) {
    struct Case { const char* type; const char* scenario; const char* phrase; };
    const Case cases[] = {{"email", "graduation", "your university address"},
                          {"email", "leaving_job", "your work address"},
                          {"email", "closing_email", "this email address"},
                          {"email", "moving_country", "this address"},
                          {"phone", "moving_country", "this number"},
                          {"phone", "phone_change", "your old number"}};
    for (const auto& c : cases) {
        // With an unresolved high-risk account ("Start with ...") and with no accounts at all.
        json req = withScenario(c.type, c.scenario);
        if (std::string(c.type) == "email") {
            req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your code", th::daysBefore(3), true));
        } else {
            req["evidence"].push_back(json{{"source", "sms"}, {"sender", "Revolut"}, {"text", "code ••••"},
                                           {"date", th::daysBefore(3)}, {"has_code", true}});
        }
        for (const json& r : {req, withScenario(c.type, c.scenario)}) {
            const json out = run(r);
            CHECK(contains(out["next_action"].get<std::string>(), c.phrase));
            if (std::string(c.scenario) != "graduation") CHECK(!contains(allEngineText(out), "university"));
        }
    }
}

TEST_CASE(phase3_invalid_scenario_combinations_rejected) {
    const std::pair<const char*, const char*> bad[] = {
        {"email", "phone_change"}, {"phone", "graduation"}, {"phone", "leaving_job"}, {"phone", "closing_email"}};
    for (const auto& b : bad) {
        bool threw = false;
        try {
            moveout::RequestParser::parse(withScenario(b.first, b.second));
        } catch (const moveout::ValidationError&) {
            threw = true;
        }
        CHECK(threw);
    }
    moveout::RequestParser::parse(withScenario("email", "moving_country"));
    moveout::RequestParser::parse(withScenario("phone", "moving_country"));
}

TEST_CASE(phase3_apple_alias_family_is_one_account) {
    json req = th::baseRequest("email");
    for (const char* s : {"Apple <email.apple.com>", "Apple ID <id.apple.com>", "<appleid.com>",
                          "Apple <no_reply@email.apple.com>", "iCloud <insideicloud.icloud.com>"}) {
        req["evidence"].push_back(th::emailItem(s, "Your receipt", th::daysBefore(5)));
    }
    const json out = run(req);
    CHECK_EQ(out["accounts"].size(), static_cast<std::size_t>(1));
    CHECK_EQ(out["accounts"][0]["id"].get<std::string>(), std::string("apple"));
    CHECK_EQ(out["summary"]["merged_duplicates"].get<int>(), 4);  // five distinct senders, one account
}

TEST_CASE(phase3_merged_duplicates_counts_domains_and_names) {
    json req = th::baseRequest("email");
    req["evidence"].push_back(th::emailItem("Nova <mail.novashop.example>", "Confirm your account", th::daysBefore(5)));
    req["evidence"].push_back(th::emailItem("Nova Shop <news.novashop.example>", "Welcome", th::daysBefore(5)));
    req["evidence"].push_back(th::emailItem("Nova <mail.novashop.example>", "Confirm your account", th::daysBefore(4)));
    const json out = run(req);
    CHECK_EQ(out["accounts"].size(), static_cast<std::size_t>(1));
    CHECK_EQ(out["summary"]["merged_duplicates"].get<int>(), 1);  // the same sender twice is not a duplicate
}

TEST_CASE(phase3_no_catalog_domain_is_a_personal_domain) {
    const auto& cat = th::catalog();
    for (const auto& svc : cat.services()) {
        for (const auto& d : svc.domains) {
            const bool exactPersonal = cat.isPersonalDomain(d) && moveout::text::registrableDomain(d) == d;
            CHECK(!exactPersonal);
        }
    }
}

TEST_CASE(phase3_ordering_by_score_across_levels) {
    json req = th::baseRequest("email");
    req["evidence"].push_back(th::emailItem("Spotify <no-reply@spotify.com>", "Welcome", th::daysBefore(730)));  // medium
    req["evidence"].push_back(th::emailItem("Nova <no-reply@novashop.example>", "Welcome", th::daysBefore(5)));  // high
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your code", th::daysBefore(5), true));
    json out = run(req);
    std::string levels;
    int last = 101;
    for (const auto& a : out["accounts"]) {
        CHECK(a["score"].get<int>() <= last);
        last = a["score"].get<int>();
        levels += a["level"].get<std::string>() + " ";
    }
    CHECK_EQ(levels, std::string("critical high medium "));
    // A resolved critical account moves after every unresolved one.
    req["user_states"]["revolut"] = {{"status", "migrated"}};
    out = run(req);
    CHECK_EQ(out["accounts"][2]["id"].get<std::string>(), std::string("revolut"));
    CHECK_EQ(out["accounts"][0]["level"].get<std::string>(), std::string("high"));
}

TEST_CASE(phase3_evidence_based_explanations) {
    json req = th::baseRequest("email");
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your code", "2026-11-02", true));
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Reset your password", "2026-10-01"));
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Statement", "2026-09-01"));
    const json out = run(req);
    const json* rev = accountById(out, "revolut");
    CHECK(rev != nullptr);
    if (rev) {
        CHECK_EQ(factorExplanation(*rev, "recovery_dependency"),
                 std::string("Login or reset codes were sent to this address: 2 messages, last on 2 Nov 2026."));
        CHECK_EQ(factorExplanation(*rev, "recency"),
                 std::string("The latest message was on 2 Nov 2026, within the last 90 days."));
    }
    json phone = th::baseRequest("phone");
    phone["evidence"].push_back(json{{"source", "sms"}, {"sender", "NovaPay"}, {"text", "code ••••"},
                                     {"date", nullptr}, {"has_code", true}});
    const json p = run(phone);
    CHECK_EQ(factorExplanation(p["accounts"][0], "recovery_dependency"),
             std::string("Login or reset codes were sent to this number: 1 message, undated."));
}

TEST_CASE(phase3_confirmed_only_when_user_set_a_toggle) {
    json req = th::baseRequest("email");
    req["breach_check"] = "checked";
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your code", th::daysBefore(3), true));
    req["evidence"].push_back(th::emailItem("Spotify <no-reply@spotify.com>", "Weekly newsletter", th::daysBefore(400)));
    req["evidence"].push_back(json{{"source", "breach"}, {"service_hint", "linkedin.com"}, {"date", "2016-05-05"},
                                   {"classes", {"Passwords"}}});
    for (const char* status : {"pending", "in_progress", "migrated", "closed", "unrelated", "needs_check"}) {
        req["user_states"]["revolut"] = {{"status", status}};
        const std::string text = allEngineText(run(req));
        CHECK(!contains(text, "confirmed"));
        CHECK(!contains(text, "confirms"));
    }
    req["user_states"]["revolut"] = {{"status", "pending"}, {"confirmed_dependency", true}};
    const json out = run(req);
    CHECK(contains(factorExplanation(*accountById(out, "revolut"), "recovery_dependency"), "You confirmed"));
}

TEST_CASE(phase3_golden_fixtures_unchanged) {
    json req = th::baseRequest("email");
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your verification code", th::daysBefore(7), true));
    req["evidence"].push_back(th::emailItem("Spotify <no-reply@spotify.com>", "Welcome to Spotify", th::daysBefore(730)));
    const json out = run(req);
    CHECK_EQ((*accountById(out, "revolut"))["score"].get<int>(), 85);
    CHECK_EQ((*accountById(out, "spotify"))["score"].get<int>(), 35);
    json phone = th::baseRequest("phone");
    phone["evidence"].push_back(json{{"source", "sms"}, {"sender", "NovaPay"}, {"text", "Your login code is ••••••"},
                                     {"date", th::daysBefore(3)}, {"has_code", true}});
    CHECK_EQ(run(phone)["accounts"][0]["score"].get<int>(), 68);
}
