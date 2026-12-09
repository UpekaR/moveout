#include "moveout/identifier.hpp"

#include "moveout/email_identifier.hpp"
#include "moveout/errors.hpp"
#include "moveout/phone_identifier.hpp"

namespace moveout {

std::unique_ptr<Identifier> Identifier::create(const std::string& type) {
    if (type == "email") return std::make_unique<EmailIdentifier>();
    if (type == "phone") return std::make_unique<PhoneIdentifier>();
    throw ValidationError("identifier.type must be email or phone");
}

}  // namespace moveout
