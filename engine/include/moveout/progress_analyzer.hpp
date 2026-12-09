#pragma once

#include <vector>

#include "moveout/analysis_result.hpp"

namespace moveout {

// Counts and progress over assessed accounts. Resolved = migrated, closed or unrelated.
class ProgressAnalyzer {
public:
    // Fills total, byLevel, byStatus, resolved, unresolvedCritical/High and progressPct.
    Summary summarize(const std::vector<AssessedAccount>& accounts) const;

    // resolved / total x 100, rounded half up; 0 when total is 0.
    static int progressPct(int resolved, int total);
};

}  // namespace moveout
