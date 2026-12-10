#include <memory>

#include "moveout/account.hpp"
#include "moveout/breach_evidence.hpp"
#include "moveout/breach_exposure_factor.hpp"
#include "moveout/email_evidence.hpp"
#include "moveout/financial_impact_factor.hpp"
#include "moveout/recency_factor.hpp"
#include "moveout/recovery_dependency_factor.hpp"
#include "moveout/sensitivity_factor.hpp"
#include "moveout/uncertainty_factor.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using namespace moveout;

namespace {
const Context& ctx(const std::string& breachCheck = "not_checked") {
    static Context notChecked{Date(th::kToday), "not_checked", "address"};
    static Context checked{Date(th::kToday), "checked", "address"};
    static Context unavailable{Date(th::kToday), "unavailable", "address"};
    if (breachCheck == "checked") return checked;
    if (breachCheck == "unavailable") return unavailable;
    return notChecked;
}

std::unique_ptr<Account> withEmail(const std::string& category, Signal s, int daysAgo = 10, bool inCatalog = true) {
    auto a = std::make_unique<Account>("svc", "Service", category, inCatalog);
    a->addEvidence(std::make_unique<EmailEvidence>("a@svc.example", Date(th::kToday).plusDays(-daysAgo), s,
                                                   s == Signal::CodeOrReset));
    return a;
}

std::unique_ptr<Account> breachOnly(bool passwords, bool inCatalog = true) {
    auto a = std::make_unique<Account>("svc", "Service", "social", inCatalog);
    std::vector<std::string> classes = {"Email addresses"};
    if (passwords) classes.push_back("Passwords");
    a->addEvidence(std::make_unique<BreachEvidence>("breach:svc", Date("2021-03-01"), classes));
    return a;
}

void checkSentence(const FactorResult& r) {
    CHECK(!r.explanation.empty());
    CHECK(r.explanation.back() == '.');
    CHECK_EQ(r.pointsHundredths, r.weight * r.valueHundredths);
}
}  // namespace

TEST_CASE(factor_recovery_dependency_branches) {
    const RecoveryDependencyFactor f(th::riskConfig());
    auto code = withEmail("bank", Signal::CodeOrReset);
    CHECK_EQ(f.evaluate(*code, ctx()).valueHundredths, 90);
    CHECK_EQ(f.evaluate(*code, ctx()).weight, 30);
    checkSentence(f.evaluate(*code, ctx()));
    code->confirmDependency(true);
    CHECK_EQ(f.evaluate(*code, ctx()).valueHundredths, 100);
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::Newsletter), ctx()).valueHundredths, 20);
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::ReceiptOrOrder), ctx()).valueHundredths, 50);
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::VerifyOrWelcome), ctx()).valueHundredths, 50);
    CHECK_EQ(f.evaluate(*breachOnly(true), ctx()).valueHundredths, 50);
    // Decision 10 Dec 2026: status never changes the score, Unrelated included.
    auto unrelated = withEmail("bank", Signal::CodeOrReset);
    unrelated->setStatus(MigrationStatus::Unrelated);
    CHECK_EQ(f.evaluate(*unrelated, ctx()).valueHundredths, 90);
}

TEST_CASE(factor_sensitivity_by_category) {
    const SensitivityFactor f(th::riskConfig());
    const std::pair<const char*, int> expected[] = {
        {"email_cloud", 100}, {"bank", 100},     {"identity", 100}, {"payments", 90},
        {"messaging", 70},    {"developer", 70}, {"social", 60},    {"shopping", 40},
        {"travel", 40},       {"games_media", 40}, {"unknown", 50}};
    for (const auto& e : expected) {
        const auto r = f.evaluate(*withEmail(e.first, Signal::NoSignal), ctx());
        CHECK_EQ(r.valueHundredths, e.second);
        CHECK_EQ(r.weight, 25);
        checkSentence(r);
    }
}

