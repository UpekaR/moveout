#pragma once

#include <vector>

#include "moveout/evidence.hpp"

namespace moveout {

// A breach record for this service (from a breach check). Not account activity:
// it never sets recency and never implies a recovery dependency.
class BreachEvidence : public Evidence {
public:
    BreachEvidence(std::string senderKey, std::optional<Date> date, std::vector<std::string> dataClasses);

    int strengthHundredths() const override;  // 80
    std::string describe() const override;
    bool impliesRecoveryDependency() const override;
    std::string source() const override;

    // True if any exposed data class mentions passwords (case-insensitive).
    bool exposedPasswords() const;
    const std::vector<std::string>& dataClasses() const { return dataClasses_; }

private:
    std::vector<std::string> dataClasses_;
};

}  // namespace moveout
