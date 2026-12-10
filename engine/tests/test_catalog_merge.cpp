// Phase 5: catalog additions (verified domains only, common-word names by domain only) and the merge of
// unknown-domain breaches into the email account of the same registrable domain.
#include <set>
#include <string>

#include "moveout/service_catalog.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::Service;

namespace {
std::string idOf(const Service* s) { return s ? s->id : std::string("<none>"); }
std::string certain(const std::string& d) {
    const auto r = moveout::text::registrableDomainIfCertain(d);
    return r ? *r : std::string("<uncertain>");
}
}  // namespace

TEST_CASE(catalog_phase5_services_match_their_domains_and_subdomains) {
    const auto& c = th::catalog();
    const struct { const char* id; const char* domain; } cases[] = {
        {"slack", "slack.com"}, {"notion", "notion.so"}, {"notion", "makenotion.com"}, {"zoom", "zoom.us"},
        {"canva", "canva.com"}, {"credly", "credly.com"}, {"udemy", "udemy.com"}, {"coursera", "coursera.org"},
        {"duolingo", "duolingo.com"}, {"openai", "openai.com"}, {"openai", "chatgpt.com"},
        {"wordpress_com", "wordpress.com"}, {"wordpress_org", "wordpress.org"}, {"adobe", "adobe.com"},
        {"dropbox", "dropbox.com"}, {"dropbox", "dropboxmail.com"}, {"netflix", "netflix.com"},
        {"finnair", "finnair.com"}, {"turkishairlines", "turkishairlines.com"}, {"turkishairlines", "thy.com"},
        {"airbnb", "airbnb.com"}, {"ryanair", "ryanair.com"}};
    for (const auto& k : cases) {
        CHECK_EQ(idOf(c.byDomain(k.domain)), std::string(k.id));
        CHECK_EQ(idOf(c.byDomain(std::string("mail.") + k.domain)), std::string(k.id));
        CHECK_EQ(idOf(c.match(std::string("Team <no-reply@") + k.domain + ">")), std::string(k.id));
        CHECK_EQ(idOf(c.match(std::string("Team <") + k.domain + ">")), std::string(k.id));  // sanitised form
    }
    CHECK(c.byId("wordpress_com") != c.byId("wordpress_org"));  // different services, separate entries
    CHECK_EQ(c.services().size(), static_cast<std::size_t>(52));
}

TEST_CASE(catalog_phase5_categories_are_existing_ones) {
    const std::set<std::string> known = {"email_cloud", "bank", "payments", "identity", "messaging", "social",
                                         "shopping", "travel", "games_media", "developer"};
    for (const auto& s : th::catalog().services()) CHECK(known.count(s.category) == 1);
    CHECK_EQ(th::catalog().byId("slack")->category, std::string("developer"));
    CHECK_EQ(th::catalog().byId("dropbox")->category, std::string("email_cloud"));
    CHECK_EQ(th::catalog().byId("netflix")->category, std::string("games_media"));
    CHECK_EQ(th::catalog().byId("ryanair")->category, std::string("travel"));
}

TEST_CASE(catalog_common_word_names_match_by_domain_only) {
    const auto& c = th::catalog();
    for (const char* id : {"slack", "notion", "zoom", "canva", "credly", "udemy"}) {
        const Service* s = c.byId(id);
        CHECK(s != nullptr);
        if (s) CHECK(s->keywords.empty() && s->exactNames.empty());
    }
    // a person on free mail whose display name is a common word
    CHECK_EQ(idOf(c.match("Slack <slack.fan@gmail.com>")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Canva <person-abcdefgh gmail.com>")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Zoom <zoom@icloud.com>")), std::string("<none>"));
    // the same names on an unrelated domain, and as SMS senders or SMS text
    CHECK_EQ(idOf(c.match("Slack <news@slack-tips.example>")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Notion", "Take a notion to zoom in and cut the slack")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("number-abcdefgh", "zoom call at 5? slack me")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Zoom", "Meeting moved")), std::string("<none>"));
    // distinctive brand names still match in SMS
    CHECK_EQ(idOf(c.match("Airbnb", "Your Airbnb verification code is ••••••")), std::string("airbnb"));
}

TEST_CASE(registrable_domain_if_certain_handles_multi_part_suffixes) {
    CHECK_EQ(certain("example.com"), std::string("example.com"));
    CHECK_EQ(certain("Forum.Example.com."), std::string("example.com"));
    CHECK_EQ(certain("shop.example.co.uk"), std::string("example.co.uk"));
    CHECK_EQ(certain("example.com.au"), std::string("example.com.au"));
    CHECK_EQ(certain("example.lv"), std::string("example.lv"));
    CHECK_EQ(certain("co.uk"), std::string("<uncertain>"));          // a public suffix, not a site
    CHECK_EQ(certain("shop.com.cn"), std::string("<uncertain>"));    // unlisted multi-part suffix
    CHECK_EQ(certain("uni.ac.lv"), std::string("<uncertain>"));
    CHECK_EQ(certain("example.co.kr"), std::string("<uncertain>"));
    CHECK_EQ(certain("alice.github.io"), std::string("<uncertain>")); // shared hosting
    CHECK_EQ(certain("app.herokuapp.com"), std::string("<uncertain>"));
    CHECK_EQ(certain("Twitter200M"), std::string("<uncertain>"));    // a breach name, not a domain
    CHECK_EQ(certain("NovaPay"), std::string("<uncertain>"));
    CHECK_EQ(certain(""), std::string("<uncertain>"));
    CHECK_EQ(certain("bad..example.com"), std::string("<uncertain>"));
}