TEST_CASE(factor_financial_impact_by_category) {
    const FinancialImpactFactor f(th::riskConfig());
    const std::pair<const char*, int> expected[] = {{"bank", 100},  {"payments", 100}, {"shopping", 50},
                                                    {"travel", 40}, {"social", 20},    {"email_cloud", 20},
                                                    {"games_media", 20}, {"unknown", 50}};
    for (const auto& e : expected) {
        const auto r = f.evaluate(*withEmail(e.first, Signal::NoSignal), ctx());
        CHECK_EQ(r.valueHundredths, e.second);
        CHECK_EQ(r.weight, 20);
        checkSentence(r);
    }
}

TEST_CASE(factor_breach_exposure_all_states) {
    const BreachExposureFactor f(th::riskConfig());
    auto plain = withEmail("social", Signal::CodeOrReset);
    auto pw = breachOnly(true);
    auto nopw = breachOnly(false);

    const auto notChecked = f.evaluate(*plain, ctx("not_checked"));
    CHECK_EQ(notChecked.valueHundredths, 30);
    CHECK_EQ(notChecked.explanation, std::string("Breach history unknown: no breach check was run."));
    const auto unavailable = f.evaluate(*plain, ctx("unavailable"));
    CHECK_EQ(unavailable.valueHundredths, 30);
    CHECK_EQ(unavailable.explanation, notChecked.explanation);
    const auto none = f.evaluate(*plain, ctx("checked"));
    CHECK_EQ(none.valueHundredths, 0);
    CHECK_EQ(none.explanation, std::string("Checked: no known breach for this service."));
    CHECK_EQ(f.evaluate(*pw, ctx("checked")).valueHundredths, 100);
    CHECK_EQ(f.evaluate(*nopw, ctx("checked")).valueHundredths, 60);
    CHECK(f.evaluate(*pw, ctx("checked")).explanation != f.evaluate(*nopw, ctx("checked")).explanation);
    CHECK_EQ(f.evaluate(*pw, ctx("checked")).weight, 10);
    checkSentence(f.evaluate(*nopw, ctx("checked")));
}

TEST_CASE(factor_recency_boundaries) {
    const RecencyFactor f(th::riskConfig());
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::NoSignal, 90), ctx()).valueHundredths, 100);
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::NoSignal, 91), ctx()).valueHundredths, 60);
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::NoSignal, 365), ctx()).valueHundredths, 60);
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::NoSignal, 366), ctx()).valueHundredths, 30);
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::NoSignal, 0), ctx()).valueHundredths, 100);
    Account undated("svc", "Service", "bank", true);
    undated.addEvidence(std::make_unique<EmailEvidence>("a@svc.example", std::nullopt, Signal::NoSignal, false));
    CHECK_EQ(f.evaluate(undated, ctx()).valueHundredths, 50);
    CHECK_EQ(f.evaluate(*breachOnly(true), ctx()).valueHundredths, 50);  // a breach date is not activity
    CHECK_EQ(f.evaluate(undated, ctx()).weight, 10);
    checkSentence(f.evaluate(undated, ctx()));
}

TEST_CASE(factor_uncertainty_branches) {
    const UncertaintyFactor f(th::riskConfig());
    CHECK_EQ(f.evaluate(*withEmail("unknown", Signal::CodeOrReset, 3, false), ctx()).valueHundredths, 100);
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::Newsletter), ctx()).valueHundredths, 100);  // weak 30
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::NoSignal), ctx()).valueHundredths, 100);    // weak 40
    CHECK_EQ(f.evaluate(*withEmail("shopping", Signal::ReceiptOrOrder), ctx()).valueHundredths, 0);
    CHECK_EQ(f.evaluate(*withEmail("bank", Signal::CodeOrReset), ctx()).valueHundredths, 0);
    CHECK_EQ(f.evaluate(*breachOnly(true, true), ctx()).valueHundredths, 0);     // breach-only, in catalog
    CHECK_EQ(f.evaluate(*breachOnly(true, false), ctx()).valueHundredths, 100);  // breach-only, unknown
    CHECK_EQ(f.evaluate(*breachOnly(true), ctx()).weight, 5);
    checkSentence(f.evaluate(*breachOnly(true), ctx()));
}
