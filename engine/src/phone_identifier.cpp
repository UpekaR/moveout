#include "moveout/phone_identifier.hpp"

namespace moveout {

std::string PhoneIdentifier::type() const { return "phone"; }

std::string PhoneIdentifier::noun() const { return "phone number"; }

std::string PhoneIdentifier::dependencyExplanation() const {
    return "Services that send login codes by SMS to this number would send them to its next owner.";
}

// Wording from CLAUDE.md section 12; no fixed 45-day period is claimed.
std::string PhoneIdentifier::reassignmentNote() const {
    return "Carriers may give a disconnected number to a new customer after a period that varies by "
           "country and carrier.";
}

}  // namespace moveout
