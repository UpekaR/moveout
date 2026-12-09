#pragma once

#include <optional>
#include <string>

#include "moveout/date.hpp"

namespace moveout {

// What a single message says about the account (CLAUDE.md section 2a item 8).
enum class Signal { CodeOrReset, VerifyOrWelcome, ReceiptOrOrder, NoSignal, Newsletter };

// Item strength in hundredths: code/reset 90, verify/welcome 70, receipt/order 60,
// catalog sender without a signal 40, newsletter/marketing 30.
int signalStrengthHundredths(Signal s);
std::string signalName(Signal s);

// Abstract base of every piece of evidence an Account can own.
class Evidence {
public:
    Evidence(std::string senderKey, std::optional<Date> date);
    virtual ~Evidence() = default;

    Evidence(const Evidence&) = delete;
    Evidence& operator=(const Evidence&) = delete;

    virtual int strengthHundredths() const = 0;
    virtual std::string describe() const = 0;  // one short, non-sensitive sentence
    virtual bool impliesRecoveryDependency() const = 0;
    virtual std::string source() const = 0;    // "email" | "sms" | "breach" | "user"

    // Optional properties with neutral defaults; subclasses override where meaningful.
    virtual bool hasCode() const { return false; }
    virtual bool isNewsletter() const { return false; }

    const std::string& senderKey() const { return senderKey_; }
    const std::optional<Date>& date() const { return date_; }

private:
    std::string senderKey_;     // normalised sender: groups items into streams
    std::optional<Date> date_;  // nullopt when undated
};

}  // namespace moveout
