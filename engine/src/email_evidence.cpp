#include "moveout/email_evidence.hpp"

#include <utility>

namespace moveout {

EmailEvidence::EmailEvidence(std::string senderKey, std::optional<Date> date, Signal signal, bool hasCode)
    : Evidence(std::move(senderKey), std::move(date)),
      signal_(hasCode ? Signal::CodeOrReset : signal),
      hasCode_(hasCode) {}

int EmailEvidence::strengthHundredths() const { return signalStrengthHundredths(signal_); }

std::string EmailEvidence::describe() const { return "Email with " + signalName(signal_) + "."; }

bool EmailEvidence::impliesRecoveryDependency() const { return signal_ == Signal::CodeOrReset; }

std::string EmailEvidence::source() const { return "email"; }

bool EmailEvidence::hasCode() const { return hasCode_; }

bool EmailEvidence::isNewsletter() const { return signal_ == Signal::Newsletter; }

}  // namespace moveout
