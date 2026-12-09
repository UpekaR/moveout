#pragma once

#include <memory>
#include <string>

namespace moveout {

// The kind of identifier the user is leaving (never its value: the engine does not receive it).
class Identifier {
public:
    virtual ~Identifier() = default;

    virtual std::string type() const = 0;                   // "email" | "phone"
    virtual std::string noun() const = 0;                   // "email address" | "phone number"
    virtual std::string dependencyExplanation() const = 0;  // why a dependency is a risk
    virtual std::string reassignmentNote() const = 0;       // what happens to the old identifier

    // Factory: "email" or "phone"; throws ValidationError otherwise.
    static std::unique_ptr<Identifier> create(const std::string& type);
};

}  // namespace moveout
