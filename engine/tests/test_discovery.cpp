#include "moveout/discovery.hpp"
#include "moveout/text_util.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::Date;
using moveout::Discovery;
using moveout::RawEvidence;
using moveout::Signal;

namespace {
RawEvidence email(const std::string& sender, const std::string& text, bool hasCode = false) {
    RawEvidence e;
    e.source = "email";
    e.sender = sender;
    e.text = text;
    e.date = Date("2026-12-01");
    e.hasCode = hasCode;
    return e;
}
RawEvidence sms(const std::string& sender, const std::string& text, bool hasCode) {
    RawEvidence e = email(sender, text, hasCode);
    e.source = "sms";
    return e;
}
RawEvidence breach(const std::string& hint) {
    RawEvidence e;
    e.source = "breach";
    e.serviceHint = hint;
    e.date = Date("2020-05-01");
    e.classes = {"Email addresses", "Passwords"};
    return e;
}
moveout::DiscoveryResult run(const std::vector<RawEvidence>& items) {
    return Discovery(th::catalog()).discover(items);
}
}  // namespace

TEST_CASE(discovery_matches_sender_not_subject) {
    // A friend on free mail writes about an Apple receipt: not an Apple account.
    auto r = run({email("Anna Berzina <anna.berzina@gmail.com>", "Your Apple receipt")});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredPersonal, 1);
    // A non-free-mail unknown sender mentioning Apple without an account signal: ignored too.
    r = run({email("Weekly News <news@randomshop.example>", "Your Apple receipt")});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredUnmatched, 1);
}

TEST_CASE(discovery_personal_mail_filter_counted) {
    auto r = run({email("Anna <anna@gmail.com>", "Dinner on Friday?"),
                  email("Peter <peter@icloud.com>", "Your account photos"),  // signal word, still a person
                  email("Maris <maris@gmx.de>", "Hello"),
                  email("Revolut <no-reply@revolut.com>", "Statement")});
    CHECK_EQ(r.ignoredPersonal, 3);
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
}

TEST_CASE(discovery_unknown_sender_with_and_without_signal) {
    auto r = run({email("Nova Shop <no-reply@mail.novashop.co.uk>", "Confirm your account")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) {
        CHECK_EQ(r.accounts[0]->id(), std::string("u:novashop.co.uk"));
        CHECK_EQ(r.accounts[0]->name(), std::string("novashop.co.uk"));
        CHECK_EQ(r.accounts[0]->category(), std::string("unknown"));
        CHECK(!r.accounts[0]->inCatalog());
    }
    r = run({email("Nova Shop <deals@novashop.co.uk>", "Big weekend")});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredUnmatched, 1);
}

TEST_CASE(discovery_sms_with_and_without_code) {
    auto r = run({sms("NovaPay", "Your login code is", true)});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) {
        CHECK_EQ(r.accounts[0]->id(), std::string("u:sms:novapay"));
        CHECK_EQ(r.accounts[0]->name(), std::string("NovaPay"));
    }
    r = run({sms("PROMO", "Visit our store", false)});
    CHECK(r.accounts.empty());
    r = run({sms("Revolut", "Card payment", false)});  // catalog match needs no code
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
}

