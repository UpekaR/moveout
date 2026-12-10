#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "moveout/account.hpp"
#include "moveout/date.hpp"

namespace moveout {

// One sanitized evidence item exactly as received (CLAUDE.md section 7).
struct RawEvidence {
    std::string source;       // "email" | "sms" | "breach"
    std::string sender;       // email / sms
    std::string text;         // masked subject or SMS body
    std::string serviceHint;  // breach
    std::optional<Date> date;
    bool hasCode = false;
    std::vector<std::string> classes;  // breach data classes
};

struct UserState {
    MigrationStatus status = MigrationStatus::Pending;
    bool confirmedActive = false;
    bool confirmedDependency = false;
};

struct Request {
    explicit Request(Date todayDate) : today(todayDate) {}

    Date today;
    std::string identifierType;  // "email" | "phone"
    std::string provider;
    std::string scenario;
    std::optional<Date> deadline;
    std::string breachCheck;
    std::string verification;
    bool synthetic = false;
    std::string source;                     // "live" | "import" | "demo"; derived when absent
    std::vector<std::string> reports;       // unique values from {"markdown", "html"}; default {"markdown"}
    std::vector<RawEvidence> evidence;
    std::map<std::string, UserState> userStates;
};

// Strict validation of a schema_version 1 request. Every failure throws ValidationError
// with a message that names the field but never repeats its content.
class RequestParser {
public:
    static constexpr std::size_t kMaxRequestBytes = 5u * 1024u * 1024u;
    static constexpr std::size_t kMaxEvidence = 20000;
    static constexpr std::size_t kMaxString = 300;
    static constexpr std::size_t kMaxStateKey = 100;
    static constexpr std::size_t kMaxUserStates = 20000;
    static constexpr std::size_t kMaxClasses = 100;

    static Request parse(const nlohmann::json& request);
};

}  // namespace moveout
