#include "moveout/errors.hpp"
#include "moveout/service_catalog.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::ConfigError;
using moveout::Service;
using moveout::ServiceCatalog;

namespace {
std::string idOf(const Service* s) { return s ? s->id : std::string("<none>"); }
}  // namespace

TEST_CASE(catalog_loads_v01_services) {
    const ServiceCatalog& c = th::catalog();
    CHECK(c.services().size() >= static_cast<std::size_t>(34));  // every service from the v0.1 array C (+ Phase 5)
    const Service* revolut = c.byId("revolut");
    CHECK(revolut != nullptr);
    if (revolut) {
        CHECK_EQ(revolut->category, std::string("bank"));
        CHECK(!revolut->url.empty());
    }
}

TEST_CASE(catalog_match_overload_sender_only) {
    const ServiceCatalog& c = th::catalog();
    CHECK_EQ(idOf(c.match("Revolut <no-reply@revolut.com>")), std::string("revolut"));
    CHECK_EQ(idOf(c.match("service@paypal.com")), std::string("paypal"));
    CHECK_EQ(idOf(c.match("Spotify Team <hello@mailer.example.net>")), std::string("spotify"));  // keyword
    CHECK_EQ(idOf(c.match("Anna Berzina <anna.berzina@gmail.com>")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("INFO")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Revolut")), std::string("revolut"));  // SMS alphanumeric sender
}

TEST_CASE(catalog_match_overload_sender_and_text) {
    const ServiceCatalog& c = th::catalog();
    CHECK_EQ(idOf(c.match("INFO", "Your Swedbank login code is ready")), std::string("swedbank"));
    CHECK_EQ(idOf(c.match("INFO", "hello there")), std::string("<none>"));
    CHECK_EQ(idOf(c.match("Revolut", "card payment")), std::string("revolut"));
    // Overload 1 never looks at the text; overload 2 does.
    CHECK(c.match("INFO") == nullptr);
    CHECK(c.match("INFO", "WhatsApp code") != nullptr);  // distinctive keyword in the body
    CHECK(c.match("INFO", "Telegram code") == nullptr);  // ambiguous name: never matched in message text
}

TEST_CASE(catalog_domain_beats_keyword) {
    const ServiceCatalog& c = th::catalog();
    CHECK_EQ(idOf(c.match("PayPal <no-reply@revolut.com>")), std::string("revolut"));
    CHECK_EQ(idOf(c.match("Steam <support@github.com>")), std::string("github"));
}

TEST_CASE(catalog_registrable_domain) {
    const ServiceCatalog& c = th::catalog();
    CHECK_EQ(idOf(c.byDomain("mail.revolut.com")), std::string("revolut"));
    CHECK_EQ(idOf(c.byDomain("accounts.google.com")), std::string("google"));
    CHECK_EQ(idOf(c.byDomain("notrevolut.com")), std::string("<none>"));  // suffix must be a whole label
    CHECK_EQ(idOf(c.byDomain("amazon.co.uk")), std::string("amazon"));
    CHECK_EQ(moveout::text::registrableDomain("mail.example.co.uk"), std::string("example.co.uk"));
    CHECK_EQ(moveout::text::registrableDomain("example.co.uk"), std::string("example.co.uk"));
    CHECK_EQ(moveout::text::registrableDomain("a.b.shop.com.au"), std::string("shop.com.au"));
    CHECK_EQ(moveout::text::registrableDomain("x.store.co.jp"), std::string("store.co.jp"));
    CHECK_EQ(moveout::text::registrableDomain("news.loja.com.br"), std::string("loja.com.br"));
    CHECK_EQ(moveout::text::registrableDomain("mail.revolut.com"), std::string("revolut.com"));
    CHECK_EQ(moveout::text::registrableDomain("localhost"), std::string("localhost"));
}

TEST_CASE(catalog_personal_domains_and_hints) {
    const ServiceCatalog& c = th::catalog();
    CHECK(c.isPersonalDomain("gmail.com"));
    CHECK(c.isPersonalDomain("inbox.lv"));
    CHECK(c.isPersonalDomain("gmx.de"));  // "gmx.*" wildcard
    CHECK(!c.isPersonalDomain("revolut.com"));
    CHECK_EQ(idOf(c.byHint("LinkedIn")), std::string("linkedin"));
    CHECK_EQ(idOf(c.byHint("linkedin.com")), std::string("linkedin"));
    CHECK_EQ(idOf(c.byHint("Unknown Forum")), std::string("<none>"));
}

TEST_CASE(catalog_missing_or_broken_file_throws_config_error) {
    CHECK_THROWS(ServiceCatalog(th::configDir() + "/does_not_exist.json"), ConfigError);
    th::TempDir dir("catalog");
    th::writeFile(dir.file("broken.json"), "{ this is not json");
    CHECK_THROWS(ServiceCatalog(dir.file("broken.json")), ConfigError);
    th::writeFile(dir.file("empty.json"), R"({"services": []})");
    CHECK_THROWS(ServiceCatalog(dir.file("empty.json")), ConfigError);
    th::writeFile(dir.file("dup.json"),
                  R"({"services": [{"id":"a","name":"A","category":"bank","how_email":"x","domains":["a.com"]},
                                   {"id":"a","name":"B","category":"bank","how_email":"y","domains":["b.com"]}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("dup.json")), ConfigError);
    th::writeFile(dir.file("noname.json"), R"({"services": [{"id":"a","category":"bank","how_email":"x","domains":["a.com"]}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("noname.json")), ConfigError);
}

// Regression tests: ambiguous names must not create false accounts (approved 10 Dec 2026).
TEST_CASE(catalog_ambiguous_names_no_false_positives) {
    const ServiceCatalog& c = th::catalog();
    const char* senders[] = {
        "Weekly Signal Digest <news@newsletter.example>",  // "signal" inside a longer name
        "Wise Owl Books <orders@wiseowl.example>",
        "Lightning Bolt Gym <hello@boltgym.example>",
        "SEB Consulting <info@sebconsulting.example>",
        "Sebastian Ozols <info@studio.example>",
        "Market Outlook <news@finance.example>",
        "Steam Cleaning Co <info@cleaning.example>",
        "Booking Office <tickets@theatre.example>",
        "Discord Band Fan Club <fans@music.example>",
        "Apple Orchard Farm <shop@orchard.example>",
        "Uber Cool Gadgets <deals@gadgets.example>",
        "DPD Fan <fan@club.example>",
        "Revolut Support <helpdesk.revolut@gmail.com>",  // service name on a free-mail account
        "Signal <signal.fan@gmail.com>",                  // exact name, but a person's mailbox
        "PayPal Service <paypal@outlook.com>"};
    for (const char* s : senders) {
        const Service* svc = c.match(s);
        if (svc != nullptr) std::cout << "    unexpected match: " << svc->id << "\n";
        CHECK(svc == nullptr);
    }
    // Ambiguous words in SMS text never match (overload 2).
    CHECK(c.match("INFO", "Send a signal when you arrive") == nullptr);
    CHECK(c.match("INFO", "A wise choice for your weekend") == nullptr);
    CHECK(c.match("INFO", "Bolt the door, storm tonight") == nullptr);
    CHECK(c.match("INFO", "Booking confirmed at our salon") == nullptr);
}

TEST_CASE(catalog_reliable_identities_still_match) {
    const ServiceCatalog& c = th::catalog();
    CHECK_EQ(idOf(c.match("Signal <no-reply@signal.org>")), std::string("signal"));        // domain
    CHECK_EQ(idOf(c.match("Weekly news <news@wise.com>")), std::string("wise"));           // domain beats name
    CHECK_EQ(idOf(c.match("Bolt Food <receipts@bolt.eu>")), std::string("bolt"));
    CHECK_EQ(idOf(c.match("Uber Receipts <noreply@uber.com>")), std::string("uber"));
    CHECK_EQ(idOf(c.match("SEB")), std::string("seb"));        // SMS sender IDs equal to the name
    CHECK_EQ(idOf(c.match("Bolt")), std::string("bolt"));
    CHECK_EQ(idOf(c.match("WISE")), std::string("wise"));
    CHECK_EQ(idOf(c.match("  Signal ")), std::string("signal"));
    CHECK_EQ(idOf(c.match("SEB Banka <info@mailer.example>")), std::string("seb"));  // exact display name
    CHECK_EQ(idOf(c.match("Steam Support <noreply@mailer.example>")), std::string("steam"));
    CHECK_EQ(idOf(c.match("Uber", "Your Uber code")), std::string("uber"));
    CHECK_EQ(idOf(c.match("INFO", "Your Revolut code")), std::string("revolut"));    // distinctive body keyword
    CHECK_EQ(idOf(c.match("TransferWise Team <x@mailer.example>")), std::string("wise"));
    CHECK_EQ(idOf(c.byHint("Bolt")), std::string("bolt"));
}
