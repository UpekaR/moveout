#pragma once

#include <string>
#include <vector>

#include "moveout/analysis_result.hpp"
#include "moveout/identifier.hpp"
#include "moveout/service.hpp"

namespace moveout {

// Rule-based, one-sentence advice per account and one overall next action.
// Never states that the identifier is safe to abandon.
class RecommendationEngine {
public:
    RecommendationEngine(const Identifier& identifier, std::string scenario);

    std::string forAccount(const Account& account, const RiskResult& risk) const;
    // Expects accounts in priority order.
    std::string nextAction(const std::vector<AssessedAccount>& accounts) const;

    // How the identifier is named for the scenario (Phase 3): "your university address", "your work address",
    // "this email address", "this address" / "this number", "your old number".
    std::string identifierPhrase() const;

    // Where to change the identifier (Phase 5): the catalog path for this identifier type when there is one,
    // otherwise generic guidance naming the service. `generic` is set accordingly.
    std::string howToChange(const std::string& serviceName, const Service* service, bool& generic) const;

private:
    std::string scenarioDeadlinePhrase() const;

    const Identifier& identifier_;
    std::string scenario_;
};

}  // namespace moveout
