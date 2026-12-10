#include "moveout/sensitivity_factor.hpp"

namespace moveout {

namespace {
// Readable category names for explanations (Phase 5). The ids in config/ and the values are unchanged;
// "developer" also covers work and productivity tools such as Slack or Canva.
std::string categoryLabel(const std::string& id) {
    if (id == "email_cloud") return "email and cloud";
    if (id == "games_media") return "games and media";
    if (id == "developer") return "work and productivity";
    return id;
}
}  // namespace

std::string SensitivityFactor::name() const { return "sensitivity"; }

FactorResult SensitivityFactor::evaluate(const Account& account, const Context&) const {
    const int v = config().categoryValue("sensitivity", account.category());
    if (account.category() == "unknown") {
        return result(v, "The service is not recognised, so its sensitivity is unknown.");
    }
    return result(v, "Accounts in the category '" + categoryLabel(account.category()) + "' have this level of sensitivity.");
}

}  // namespace moveout
