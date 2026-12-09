#pragma once

#include <memory>
#include <string>
#include <vector>

#include "moveout/risk_factor.hpp"

namespace moveout {

struct RiskResult {
    int score = 0;  // 0..100
    std::string level;
    std::vector<FactorResult> factors;
};

// Weighted, explainable risk model. Evaluates every factor polymorphically.
class RiskEngine {
public:
    explicit RiskEngine(const RiskConfig& config);

    RiskEngine(const RiskEngine&) = delete;
    RiskEngine& operator=(const RiskEngine&) = delete;

    // score = (sum of weight x value_hundredths + 50) / 100, integer arithmetic only.
    RiskResult assess(const Account& account, const Context& context) const;

private:
    const RiskConfig& config_;
    std::vector<std::unique_ptr<RiskFactor>> factors_;
};

}  // namespace moveout
