#include "moveout/risk_factor.hpp"

#include <utility>

namespace moveout {

FactorResult RiskFactor::result(int valueHundredths, std::string explanation) const {
    const int w = config_.weight(name());
    return FactorResult{name(), valueHundredths, w, w * valueHundredths, std::move(explanation)};
}

}  // namespace moveout
