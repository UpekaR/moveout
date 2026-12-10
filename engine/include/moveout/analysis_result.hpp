#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "moveout/account.hpp"
#include "moveout/risk_engine.hpp"

namespace moveout {

struct AssessedAccount {
    std::unique_ptr<Account> account;
    RiskResult risk;
    std::string recommendation;
    std::string how;          // where to change the identifier, for this identifier type (never empty)
    bool howIsGeneric = true; // true when `how` is the generic text, not a catalog path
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
    std::string source = "import";            // "live" | "import" | "demo" (Phase 4, set by Python)
    std::vector<std::string> reports{"markdown"};  // report texts to embed in the JSON response
};

// Method values as loaded from config/risk_weights.json, so reports describe the model actually used.
struct MethodInfo {
    std::vector<std::pair<std::string, int>> weights;  // factor name -> weight, in factor order
    int critical = 70;
    int high = 50;
    int medium = 30;
};

// Everything the reports need. Produced by Engine, consumed by ReportGenerator subclasses.
struct AnalysisResult {
    RequestMeta meta;
    MethodInfo method;
    std::vector<AssessedAccount> accounts;  // in priority order
    Summary summary;
    std::string nextAction;
    std::string identifierNote;
};

}  // namespace moveout
