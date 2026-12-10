#include "moveout/recovery_dependency_factor.hpp"

#include <optional>

namespace moveout {

namespace {
std::string messages(int n) { return std::to_string(n) + (n == 1 ? " message" : " messages"); }

std::string lastOn(const std::optional<Date>& d) { return d ? ", last on " + d->display() : ", undated"; }
}  // namespace

std::string RecoveryDependencyFactor::name() const { return "recovery_dependency"; }

// Migration status is deliberately not consulted: status never changes the score
// (CLAUDE.md section 9; decision of 10 Dec 2026). The "user_denied" (0) value is reserved
// for a future request field and is not produced from schema_version 1.
// Explanations describe the evidence seen, not conclusions (Phase 3).
FactorResult RecoveryDependencyFactor::evaluate(const Account& account, const Context& context) const {
    const std::string table = "recovery_dependency";
    const std::string word = context.identifierWord.empty() ? "identifier" : context.identifierWord;
    if (account.confirmedDependency()) {
        return result(config().value(table, "confirmed"),
                      "You confirmed this account uses this " + word + " for sign-in or recovery.");
    }
    int observed = 0;
    int codes = 0;
    std::optional<Date> lastCode;
    for (const auto& e : account.evidence()) {
        const std::string src = e->source();
        if (src != "email" && src != "sms") continue;
        ++observed;
        if (e->impliesRecoveryDependency()) {
            ++codes;
            if (e->date() && (!lastCode || *lastCode < *e->date())) lastCode = e->date();
        }
    }
    if (account.hasRecoverySignal()) {
        return result(config().value(table, "code_or_reset"),
                      "Login or reset codes were sent to this " + word + ": " + messages(codes) + lastOn(lastCode) + ".");
    }
    if (account.onlyNewsletters()) {
        return result(config().value(table, "newsletter_only"),
                      "Only newsletters or offers were seen (" + messages(observed) +
                          "), which suggests a weak link to sign-in.");
    }
    if (observed == 0) {
        return result(config().value(table, "unknown"),
                      "Only a breach record was seen, so the link to sign-in or recovery is unknown.");
    }
    return result(config().value(table, "unknown"),
                  "No login or reset codes were seen in " + messages(observed) + ", so the recovery link is unknown.");
}

}  // namespace moveout
