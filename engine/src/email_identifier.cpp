#include "moveout/email_identifier.hpp"

namespace moveout {

std::string EmailIdentifier::type() const { return "email"; }

std::string EmailIdentifier::noun() const { return "email address"; }

std::string EmailIdentifier::dependencyExplanation() const {
    return "Services that send password resets to this address would send them to whoever controls it next.";
}

// Wording from CLAUDE.md section 12; no fixed deletion period is claimed.
std::string EmailIdentifier::reassignmentNote() const {
    return "Some providers and institutions delete addresses; some may later reissue them. "
           "Either way, password resets sent there stop reaching you.";
}

}  // namespace moveout
