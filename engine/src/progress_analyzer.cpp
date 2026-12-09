#include "moveout/progress_analyzer.hpp"

namespace moveout {

Summary ProgressAnalyzer::summarize(const std::vector<AssessedAccount>& accounts) const {
    Summary s;
    for (const char* level : {"critical", "high", "medium", "low"}) s.byLevel[level] = 0;
    for (const auto& name : allStatusNames()) s.byStatus[name] = 0;

    for (const auto& a : accounts) {
        ++s.total;
        ++s.byLevel[a.risk.level];
        ++s.byStatus[toString(a.account->status())];
        if (a.account->isResolved()) {
            ++s.resolved;
        } else if (a.risk.level == "critical") {
            ++s.unresolvedCritical;
        } else if (a.risk.level == "high") {
            ++s.unresolvedHigh;
        }
    }
    s.progressPct = progressPct(s.resolved, s.total);
    return s;
}

int ProgressAnalyzer::progressPct(int resolved, int total) {
    if (total <= 0) return 0;
    return (resolved * 200 + total) / (2 * total);  // round half up without floating point
}

}  // namespace moveout
