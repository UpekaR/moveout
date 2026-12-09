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
    CHECK_EQ(c.services().size(), static_cast<std::size_t>(34));  // every service from the v0.1 array C
    const Service* revolut = c.byId("revolut");
    CHECK(revolut != nullptr);
    if (revolut) {
        CHECK_EQ(revolut->category, std::string("bank"));
        CHECK(!revolut->how.empty());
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
    CHECK(c.match("INFO", "Telegram code") != nullptr);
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
                  R"({"services": [{"id":"a","name":"A","category":"bank","how":"x","domains":["a.com"]},
                                   {"id":"a","name":"B","category":"bank","how":"y","domains":["b.com"]}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("dup.json")), ConfigError);
    th::writeFile(dir.file("noname.json"), R"({"services": [{"id":"a","category":"bank","how":"x","domains":["a.com"]}]})");
    CHECK_THROWS(ServiceCatalog(dir.file("noname.json")), ConfigError);
}
