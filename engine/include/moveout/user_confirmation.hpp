#pragma once

#include "moveout/evidence.hpp"

namespace moveout {

// The user's own statement about an account. The only evidence that can make
// confidence "confirmed_active" or "confirmed_dependency".
class UserConfirmation : public Evidence {
public:
    enum class Kind { Active, Dependency };

    explicit UserConfirmation(Kind kind);

    int strengthHundredths() const override;  // 100: the user knows best
    std::string describe() const override;
    bool impliesRecoveryDependency() const override;
    std::string source() const override;  // "user"

    Kind kind() const { return kind_; }

private:
    Kind kind_;
};

}  // namespace moveout
