#include <memory>
#include <type_traits>
#include <vector>

#include "moveout/breach_evidence.hpp"
#include "moveout/email_evidence.hpp"
#include "moveout/errors.hpp"
#include "moveout/identifier.hpp"
#include "moveout/json_report.hpp"
#include "moveout/markdown_report.hpp"
#include "moveout/risk_engine.hpp"
#include "moveout/sensitivity_factor.hpp"
#include "moveout/recency_factor.hpp"
#include "moveout/sms_evidence.hpp"
#include "moveout/user_confirmation.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using namespace moveout;

static_assert(std::has_virtual_destructor<Evidence>::value, "Evidence needs a virtual destructor");
static_assert(std::has_virtual_destructor<RiskFactor>::value, "RiskFactor needs a virtual destructor");
static_assert(std::has_virtual_destructor<ReportGenerator>::value, "ReportGenerator needs a virtual destructor");
static_assert(std::has_virtual_destructor<Identifier>::value, "Identifier needs a virtual destructor");
static_assert(std::is_abstract<Evidence>::value && std::is_abstract<RiskFactor>::value &&
                  std::is_abstract<ReportGenerator>::value && std::is_abstract<Identifier>::value,
              "base classes are abstract");

namespace {
int g_destroyed = 0;

class CountingEvidence : public Evidence {
public:
    CountingEvidence() : Evidence("probe", std::nullopt) {}
    ~CountingEvidence() override { ++g_destroyed; }
    int strengthHundredths() const override { return 1; }
    std::string describe() const override { return "Probe."; }
    bool impliesRecoveryDependency() const override { return false; }
    std::string source() const override { return "probe"; }
};

class CountingFactor : public RiskFactor {
public:
    using RiskFactor::RiskFactor;
    ~CountingFactor() override { ++g_destroyed; }
    FactorResult evaluate(const Account&, const Context&) const override { return result(0, "Probe."); }
    std::string name() const override { return "uncertainty"; }
};

class CountingReport : public ReportGenerator {
public:
    ~CountingReport() override { ++g_destroyed; }
    std::string generate(const AnalysisResult&) const override { return "probe"; }
    std::string format() const override { return "probe"; }
    std::string fileExtension() const override { return ".probe"; }
    std::string mimeType() const override { return "text/plain"; }
};
}  // namespace

TEST_CASE(polymorphism_evidence_through_base_pointers) {
    std::vector<std::unique_ptr<Evidence>> items;
    items.push_back(std::make_unique<EmailEvidence>("a@x.example", Date("2026-12-01"), Signal::NoSignal, true));
    items.push_back(std::make_unique<SmsEvidence>("x", Date("2026-12-01"), Signal::ReceiptOrOrder, false));
    items.push_back(std::make_unique<BreachEvidence>("breach:x", Date("2020-01-01"), std::vector<std::string>{"Passwords"}));
    items.push_back(std::make_unique<UserConfirmation>(UserConfirmation::Kind::Dependency));
    const int strengths[] = {90, 60, 80, 100};  // has_code upgrades the email to CodeOrReset
    const char* sources[] = {"email", "sms", "breach", "user"};
    const bool recovery[] = {true, false, false, true};
    for (std::size_t i = 0; i < items.size(); ++i) {
        const Evidence& e = *items[i];  // virtual dispatch through the base reference
        CHECK_EQ(e.strengthHundredths(), strengths[i]);
        CHECK_EQ(e.source(), std::string(sources[i]));
        CHECK_EQ(e.impliesRecoveryDependency(), recovery[i]);
        CHECK(!e.describe().empty());
    }
    g_destroyed = 0;
    std::unique_ptr<Evidence> probe = std::make_unique<CountingEvidence>();
    probe.reset();  // deleting through a base pointer runs the derived destructor
    CHECK_EQ(g_destroyed, 1);
}

TEST_CASE(polymorphism_risk_factors_through_base_pointers) {
    std::vector<std::unique_ptr<RiskFactor>> factors;
    factors.push_back(std::make_unique<SensitivityFactor>(th::riskConfig()));
    factors.push_back(std::make_unique<RecencyFactor>(th::riskConfig()));
    Account acc("revolut", "Revolut", "bank", true);
    acc.addEvidence(std::make_unique<EmailEvidence>("a@revolut.com", Date("2026-12-01"), Signal::CodeOrReset, true));
    const Context ctx{Date(th::kToday), "not_checked", "address"};
    CHECK_EQ(factors[0]->name(), std::string("sensitivity"));
    CHECK_EQ(factors[0]->evaluate(acc, ctx).valueHundredths, 100);
    CHECK_EQ(factors[1]->name(), std::string("recency"));
    CHECK_EQ(factors[1]->evaluate(acc, ctx).valueHundredths, 100);
    g_destroyed = 0;
    std::unique_ptr<RiskFactor> probe = std::make_unique<CountingFactor>(th::riskConfig());
    CHECK_EQ(probe->evaluate(acc, ctx).weight, 5);
    probe.reset();
    CHECK_EQ(g_destroyed, 1);
}

TEST_CASE(polymorphism_reports_and_identifiers) {
    std::vector<std::unique_ptr<ReportGenerator>> reports;
    reports.push_back(std::make_unique<JsonReport>());
    reports.push_back(std::make_unique<MarkdownReport>());
    AnalysisResult empty;
    empty.meta.today = th::kToday;
    empty.meta.identifierType = "email";
    empty.meta.scenario = "graduation";
    empty.meta.breachCheck = "not_checked";
    empty.meta.verification = "none";
    empty.summary.byLevel = {{"critical", 0}, {"high", 0}, {"medium", 0}, {"low", 0}};
    CHECK_EQ(reports[0]->format(), std::string("json"));
    CHECK_EQ(reports[1]->format(), std::string("markdown"));
    CHECK(th::json::accept(reports[0]->generate(empty)));
    CHECK(reports[1]->generate(empty).find("# MoveOut migration report") == 0);
    g_destroyed = 0;
    std::unique_ptr<ReportGenerator> probe = std::make_unique<CountingReport>();
    probe.reset();
    CHECK_EQ(g_destroyed, 1);

    const auto email = Identifier::create("email");
    const auto phone = Identifier::create("phone");
    CHECK_EQ(email->type(), std::string("email"));
    CHECK_EQ(phone->type(), std::string("phone"));
    CHECK(email->reassignmentNote() != phone->reassignmentNote());
    CHECK(phone->reassignmentNote().find("45") == std::string::npos);  // no fixed 45 days
    CHECK_THROWS(Identifier::create("fax"), ValidationError);
}
