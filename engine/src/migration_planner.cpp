#include "moveout/migration_planner.hpp"

#include <algorithm>

namespace moveout {

void MigrationPlanner::prioritise(std::vector<AssessedAccount>& accounts) const {
    std::stable_sort(accounts.begin(), accounts.end(), [](const AssessedAccount& a, const AssessedAccount& b) {
        const bool ra = a.account->isResolved();
        const bool rb = b.account->isResolved();
        if (ra != rb) return !ra;  // unresolved first
        if (a.risk.score != b.risk.score) return a.risk.score > b.risk.score;
        if (a.account->name() != b.account->name()) return a.account->name() < b.account->name();
        return a.account->id() < b.account->id();
    });
    int rank = 1;
    for (auto& a : accounts) a.priorityRank = rank++;
}

int MigrationPlanner::daysRemaining(const Date& today, const Date& deadline) { return today.daysUntil(deadline); }

int MigrationPlanner::daysRemaining(const std::string& todayIso, const std::string& deadlineIso) {
    return daysRemaining(Date(todayIso), Date(deadlineIso));
}

std::optional<int> MigrationPlanner::pacePerWeek(int unresolvedUrgent, std::optional<int> days) {
    if (!days) return std::nullopt;
    if (*days < 0) return unresolvedUrgent;  // deadline passed: everything is due now
    const int weeks = std::max(1, (*days + 6) / 7);
    return (unresolvedUrgent + weeks - 1) / weeks;
}

}  // namespace moveout
