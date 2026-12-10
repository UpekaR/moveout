#include "moveout/recommendation_engine.hpp"

#include <utility>

namespace moveout {

RecommendationEngine::RecommendationEngine(const Identifier& identifier, std::string scenario)
    : identifier_(identifier), scenario_(std::move(scenario)) {}

std::string RecommendationEngine::identifierPhrase() const {
    if (scenario_ == "graduation") return "your university address";
    if (scenario_ == "leaving_job") return "your work address";
    if (scenario_ == "closing_email") return "this email address";
    if (scenario_ == "phone_change") return "your old number";
    return identifier_.type() == "phone" ? "this number" : "this address";  // moving_country
}

std::string RecommendationEngine::howToChange(const std::string& serviceName, const Service* service,
                                              bool& generic) const {
    const bool phone = identifier_.type() == "phone";
    if (service) {
        const std::string& path = phone ? service->howPhone : service->howEmail;
        if (!path.empty()) {
            generic = false;
            return path;
        }
    }
    generic = true;
    if (phone) {
        return "Sign in to " + serviceName + ", open your account or security settings, change the phone number, "
               "then check that two-step verification and recovery use the new number.";
    }
    return "Sign in to " + serviceName + ", open your account or security settings, change the email address, "
           "then check that password-reset and recovery options use the new address.";
}

std::string RecommendationEngine::scenarioDeadlinePhrase() const {
    return "before " + identifierPhrase() + " stops working";
}

std::string RecommendationEngine::forAccount(const Account& account, const RiskResult& risk) const {
    const std::string noun = identifier_.noun();
    const std::string& name = account.name();
    switch (account.status()) {
        case MigrationStatus::Migrated:
            return "Done: keep the old " + noun + " working until you have signed in to " + name +
                   " once with the new one.";
        case MigrationStatus::Closed: return "Closed: no further action is needed for " + name + ".";
        case MigrationStatus::Unrelated: return "Marked unrelated: " + name + " is left out of the plan.";
        case MigrationStatus::NeedsCheck:
            return "Sign in to " + name + " and check whether it still uses this " + noun + ".";
        case MigrationStatus::InProgress:
            return "Finish changing the " + noun + " in " + name + " and confirm you can sign in with the new one.";
        case MigrationStatus::Pending: break;
    }
    if (!account.inCatalog()) {
        return "Find out which service " + name + " is, sign in and replace the old " + noun + ".";
    }
    if (risk.level == "critical") {
        if (account.hasRecoverySignal() || account.confirmedDependency()) {
            return "Change the " + noun + " in " + name + " first: it receives login or reset codes.";
        }
        return "Change the " + noun + " in " + name + " first: a takeover would cause serious harm.";
    }
    if (risk.level == "high") return "Update the " + noun + " in " + name + " soon and check its recovery options.";
    if (risk.level == "medium") return "Update the " + noun + " in " + name + " before the deadline.";
    return "Update " + name + " when convenient, or close it if you no longer use it.";
}

std::string RecommendationEngine::nextAction(const std::vector<AssessedAccount>& accounts) const {
    std::vector<std::string> urgent;
    std::vector<std::string> other;
    for (const auto& a : accounts) {
        if (a.account->isResolved()) continue;
        if (a.risk.level == "critical" || a.risk.level == "high") {
            urgent.push_back(a.account->name());
        } else {
            other.push_back(a.account->name());
        }
    }
    auto names = [](const std::vector<std::string>& v) {
        return v.size() == 1 ? v[0] : v[0] + " and " + v[1];
    };
    if (!urgent.empty()) {
        return "Start with " + names(urgent) + " " + scenarioDeadlinePhrase() + ": " +
               (urgent.size() == 1 ? "it is" : "they are") + " the highest-risk unresolved " +
               (urgent.size() == 1 ? "account." : "accounts.");
    }
    if (!other.empty()) {
        return "No unresolved critical or high-risk accounts remain. Next, review " + names(other) +
               " " + scenarioDeadlinePhrase() + ".";
    }
    return "No unresolved potential accounts remain in this analysis. Discovery may be incomplete, so keep " +
           identifierPhrase() + " working for as long as you can.";
}

}  // namespace moveout
