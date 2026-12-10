#include "moveout/engine.hpp"

#include "moveout/discovery.hpp"
#include "moveout/errors.hpp"
#include "moveout/identifier.hpp"
#include "moveout/json_report.hpp"
#include "moveout/migration_planner.hpp"
#include "moveout/progress_analyzer.hpp"
#include "moveout/recommendation_engine.hpp"

namespace moveout {

namespace {
std::string joinPath(const std::string& dir, const std::string& file) {
    if (dir.empty()) return file;
    const char last = dir.back();
    return (last == '/' || last == '\\') ? dir + file : dir + "/" + file;
}

void checkCategories(const ServiceCatalog& catalog, const RiskConfig& config) {
    for (const auto& svc : catalog.services()) {
        config.categoryValue("sensitivity", svc.category);       // throws ConfigError if missing
        config.categoryValue("financial_impact", svc.category);
    }
}
}  // namespace

Engine::Engine(const std::string& configDir)
    : config_(joinPath(configDir, "risk_weights.json")),
      catalog_(joinPath(configDir, "services.json")),
      riskEngine_(config_) {
    checkCategories(catalog_, config_);
}

AnalysisResult Engine::analyze(const Request& req) const {
    const std::unique_ptr<Identifier> identifier = Identifier::create(req.identifierType);
    const RecommendationEngine advisor(*identifier, req.scenario);
    const Context context{req.today, req.breachCheck, req.identifierType == "phone" ? "number" : "address"};

    DiscoveryResult found = Discovery(catalog_).discover(req.evidence);

    AnalysisResult result;
    result.meta.today = req.today.iso();
    result.meta.identifierType = req.identifierType;
    result.meta.provider = req.provider;
    result.meta.scenario = req.scenario;
    if (req.deadline) result.meta.deadline = req.deadline->iso();
    result.meta.breachCheck = req.breachCheck;
    result.meta.verification = req.verification;
    result.meta.synthetic = req.synthetic;
    result.meta.source = req.source;
    result.meta.reports = req.reports;
    for (const auto& name : RiskConfig::factorNames()) result.method.weights.emplace_back(name, config_.weight(name));
    result.method.critical = config_.threshold("critical");
    result.method.high = config_.threshold("high");
    result.method.medium = config_.threshold("medium");

    for (auto& acc : found.accounts) {
        const auto st = req.userStates.find(acc->id());
        if (st != req.userStates.end()) {
            acc->setStatus(st->second.status);
            acc->confirmActive(st->second.confirmedActive);
            acc->confirmDependency(st->second.confirmedDependency);
        }
        AssessedAccount a;
        a.risk = riskEngine_.assess(*acc, context);
        a.recommendation = advisor.forAccount(*acc, a.risk);
        const Service* svc = catalog_.byId(acc->id());
        a.how = advisor.howToChange(acc->name(), svc, a.howIsGeneric);
        if (svc) a.url = svc->url;
        a.account = std::move(acc);
        result.accounts.push_back(std::move(a));
    }

    MigrationPlanner planner;
    planner.prioritise(result.accounts);

    result.summary = ProgressAnalyzer().summarize(result.accounts);
    result.summary.ignoredPersonal = found.ignoredPersonal;
    result.summary.ignoredUnmatched = found.ignoredUnmatched;
    result.summary.mergedDuplicates = found.mergedDuplicates;
    if (req.deadline) result.summary.daysRemaining = MigrationPlanner::daysRemaining(req.today, *req.deadline);
    result.summary.pacePerWeek = MigrationPlanner::pacePerWeek(
        result.summary.unresolvedCritical + result.summary.unresolvedHigh, result.summary.daysRemaining);

    result.nextAction = advisor.nextAction(result.accounts);
    result.identifierNote = identifier->dependencyExplanation() + " " + identifier->reassignmentNote();
    return result;
}

nlohmann::json Engine::run(const nlohmann::json& request) const {
    const Request req = RequestParser::parse(request);
    return JsonReport().build(analyze(req));
}

}  // namespace moveout
