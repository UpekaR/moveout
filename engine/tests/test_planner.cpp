#include <memory>
#include <vector>

#include "moveout/analysis_result.hpp"
#include "moveout/errors.hpp"
#include "moveout/migration_planner.hpp"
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

TEST_CASE(planner_priority_ordering_mixed_statuses) {
    std::vector<AssessedAccount> v;
    v.push_back(make("Migrated90", 90, MigrationStatus::Migrated));
    v.push_back(make("Bravo", 60, MigrationStatus::Pending));
    v.push_back(make("Alpha", 60, MigrationStatus::NeedsCheck));
    v.push_back(make("Top", 85, MigrationStatus::InProgress));
    v.push_back(make("Closed10", 10, MigrationStatus::Closed));
    v.push_back(make("Low", 20, MigrationStatus::Pending));
    v.push_back(make("Unrelated95", 95, MigrationStatus::Unrelated));
    MigrationPlanner().prioritise(v);
    const std::vector<std::string> expected = {"Top", "Alpha", "Bravo", "Low", "Unrelated95", "Migrated90", "Closed10"};
    CHECK_EQ(v.size(), expected.size());
    for (std::size_t i = 0; i < v.size() && i < expected.size(); ++i) {
        CHECK_EQ(v[i].account->name(), expected[i]);
        CHECK_EQ(v[i].priorityRank, static_cast<int>(i) + 1);
    }
}

TEST_CASE(planner_days_remaining_overloads_agree) {
    const std::pair<const char*, const char*> cases[] = {
        {"2026-12-10", "2027-01-31"}, {"2026-12-10", "2026-12-10"}, {"2026-12-10", "2026-12-05"},
        {"2027-12-31", "2028-03-01"}};
    for (const auto& c : cases) {
        CHECK_EQ(MigrationPlanner::daysRemaining(Date(c.first), Date(c.second)),
                 MigrationPlanner::daysRemaining(std::string(c.first), std::string(c.second)));
    }
    CHECK_EQ(MigrationPlanner::daysRemaining(std::string("2026-12-10"), std::string("2027-01-31")), 52);
    CHECK_EQ(MigrationPlanner::daysRemaining(std::string("2026-12-10"), std::string("2026-12-05")), -5);
    CHECK_THROWS(MigrationPlanner::daysRemaining(std::string("2026-12-10"), std::string("soon")), ValidationError);
}

TEST_CASE(planner_null_and_passed_deadline) {
    th::json req = th::goldenRevolut();  // deadline null
    th::json res = th::engine().run(req);
    CHECK(res["summary"]["days_remaining"].is_null());
    CHECK(res["summary"]["pace_per_week"].is_null());
    CHECK(res["report_markdown"].get<std::string>().find("| Retirement date | No date set |") != std::string::npos);

    req["deadline"] = th::daysBefore(5);
    res = th::engine().run(req);
    CHECK_EQ(res["summary"]["days_remaining"].get<int>(), -5);  // never clamped
    CHECK_EQ(res["summary"]["pace_per_week"].get<int>(), 1);    // everything due now
    CHECK(res["report_markdown"].get<std::string>().find("passed 5 days ago") != std::string::npos);

    req["deadline"] = "2027-01-31";
    res = th::engine().run(req);
    CHECK_EQ(res["summary"]["days_remaining"].get<int>(), 52);
}

TEST_CASE(planner_pace_calculation) {
    CHECK_EQ(*MigrationPlanner::pacePerWeek(5, 14), 3);  // 2 weeks -> ceil(5/2)
    CHECK_EQ(*MigrationPlanner::pacePerWeek(5, 15), 2);  // 3 weeks -> ceil(5/3)
    CHECK_EQ(*MigrationPlanner::pacePerWeek(0, 10), 0);
    CHECK_EQ(*MigrationPlanner::pacePerWeek(3, 0), 3);   // minimum one week
    CHECK_EQ(*MigrationPlanner::pacePerWeek(1, 1), 1);
    CHECK_EQ(*MigrationPlanner::pacePerWeek(4, -1), 4);  // passed: all of them
    CHECK_EQ(*MigrationPlanner::pacePerWeek(10, 70), 1);
    CHECK(!MigrationPlanner::pacePerWeek(4, std::nullopt).has_value());
}
