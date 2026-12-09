#pragma once

#include "moveout/risk_factor.hpp"

namespace moveout {

// See CLAUDE.md section 9 and docs/risk-model.md for the values this factor returns.
class RecoveryDependencyFactor : public RiskFactor {
public:
    using RiskFactor::RiskFactor;

    FactorResult evaluate(const Account& account, const Context& context) const override;
    std::string name() const override;
};

}  // namespace moveout
