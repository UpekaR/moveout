#include "moveout/recovery_dependency_factor.hpp"

namespace moveout {

std::string RecoveryDependencyFactor::name() const { return "recovery_dependency"; }

// Migration status is deliberately not consulted: status never changes the score
// (CLAUDE.md section 9; decision of 10 Dec 2026). The "user_denied" (0) value is reserved
// for a future request field and is not produced from schema_version 1.
FactorResult RecoveryDependencyFactor::evaluate(const Account& account, const Context&) const {
    const std::string table = "recovery_dependency";
    if (account.confirmedDependency()) {
        return result(config().value(table, "confirmed"),
                      "You confirmed this account uses the identifier for sign-in or recovery.");
    }
    if (account.hasRecoverySignal()) {
        return result(config().value(table, "code_or_reset"), "Login or reset codes were sent to this identifier.");
    }
    if (account.onlyNewsletters()) {
        return result(config().value(table, "newsletter_only"),
                      "Only newsletters or offers were seen, which suggests a weak link to sign-in.");
    }
    return result(config().value(table, "unknown"),
                  "No login or reset codes were seen, so the recovery link is unknown.");
}

}  // namespace moveout
