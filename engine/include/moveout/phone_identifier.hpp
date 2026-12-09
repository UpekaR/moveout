#pragma once

#include "moveout/identifier.hpp"

namespace moveout {

class PhoneIdentifier : public Identifier {
public:
    std::string type() const override;
    std::string noun() const override;
    std::string dependencyExplanation() const override;
    std::string reassignmentNote() const override;
};

}  // namespace moveout
