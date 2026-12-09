#include "moveout/sensitivity_factor.hpp"

namespace moveout {

std::string SensitivityFactor::name() const { return "sensitivity"; }

FactorResult SensitivityFactor::evaluate(const Account& account, const Context&) const {
    const int v = config().categoryValue("sensitivity", account.category());
    if (account.category() == "unknown") {
        return result(v, "The service is not recognised, so its sensitivity is unknown.");
    }
    return result(v, "Accounts in the category '" + account.category() + "' have this level of sensitivity.");
}

}  // namespace moveout