TEST_CASE(discovery_email_sms_breach_same_service_one_account) {
    auto r = run({email("Revolut <no-reply@revolut.com>", "Your verification code", true),
                  sms("Revolut", "Your code is", true), breach("revolut.com")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) {
        CHECK_EQ(r.accounts[0]->id(), std::string("revolut"));
        CHECK_EQ(r.accounts[0]->evidenceSummary().size(), static_cast<std::size_t>(3));
        CHECK_EQ(r.accounts[0]->evidence().size(), static_cast<std::size_t>(3));
    }
}

TEST_CASE(discovery_dedup_by_domain) {
    auto r = run({email("A <a@mail.novashop.co.uk>", "Reset your password"),
                  email("B <b@news.novashop.co.uk>", "Welcome to your account"),
                  email("Revolut <no-reply@revolut.com>", "Code", true),
                  email("Revolut Support <support@mail.revolut.com>", "Security notice")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(2));
    for (const auto& a : r.accounts) CHECK_EQ(a->evidence().size(), static_cast<std::size_t>(2));
}

TEST_CASE(discovery_signal_classification) {
    CHECK(Discovery::classify("anything", true) == Signal::CodeOrReset);
    CHECK(Discovery::classify("Reset your password", false) == Signal::CodeOrReset);
    CHECK(Discovery::classify("Please verify your email", false) == Signal::VerifyOrWelcome);
    CHECK(Discovery::classify("Welcome to Spotify", false) == Signal::VerifyOrWelcome);
    CHECK(Discovery::classify("Your order has shipped", false) == Signal::ReceiptOrOrder);
    CHECK(Discovery::classify("Weekly digest", false) == Signal::Newsletter);
    CHECK(Discovery::classify("Up to 50% off", false) == Signal::Newsletter);
    CHECK(Discovery::classify("Hello", false) == Signal::NoSignal);
    CHECK(Discovery::hasAccountSignal("Sign in from a new device"));
    CHECK(!Discovery::hasAccountSignal("Big weekend"));
}

// Regression: an unknown sender whose display name contains an ambiguous service name becomes an
// unknown account (with an account signal) or is ignored, but never the catalog service.
TEST_CASE(discovery_ambiguous_names_do_not_become_catalog_accounts) {
    auto r = run({email("Wise Owl Books <orders@wiseowl.example>", "Your order"),
                  email("Lightning Bolt Gym <hello@boltgym.example>", "Weekly offer"),
                  sms("INFO", "Send a signal when you arrive", false)});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredUnmatched, 3);

    r = run({email("Wise Owl Books <orders@wiseowl.example>", "Confirm your account")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) {
        CHECK_EQ(r.accounts[0]->id(), std::string("u:wiseowl.example"));
        CHECK(!r.accounts[0]->inCatalog());
    }

    // A service name on a free-mail account is a person (or a phishing attempt), never the service.
    r = run({email("Revolut Support <helpdesk.revolut@gmail.com>", "Reset your password")});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredPersonal, 1);

    // Genuine senders still produce the catalog account.
    r = run({email("Wise <noreply@wise.com>", "Your verification code", true), sms("Bolt", "Your code", true)});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(2));
}

// Phase 2: backend/sanitize.py sends senders without '@' ("Name <domain>"). The engine must read the
// domain from that form and keep different sanitised people in separate streams.
TEST_CASE(discovery_address_free_sender_form) {
    using moveout::text::parseSender;
    auto p = parseSender("Revolut <revolut.com>");
    CHECK_EQ(p.displayName, std::string("Revolut"));
    CHECK_EQ(p.domain, std::string("revolut.com"));
    p = parseSender("person-kxqzvbtm <GMAIL.com>");
    CHECK_EQ(p.domain, std::string("gmail.com"));
    p = parseSender("<mail.novashop.co.uk>");
    CHECK_EQ(p.domain, std::string("mail.novashop.co.uk"));
    CHECK_EQ(parseSender("Weird <not a domain>").domain, std::string(""));
    CHECK_EQ(parseSender("Weird <localhost>").domain, std::string(""));
    CHECK_EQ(parseSender("Weird <.com>").domain, std::string(""));
    // The '@' form is unchanged.
    CHECK_EQ(parseSender("Revolut <no-reply@revolut.com>").domain, std::string("revolut.com"));

    // Catalog match by domain, display name dropped by the sanitiser.
    auto r = run({email("<revolut.com>", "Statement")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) CHECK_EQ(r.accounts[0]->id(), std::string("revolut"));

    // Unknown service in address-free form still becomes a u: account.
    r = run({email("Nova Shop <mail.novashop.co.uk>", "Confirm your account")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) CHECK_EQ(r.accounts[0]->id(), std::string("u:novashop.co.uk"));

    // Sanitised free-mail people count as personal, not unmatched, even with account words.
    r = run({email("person-abcdefgh <gmail.com>", "Your account"), email("person-zyxwvuts <gmx.de>", "Hello")});
    CHECK(r.accounts.empty());
    CHECK_EQ(r.ignoredPersonal, 2);
    CHECK_EQ(r.ignoredUnmatched, 0);
}

TEST_CASE(discovery_address_free_senders_keep_separate_streams) {
    // Two sanitised senders of one unknown service with different display names: two streams.
    auto r = run({email("Nova Shop <novashop.example>", "Confirm your account"),
                  email("Nova Shop Support <novashop.example>", "Confirm your account")});
    CHECK_EQ(r.accounts.size(), static_cast<std::size_t>(1));
    if (!r.accounts.empty()) CHECK_EQ(r.accounts[0]->streamStrengths(false).size(), static_cast<std::size_t>(2));
    // The same sanitised sender twice: one stream, bonus only (70 + 5).
    r = run({email("Nova Shop <novashop.example>", "Confirm your account"),
             email("nova shop <NOVASHOP.example>", "Confirm your account")});
    if (!r.accounts.empty()) {
        const auto s = r.accounts[0]->streamStrengths(false);
        CHECK_EQ(s.size(), static_cast<std::size_t>(1));
        if (!s.empty()) CHECK_EQ(s[0], 75);
    }
}
