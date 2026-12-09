#include "moveout/uncertainty_factor.hpp"

namespace moveout {

std::string UncertaintyFactor::name() const { return "uncertainty"; }

// CLAUDE.md 2a item 4: uncertain if the service is not in the catalog, or if every
// non-breach evidence stream is weak (< 50). Breach-only catalog accounts are certain.
FactorResult UncertaintyFactor::evaluate(const Account& account, const Context&) const {
    const std::string table = "uncertainty";
    if (!account.inCatalog()) {
        return result(config().value(table, "uncertain"), "The sender is not in the service catalog.");
    }
    if (account.hasNonBreachEvidence() && account.allNonBreachStreamsWeak()) {
        return result(config().value(table, "uncertain"), "All evidence for this account is weak.");
    }
    return result(config().value(table, "certain"), "The service is known and the evidence is not weak.");
}

}  // namespace moveout
