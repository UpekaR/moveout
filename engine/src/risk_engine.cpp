#include "moveout/risk_engine.hpp"

#include "moveout/breach_exposure_factor.hpp"
#include "moveout/financial_impact_factor.hpp"
#include "moveout/recency_factor.hpp"
#include "moveout/recovery_dependency_factor.hpp"
#include "moveout/sensitivity_factor.hpp"
#include "moveout/uncertainty_factor.hpp"

namespace moveout {

RiskEngine::RiskEngine(const RiskConfig& config) : config_(config) {
    // Same order as RiskConfig::factorNames().
    factors_.push_back(std::make_unique<RecoveryDependencyFactor>(config));
    factors_.push_back(std::make_unique<SensitivityFactor>(config));
    factors_.push_back(std::make_unique<FinancialImpactFactor>(config));
    factors_.push_back(std::make_unique<BreachExposureFactor>(config));
    factors_.push_back(std::make_unique<RecencyFactor>(config));
    factors_.push_back(std::make_unique<UncertaintyFactor>(config));
}

RiskResult RiskEngine::assess(const Account& account, const Context& context) const {
    RiskResult r;
    int totalHundredths = 0;
    for (const auto& factor : factors_) {  // polymorphic loop over RiskFactor*
        FactorResult fr = factor->evaluate(account, context);
        totalHundredths += fr.pointsHundredths;
        r.factors.push_back(std::move(fr));
    }
    r.score = (totalHundredths + 50) / 100;  // round half up
    r.level = config_.levelFor(r.score);
    return r;
}

}  // namespace moveout
