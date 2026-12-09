#include "moveout/user_confirmation.hpp"

namespace moveout {

UserConfirmation::UserConfirmation(Kind kind) : Evidence("user", std::nullopt), kind_(kind) {}

int UserConfirmation::strengthHundredths() const { return 100; }

std::string UserConfirmation::describe() const {
    return kind_ == Kind::Dependency ? "You confirmed this account uses the identifier for sign-in or recovery."
                                     : "You confirmed this account is active.";
}

bool UserConfirmation::impliesRecoveryDependency() const { return kind_ == Kind::Dependency; }

std::string UserConfirmation::source() const { return "user"; }

}  // namespace moveout
