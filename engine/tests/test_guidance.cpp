// Phase 5: migration guidance depends on the identifier type ("how_email" / "how_phone"), with generic text
// whenever the catalog has no reliably known path.
#include <string>

#include "moveout/errors.hpp"
#include "moveout/identifier.hpp"
#include "moveout/recommendation_engine.hpp"
#include "moveout/service_catalog.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::ConfigError;
using moveout::Identifier;
using moveout::RecommendationEngine;
using moveout::ServiceCatalog;

namespace {
bool has(const std::string& hay, const std::string& needle) {
    return moveout::text::toLower(hay).find(needle) != std::string::npos;
}
const char* const kGenericEmail =
    "open your account or security settings, change the email address, then check that password-reset and "
    "recovery options use the new address.";
const char* const kGenericPhone =
    "open your account or security settings, change the phone number, then check that two-step verification and "
    "recovery use the new number.";
}  // namespace

TEST_CASE(guidance_matches_identifier_type_for_every_catalog_service) {
    const auto email = Identifier::create("email");
    const auto phone = Identifier::create("phone");
    const RecommendationEngine forEmail(*email, "closing_email");
    const RecommendationEngine forPhone(*phone, "phone_change");
    int specificEmail = 0, specificPhone = 0;
    for (const auto& svc : th::catalog().services()) {
        bool genericE = false, genericP = false;
        const std::string e = forEmail.howToChange(svc.name, &svc, genericE);
        const std::string p = forPhone.howToChange(svc.name, &svc, genericP);
        CHECK(!e.empty());
        CHECK(!p.empty());
        CHECK(!has(e, "phone"));
        CHECK(!has(e, "sms"));
        CHECK(!has(e, "number"));
        CHECK(!has(p, "email address"));
        CHECK(!has(svc.howEmail, "phone") && !has(svc.howEmail, "sms") && !has(svc.howEmail, "number"));
        CHECK(!has(svc.howPhone, "email address"));
        CHECK_EQ(genericE, svc.howEmail.empty());
        CHECK_EQ(genericP, svc.howPhone.empty());
        if (genericE) CHECK_EQ(e, "Sign in to " + svc.name + ", " + kGenericEmail);
        if (genericP) CHECK_EQ(p, "Sign in to " + svc.name + ", " + kGenericPhone);
        specificEmail += genericE ? 0 : 1;
        specificPhone += genericP ? 0 : 1;
    }
    CHECK(specificEmail > 0);  // some precise paths remain ...
    CHECK(specificPhone > 0);
    CHECK(specificEmail < static_cast<int>(th::catalog().services().size()));  // ... and some fall back
}

TEST_CASE(guidance_generic_for_unknown_services_and_in_responses) {
    th::json req = th::baseRequest("email");
    req["evidence"].push_back(th::emailItem("Revolut <no-reply@revolut.com>", "Your verification code", th::daysBefore(7), true));
    req["evidence"].push_back(th::emailItem("GitHub <noreply@github.com>", "Your verification code", th::daysBefore(5), true));
    req["evidence"].push_back(th::emailItem("NovaPay <hello@novapay.example>", "Welcome to NovaPay", th::daysBefore(3)));
    const th::json res = th::engine().run(req);
    for (const auto& a : res["accounts"]) {
        CHECK(a.contains("how_is_generic"));
        CHECK(!a["how"].get<std::string>().empty());
    }
    const th::json* revolut = th::findAccount(res, "revolut");
    const th::json* github = th::findAccount(res, "github");
    const th::json* nova = th::findAccount(res, "u:novapay.example");
    CHECK(revolut && github && nova);
    if (revolut && github && nova) {
        CHECK((*revolut)["how_is_generic"].get<bool>());  // no reliably known email path for Revolut
        CHECK(!has((*revolut)["how"].get<std::string>(), "phone"));
        CHECK(!(*github)["how_is_generic"].get<bool>());
        CHECK(has((*github)["how"].get<std::string>(), "emails"));
        CHECK((*nova)["how_is_generic"].get<bool>());
        CHECK(has((*nova)["how"].get<std::string>(), "change the email address"));
    }
    const std::string md = res["report_markdown"].get<std::string>();
    CHECK(md.find("- How to change it (General guidance): Sign in to Revolut") != std::string::npos);

    th::json phoneReq = th::baseRequest("phone");
    phoneReq["evidence"].push_back(th::smsItem("Revolut", "Your Revolut code is ••••••", th::daysBefore(2), true));
    const th::json pres = th::engine().run(phoneReq);
    const th::json* prev = th::findAccount(pres, "revolut");
    CHECK(prev != nullptr);
    if (prev) {
        CHECK(has((*prev)["how"].get<std::string>(), "change the phone number"));
        CHECK(!has((*prev)["how"].get<std::string>(), "email address"));
    }
}

TEST_CASE(guidance_old_how_key_is_a_config_error) {
    th::TempDir dir("old_how");
    th::writeFile(dir.file("old.json"), R"({"services": [{"id": "a", "name": "A", "category": "bank",
        "domains": ["a.example"], "how": "Settings."}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("old.json")), ConfigError);
    th::writeFile(dir.file("bad.json"), R"({"services": [{"id": "a", "name": "A", "category": "bank",
        "domains": ["a.example"], "how_email": 3}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("bad.json")), ConfigError);
    th::writeFile(dir.file("ok.json"), R"({"services": [{"id": "a", "name": "A", "category": "bank",
        "domains": ["a.example"], "how_phone": "App, then Profile."}]})");
    const ServiceCatalog ok(dir.file("ok.json"));
    CHECK(ok.byId("a") && ok.byId("a")->howEmail.empty() && ok.byId("a")->howPhone == "App, then Profile.");
}
