#include "moveout/breach_evidence.hpp"

#include <utility>

#include "moveout/text_util.hpp"

namespace moveout {

BreachEvidence::BreachEvidence(std::string senderKey, std::optional<Date> date,
                               std::vector<std::string> dataClasses)
    : Evidence(std::move(senderKey), std::move(date)), dataClasses_(std::move(dataClasses)) {}

int BreachEvidence::strengthHundredths() const { return 80; }

std::string BreachEvidence::describe() const {
    return exposedPasswords() ? "Breach record that exposed passwords." : "Breach record without exposed passwords.";
}

bool BreachEvidence::impliesRecoveryDependency() const { return false; }

std::string BreachEvidence::source() const { return "breach"; }

bool BreachEvidence::exposedPasswords() const {
    for (const auto& c : dataClasses_) {
        if (text::toLower(c).find("password") != std::string::npos) return true;
    }
    return false;
}

}  // namespace moveout
