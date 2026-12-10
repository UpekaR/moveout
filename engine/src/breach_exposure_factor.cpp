#include "moveout/breach_exposure_factor.hpp"

#include <optional>

#include "moveout/breach_evidence.hpp"

namespace moveout {

std::string BreachExposureFactor::name() const { return "breach_exposure"; }

FactorResult BreachExposureFactor::evaluate(const Account& account, const Context& context) const {
    const std::string table = "breach_exposure";
    if (context.breachCheck != "checked") {  // not_checked or unavailable (CLAUDE.md 2a item 5)
        return result(config().value(table, "not_checked"), "Breach history unknown: no breach check was run.");
    }
    bool found = false;
    bool passwords = false;
    std::optional<Date> latest;
    for (const auto& e : account.evidence()) {
        if (const auto* b = dynamic_cast<const BreachEvidence*>(e.get())) {
            found = true;
            if (b->exposedPasswords()) passwords = true;
            if (b->date() && (!latest || *latest < *b->date())) latest = b->date();
        }
    }
    const std::string inYear = latest ? " in " + std::to_string(latest->year()) : "";
    if (passwords) {
        return result(config().value(table, "with_passwords"),
                      "Checked: a breach of this service" + inYear + " exposed passwords.");
    }
    if (found) {
        return result(config().value(table, "without_passwords"),
                      "Checked: a breach of this service" + inYear + " exposed personal data but not passwords.");
    }
    return result(config().value(table, "checked_none"), "Checked: no known breach for this service.");
}

}  // namespace moveout