namespace {
th::json mergeRequest() {
    th::json r = th::baseRequest("email");
    r["breach_check"] = "checked";
    r["evidence"].push_back(th::emailItem("Novapay <hello@mail.novapay.example>", "Your verification code", th::daysBefore(5), true));
    r["evidence"].push_back(th::emailItem("Shop <info@shop.example.co.uk>", "Welcome to Shop", th::daysBefore(9)));
    return r;
}
int merged(const th::json& res) { return res["summary"]["merged_duplicates"].get<int>(); }
}  // namespace

TEST_CASE(breach_of_unknown_site_merges_on_exact_registrable_domain) {
    const th::json before = th::engine().run(mergeRequest());
    th::json req = mergeRequest();
    // breach first in the list: the merge must not depend on order
    req["evidence"].insert(req["evidence"].begin(), th::breachItem("novapay.example", "2024-03-01", th::json::array({"Email addresses", "Passwords"})));
    req["evidence"].push_back(th::breachItem("www.example.co.uk", "2023-01-01", th::json::array({"Email addresses"})));
    const th::json res = th::engine().run(req);
    CHECK_EQ(res["summary"]["total"].get<int>(), before["summary"]["total"].get<int>());  // no extra accounts
    CHECK(th::findAccount(res, "b:novapay.example") == nullptr);
    CHECK(th::findAccount(res, "b:www.example.co.uk") == nullptr);
    const th::json* nova = th::findAccount(res, "u:novapay.example");
    const th::json* shop = th::findAccount(res, "u:example.co.uk");
    CHECK(nova && shop);
    if (nova && shop) {
        CHECK_EQ(th::factorValue(*nova, "breach_exposure"), 100);
        CHECK_EQ(th::factorValue(*shop, "breach_exposure"), 60);
        CHECK_EQ((*nova)["level"].get<std::string>(), std::string("critical"));  // 75: the breach adds 10 points
    }
    CHECK_EQ(merged(res), merged(before) + 2);
}

TEST_CASE(breach_of_unknown_site_stays_separate_when_domains_differ_or_are_uncertain) {
    th::json req = mergeRequest();
    req["evidence"].push_back(th::emailItem("Store <shop@store.com.cn>", "Your verification code", th::daysBefore(3), true));
    req["evidence"].push_back(th::breachItem("novapay.example.net", "2024-03-01", th::json::array({"Passwords"})));
    req["evidence"].push_back(th::breachItem("novapay", "2024-03-01", th::json::array({"Passwords"})));
    req["evidence"].push_back(th::breachItem("other.com.cn", "2022-03-01", th::json::array({"Passwords"})));
    req["evidence"].push_back(th::breachItem("store.com.cn", "2022-03-01", th::json::array({"Passwords"})));
    const th::json res = th::engine().run(req);
    CHECK(th::findAccount(res, "b:novapay.example.net") != nullptr);  // different registrable domain
    CHECK(th::findAccount(res, "b:novapay") != nullptr);              // a name, never matched by similarity
    CHECK(th::findAccount(res, "b:other.com.cn") != nullptr);         // uncertain suffix: kept apart
    CHECK(th::findAccount(res, "b:store.com.cn") != nullptr);
    const th::json* nova = th::findAccount(res, "u:novapay.example");
    CHECK(nova != nullptr);
    if (nova) CHECK_EQ(th::factorValue(*nova, "breach_exposure"), 0);  // checked, no breach of its own
    const th::json plain = th::engine().run(mergeRequest());
    th::json noEmail = mergeRequest();
    noEmail["evidence"] = th::json::array();
    noEmail["evidence"].push_back(th::breachItem("novapay.example", "2024-03-01", th::json::array({"Passwords"})));
    const th::json alone = th::engine().run(noEmail);
    CHECK(th::findAccount(alone, "b:novapay.example") != nullptr);  // nothing to merge with
    CHECK_EQ(merged(alone), 0);
    CHECK(merged(plain) >= 0);
}

TEST_CASE(golden_fixtures_unchanged_after_catalog_additions) {
    CHECK_EQ((*th::findAccount(th::engine().run(th::goldenRevolut()), "revolut"))["score"].get<int>(), 85);
    const th::json nova = th::engine().run(th::goldenNovaPay());
    CHECK_EQ(nova["accounts"][0]["score"].get<int>(), 68);
    CHECK_EQ((*th::findAccount(th::engine().run(th::goldenSpotify()), "spotify"))["score"].get<int>(), 35);
}
