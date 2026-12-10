#include "moveout/engine.hpp"
#include "moveout/errors.hpp"
#include "moveout/risk_config.hpp"
#include "test_helpers.hpp"
#include "test_runner.hpp"

using moveout::ConfigError;
using moveout::RiskConfig;

namespace {
// Writes a modified copy of config/risk_weights.json into `dir` and returns its path.
std::string writeWeights(const th::TempDir& dir, const th::json& weights) {
    th::writeFile(dir.file("risk_weights.json"), weights.dump(2));
    return dir.file("risk_weights.json");
}
th::json baseWeights() { return th::loadJson(th::configFile("risk_weights.json")); }
}  // namespace

TEST_CASE(config_loads_default_weights) {
    const RiskConfig c(th::configFile("risk_weights.json"));
    int sum = 0;
    for (const auto& f : RiskConfig::factorNames()) sum += c.weight(f);
    CHECK_EQ(sum, 100);
    CHECK_EQ(c.weight("recovery_dependency"), 30);
    CHECK_EQ(c.categoryValue("sensitivity", "payments"), 90);
    CHECK_THROWS(c.categoryValue("sensitivity", "pets"), ConfigError);
}

TEST_CASE(config_weights_summing_to_99_throw) {
    th::TempDir dir("weights99");
    th::json w = baseWeights();
    w["weights"]["uncertainty"] = 4;
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
}

TEST_CASE(config_value_101_throws) {
    th::TempDir dir("value101");
    th::json w = baseWeights();
    w["sensitivity"]["bank"] = 101;
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    w = baseWeights();
    w["recency"]["older"] = -1;
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    w = baseWeights();
    w["weights"]["recency"] = 9.5;  // integers only
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
}

TEST_CASE(config_missing_category_or_factor_throws) {
    th::TempDir dir("missing");
    th::json w = baseWeights();
    w["financial_impact"].erase("travel");
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    w = baseWeights();
    w["weights"].erase("recency");
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    w = baseWeights();
    w.erase("breach_exposure");
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    CHECK_THROWS(RiskConfig(dir.file("nothing_here.json")), ConfigError);
    th::writeFile(dir.file("broken.json"), "{ not json");
    CHECK_THROWS(RiskConfig(dir.file("broken.json")), ConfigError);
}

TEST_CASE(config_non_descending_thresholds_throw) {
    th::TempDir dir("levels");
    th::json w = baseWeights();
    w["levels"]["high"] = 70;  // equal to critical
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
    w = baseWeights();
    w["levels"]["medium"] = 60;  // above high
    CHECK_THROWS(RiskConfig(writeWeights(dir, w)), ConfigError);
}

TEST_CASE(config_weight_change_changes_score_without_recompiling) {
    th::TempDir dir("reweight");
    dir.copyConfig();
    th::json w = baseWeights();
    w["weights"]["recovery_dependency"] = 20;
    w["weights"]["uncertainty"] = 15;  // still sums to 100
    writeWeights(dir, w);
    const moveout::Engine changed(dir.path());
    const th::json res = changed.run(th::goldenRevolut());
    const th::json* acc = th::findAccount(res, "revolut");
    CHECK(acc != nullptr);
    if (acc) {
        // 20x90 + 25x100 + 20x100 + 10x30 + 10x100 + 15x0 = 7600 -> 76 (default weights give 85)
        CHECK_EQ((*acc)["score"].get<int>(), 76);
        CHECK((*acc)["score"].get<int>() != 85);
    }
}

TEST_CASE(config_catalog_category_must_exist_in_tables) {
    th::TempDir dir("category");
    dir.copyConfig();
    th::writeFile(dir.file("services.json"),
                  R"({"services": [{"id":"pet","name":"PetShop","category":"pets","how_email":"x","domains":["pet.example"]}]})");
    CHECK_THROWS(moveout::Engine(dir.path()), ConfigError);
}
