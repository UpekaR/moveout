#pragma once

#include <optional>
#include <string>
#include <vector>

#include "moveout/analysis_result.hpp"
#include "moveout/date.hpp"

namespace moveout {

// Orders the work and computes the time budget.
class MigrationPlanner {
public:
    // Unresolved (pending, in_progress, needs_check) first by score descending, then name;
    // resolved accounts last. Sets priorityRank starting at 1.
    void prioritise(std::vector<AssessedAccount>& accounts) const;

    // Overload 1: dates. Negative when the deadline has passed (never clamped).
    static int daysRemaining(const Date& today, const Date& deadline);
    // Overload 2: ISO strings; throws ValidationError on bad input.
    static int daysRemaining(const std::string& todayIso, const std::string& deadlineIso);

    // Unresolved critical + high accounts per remaining week, rounded up.
    // weeks = ceil(days / 7), minimum 1; all of them if the deadline has passed; nullopt without a deadline.
    static std::optional<int> pacePerWeek(int unresolvedUrgent, std::optional<int> daysRemaining);
};

}  // namespace moveout
