#include <memory>
#include <vector>

#include "moveout/progress_analyzer.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using namespace moveout;

namespace {
AssessedAccount make(const std::string& name, int score, MigrationStatus status) {
    AssessedAccount a;
    a.account = std::make_unique<Account>("id:" + name, name, "bank", true);
    a.account->setStatus(status);
    a.risk.score = score;
    a.risk.level = th::riskConfig().levelFor(score);
    return a;
}
}  // namespace

TEST_CASE(progress_counts_by_level_and_status) {
    std::vector<AssessedAccount> v;
    v.push_back(make("A", 85, MigrationStatus::Pending));      // critical, unresolved
    v.push_back(make("B", 75, MigrationStatus::Migrated));     // critical, resolved
    v.push_back(make("C", 60, MigrationStatus::InProgress));   // high, unresolved
    v.push_back(make("D", 55, MigrationStatus::NeedsCheck));   // high, unresolved
    v.push_back(make("E", 40, MigrationStatus::Closed));       // medium, resolved
    v.push_back(make("F", 10, MigrationStatus::Unrelated));    // low, resolved
    const Summary s = ProgressAnalyzer().summarize(v);
    CHECK_EQ(s.total, 6);
    CHECK_EQ(s.byLevel.at("critical"), 2);
    CHECK_EQ(s.byLevel.at("high"), 2);
    CHECK_EQ(s.byLevel.at("medium"), 1);
    CHECK_EQ(s.byLevel.at("low"), 1);
    CHECK_EQ(s.byStatus.at("pending"), 1);
    CHECK_EQ(s.byStatus.at("in_progress"), 1);
    CHECK_EQ(s.byStatus.at("needs_check"), 1);
    CHECK_EQ(s.byStatus.at("migrated"), 1);
    CHECK_EQ(s.byStatus.at("closed"), 1);
    CHECK_EQ(s.byStatus.at("unrelated"), 1);
    CHECK_EQ(s.resolved, 3);
    CHECK_EQ(s.unresolvedCritical, 1);
    CHECK_EQ(s.unresolvedHigh, 2);
    CHECK_EQ(s.progressPct, 50);
}

TEST_CASE(progress_percentage_rounding) {
    CHECK_EQ(ProgressAnalyzer::progressPct(1, 3), 33);
    CHECK_EQ(ProgressAnalyzer::progressPct(2, 3), 67);
    CHECK_EQ(ProgressAnalyzer::progressPct(1, 2), 50);
    CHECK_EQ(ProgressAnalyzer::progressPct(1, 8), 13);  // 12.5 rounds half up
    CHECK_EQ(ProgressAnalyzer::progressPct(3, 3), 100);
    CHECK_EQ(ProgressAnalyzer::progressPct(0, 5), 0);
    CHECK_EQ(ProgressAnalyzer::progressPct(0, 0), 0);
}

TEST_CASE(progress_empty_input) {
    const Summary s = ProgressAnalyzer().summarize({});
    CHECK_EQ(s.total, 0);
    CHECK_EQ(s.progressPct, 0);
    CHECK_EQ(s.unresolvedCritical, 0);
    CHECK_EQ(s.byLevel.size(), static_cast<std::size_t>(4));
    CHECK_EQ(s.byStatus.size(), static_cast<std::size_t>(6));
    // Through the engine: empty evidence is a valid request with zero accounts.
    const th::json res = th::engine().run(th::baseRequest("email"));
    CHECK_EQ(res["summary"]["total"].get<int>(), 0);
    CHECK_EQ(res["summary"]["progress_pct"].get<int>(), 0);
    CHECK(res["accounts"].empty());
}
