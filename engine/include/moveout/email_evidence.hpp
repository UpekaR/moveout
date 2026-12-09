#pragma once

#include "moveout/evidence.hpp"

namespace moveout {

// One email header (sender + masked subject) that points to an account.
class EmailEvidence : public Evidence {
public:
    EmailEvidence(std::string senderKey, std::optional<Date> date, Signal signal, bool hasCode);

    int strengthHundredths() const override;
    std::string describe() const override;
    bool impliesRecoveryDependency() const override;
    std::string source() const override;
    bool hasCode() const override;
    bool isNewsletter() const override;

    Signal signal() const { return signal_; }

private:
    Signal signal_;
    bool hasCode_;
};

}  // namespace moveout
