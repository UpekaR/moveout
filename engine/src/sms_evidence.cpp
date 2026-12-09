#include "moveout/sms_evidence.hpp"

#include <utility>

namespace moveout {

SmsEvidence::SmsEvidence(std::string senderKey, std::optional<Date> date, Signal signal, bool hasCode)
    : Evidence(std::move(senderKey), std::move(date)),
      signal_(hasCode ? Signal::CodeOrReset : signal),
      hasCode_(hasCode) {}

int SmsEvidence::strengthHundredths() const { return signalStrengthHundredths(signal_); }

std::string SmsEvidence::describe() const { return "SMS with " + signalName(signal_) + "."; }

bool SmsEvidence::impliesRecoveryDependency() const { return signal_ == Signal::CodeOrReset; }

std::string SmsEvidence::source() const { return "sms"; }

bool SmsEvidence::hasCode() const { return hasCode_; }

bool SmsEvidence::isNewsletter() const { return signal_ == Signal::Newsletter; }

}  // namespace moveout
