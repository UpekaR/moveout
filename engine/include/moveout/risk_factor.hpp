#pragma once

#include <string>

#include "moveout/account.hpp"
#include "moveout/date.hpp"
#include "moveout/risk_config.hpp"

namespace moveout {

// Request-wide facts a factor may need. "today" always comes from the request.
struct Context {
    Date today;
    std::string breachCheck;     // "not_checked" | "checked" | "unavailable"
    std::string identifierWord;  // "address" | "number": used in evidence-based explanations
};

// One factor's contribution. All numbers are integers (hundredths), see CLAUDE.md 2a item 4.
struct FactorResult {
    std::string name;
    int valueHundredths;   // 0..100
    int weight;            // 0..100, all weights sum to 100
    int pointsHundredths;  // weight * valueHundredths
    std::string explanation;
};

// Abstract base of the six risk factors. RiskEngine evaluates them through base pointers.
class RiskFactor {
public:
    explicit RiskFactor(const RiskConfig& config) : config_(config) {}
    virtual ~RiskFactor() = default;

    RiskFactor(const RiskFactor&) = delete;
    RiskFactor& operator=(const RiskFactor&) = delete;

    virtual FactorResult evaluate(const Account& account, const Context& context) const = 0;
    virtual std::string name() const = 0;

protected:
    const RiskConfig& config() const { return config_; }
    // Builds a result with this factor's weight; points = weight x value.
    FactorResult result(int valueHundredths, std::string explanation) const;

private:
    const RiskConfig& config_;
};

}  // namespace moveout
