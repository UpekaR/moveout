#include <memory>

#include "moveout/account.hpp"
#include "moveout/breach_evidence.hpp"
#include "moveout/email_evidence.hpp"
#include "moveout/errors.hpp"
#include "moveout/sms_evidence.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::Account;
using moveout::Confidence;
using moveout::Date;
using moveout::EmailEvidence;
using moveout::Signal;

namespace {
std::unique_ptr<EmailEvidence> mail(const std::string& sender, Signal s, bool code = false) {
    return std::make_unique<EmailEvidence>(sender, Date("2026-12-01"), s, code);
}
}  // namespace

TEST_CASE(streams_twenty_newsletters_stay_weak) {
    Account a("shop", "Shop", "shopping", true);
    for (int i = 0; i < 20; ++i) a.addEvidence(mail("news@shop.example", Signal::Newsletter));
    CHECK_EQ(a.confidenceStrengthHundredths(), 40);  // 30 + at most 10
    CHECK(a.allNonBreachStreamsWeak());
    CHECK_EQ(moveout::strengthBand(a.confidenceStrengthHundredths()), std::string("low"));

    // Through the whole engine: 20 newsletters from one catalog sender stay weak and uncertain.
    th::json req = th::baseRequest("email");
    for (int i = 0; i < 20; ++i) {
        req["evidence"].push_back(th::emailItem("Spotify <news@spotify.com>", "Weekly digest", th::daysBefore(i)));
    }
    const th::json res = th::engine().run(req);
    const th::json* acc = th::findAccount(res, "spotify");
    CHECK(acc != nullptr);
    if (acc) {
        CHECK_EQ((*acc)["confidence_strength_hundredths"].get<int>(), 40);
        CHECK_EQ((*acc)["confidence_strength"].get<std::string>(), std::string("low"));
        CHECK_EQ(th::factorValue(*acc, "uncertainty"), 100);
        CHECK_EQ(th::factorValue(*acc, "recovery_dependency"), 20);
    }
}

TEST_CASE(streams_ten_code_emails_cap_at_95) {
    Account a("bank", "Bank", "bank", true);
    for (int i = 0; i < 10; ++i) a.addEvidence(mail("no-reply@bank.example", Signal::CodeOrReset, true));
    CHECK_EQ(a.confidenceStrengthHundredths(), 95);
    CHECK_EQ(Account::streamStrength({90, 90, 90}), 95);
    CHECK_EQ(Account::streamStrength({70, 60}), 75);
    CHECK_EQ(Account::streamStrength({}), 0);
}

TEST_CASE(streams_two_independent_90_streams_cap_at_95) {
    Account a("bank", "Bank", "bank", true);
    a.addEvidence(mail("no-reply@bank.example", Signal::CodeOrReset, true));
    a.addEvidence(std::make_unique<moveout::SmsEvidence>("bank", Date("2026-12-01"), Signal::CodeOrReset, true));
    CHECK_EQ(a.streamStrengths(true).size(), static_cast<std::size_t>(2));
    CHECK_EQ(a.confidenceStrengthHundredths(), 95);  // 99 before the cap
    CHECK_EQ(Account::noisyOr({90, 90}), 95);
}

TEST_CASE(streams_70_and_60_give_88) {
    Account a("shop", "Shop", "shopping", true);
    a.addEvidence(mail("hello@shop.example", Signal::VerifyOrWelcome));
    a.addEvidence(mail("orders@shop.example", Signal::ReceiptOrOrder));
    CHECK_EQ(a.confidenceStrengthHundredths(), 88);
    CHECK_EQ(Account::noisyOr({70, 60}), 88);
    CHECK_EQ(moveout::strengthBand(88), std::string("high"));
    CHECK_EQ(moveout::strengthBand(50), std::string("medium"));
    CHECK_EQ(moveout::strengthBand(49), std::string("low"));
}

TEST_CASE(streams_user_confirmation_sets_confirmed_confidence) {
    Account a("shop", "Shop", "shopping", true);
    a.addEvidence(mail("hello@shop.example", Signal::VerifyOrWelcome));
    CHECK(a.confidence() == Confidence::Potential);
    a.confirmActive(true);
    CHECK(a.confidence() == Confidence::ConfirmedActive);
    a.confirmActive(true);  // idempotent: still one confirmation object
    int userItems = 0;
    for (const auto& e : a.evidence()) userItems += e->source() == "user" ? 1 : 0;
    CHECK_EQ(userItems, 1);
    a.confirmDependency(true);
    CHECK(a.confidence() == Confidence::ConfirmedDependency);
    a.confirmDependency(false);
    CHECK(a.confidence() == Confidence::ConfirmedActive);
    a.confirmActive(false);
    CHECK(a.confidence() == Confidence::Potential);
    CHECK_EQ(a.confidenceStrengthHundredths(), 70);  // confirmations never change observed strength

    Account b("forum", "Forum", "unknown", false);
    b.addEvidence(std::make_unique<moveout::BreachEvidence>("breach:forum", Date("2020-01-01"),
                                                            std::vector<std::string>{"Passwords"}));
    CHECK(b.confidence() == Confidence::BreachHistory);
    CHECK_THROWS(b.addEvidence(nullptr), moveout::ValidationError);
    CHECK_THROWS(Account("", "x", "bank", true), moveout::ValidationError);
}
