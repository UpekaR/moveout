#include <cstdlib>
#include <iostream>
#include <vector>

#include "test_helpers.hpp"
#include "test_runner.hpp"

namespace {
const std::vector<std::string> kFactors = {"recovery_dependency", "sensitivity", "financial_impact",
                                           "breach_exposure",     "recency",     "uncertainty"};

void checkGolden(const th::json& request, const std::string& id, const std::vector<int>& values, int score,
                 const std::string& level) {
    const th::json res = th::engine().run(request);
    const th::json* acc = th::findAccount(res, id);
    CHECK(acc != nullptr);
    if (!acc) return;
    CHECK_EQ((*acc)["score"].get<int>(), score);
    CHECK_EQ((*acc)["level"].get<std::string>(), level);
    for (std::size_t i = 0; i < kFactors.size(); ++i) CHECK_EQ(th::factorValue(*acc, kFactors[i]), values[i]);
    std::cout << "    golden " << id << ": score " << (*acc)["score"] << " " << (*acc)["level"].get<std::string>()
              << " values";
    for (const auto& f : kFactors) std::cout << " " << th::factorValue(*acc, f);
    std::cout << "\n";
}

int pointsSumHundredths(const th::json& account) {
    int sum = 0;
    for (const auto& f : account["factors"]) sum += f["points_hundredths"].get<int>();
    return sum;
}
}  // namespace

TEST_CASE(golden_revolut_85_critical) {
    checkGolden(th::goldenRevolut(), "revolut", {90, 100, 100, 30, 100, 0}, 85, "critical");
}

TEST_CASE(golden_novapay_68_high) {
    checkGolden(th::goldenNovaPay(), "u:sms:novapay", {90, 50, 50, 30, 100, 100}, 68, "high");
}

TEST_CASE(golden_spotify_35_medium) {
    checkGolden(th::goldenSpotify(), "spotify", {50, 40, 20, 30, 30, 0}, 35, "medium");
}

TEST_CASE(risk_points_sum_to_score) {
    for (const th::json& req : {th::goldenRevolut(), th::goldenNovaPay(), th::goldenSpotify()}) {
        const th::json res = th::engine().run(req);
        for (const auto& acc : res["accounts"]) {
            const int sum = pointsSumHundredths(acc);
            const int score = acc["score"].get<int>();
            CHECK(std::abs(sum - score * 100) <= 100);  // within +-1 point
            CHECK_EQ((sum + 50) / 100, score);           // exact rule
            double display = 0;
            for (const auto& f : acc["factors"]) display += f["points"].get<double>();
            CHECK(std::abs(display - score) <= 1.0);
        }
    }
}

TEST_CASE(risk_level_boundaries) {
    const auto& c = th::riskConfig();
    CHECK_EQ(c.levelFor(29), std::string("low"));
    CHECK_EQ(c.levelFor(30), std::string("medium"));
    CHECK_EQ(c.levelFor(49), std::string("medium"));
    CHECK_EQ(c.levelFor(50), std::string("high"));
    CHECK_EQ(c.levelFor(69), std::string("high"));
    CHECK_EQ(c.levelFor(70), std::string("critical"));
    CHECK_EQ(c.levelFor(0), std::string("low"));
    CHECK_EQ(c.levelFor(100), std::string("critical"));
}

TEST_CASE(risk_status_change_does_not_change_score) {
    for (const char* status : {"pending", "in_progress", "migrated", "closed", "unrelated", "needs_check"}) {
        th::json req = th::goldenRevolut();
        req["user_states"]["revolut"] = {{"status", status}};
        const th::json res = th::engine().run(req);
        const th::json* acc = th::findAccount(res, "revolut");
        CHECK(acc != nullptr);
        if (!acc) continue;
        CHECK_EQ((*acc)["status"].get<std::string>(), std::string(status));
        CHECK_EQ((*acc)["score"].get<int>(), 85);
        CHECK_EQ((*acc)["level"].get<std::string>(), std::string("critical"));
    }
}
