#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "moveout/account.hpp"
#include "moveout/risk_engine.hpp"

namespace moveout {

struct AssessedAccount {
    std::unique_ptr<Account> account;
    RiskResult risk;
    std::string recommendation;
    std::string how;  // where to change the identifier (catalog text; empty for unknown services)
    std::string url;
    int priorityRank = 0;
};

struct Summary {
    int total = 0;
    std::map<std::string, int> byLevel;   // critical, high, medium, low
    std::map<std::string, int> byStatus;  // the six status names
    int resolved = 0;
    int unresolvedCritical = 0;
    int unresolvedHigh = 0;
    std::optional<int> daysRemaining;  // nullopt: no deadline; negative: deadline passed
    int progressPct = 0;
    std::optional<int> pacePerWeek;    // nullopt when there is no deadline
    int ignoredPersonal = 0;
    int ignoredUnmatched = 0;
    int mergedDuplicates = 0;
};

struct RequestMeta {
    std::string today;
    std::string identifierType;
    std::string provider;
    std::string scenario;
    std::optional<std::string> deadline;
    std::string breachCheck;
    std::string verification;
    bool synthetic = false;
};

// Everything the reports need. Produced by Engine, consumed by ReportGenerator subclasses.
struct AnalysisResult {
    RequestMeta meta;
    std::vector<AssessedAccount> accounts;  // in priority order
    Summary summary;
    std::string nextAction;
    std::string identifierNote;
};

}  // namespace moveout
