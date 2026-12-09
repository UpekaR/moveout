#include "moveout/financial_impact_factor.hpp"

namespace moveout {

std::string FinancialImpactFactor::name() const { return "financial_impact"; }

FactorResult FinancialImpactFactor::evaluate(const Account& account, const Context&) const {
    const int v = config().categoryValue("financial_impact", account.category());
    if (account.category() == "unknown") {
        return result(v, "The service is not recognised, so the financial impact of a takeover is unknown.");
    }
    if (v >= 100) return result(v, "A takeover could move or spend money directly.");
    if (v >= 40) return result(v, "A takeover could lead to purchases or bookings in your name.");
    return result(v, "A takeover is unlikely to cost money directly.");
}

}  // namespace moveout
