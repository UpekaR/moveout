#include "moveout/risk_config.hpp"

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "moveout/errors.hpp"

namespace moveout {

namespace {
using nlohmann::json;

const std::map<std::string, std::vector<std::string>>& fixedTables() {
    static const std::map<std::string, std::vector<std::string>> tables = {
        {"recovery_dependency", {"confirmed", "code_or_reset", "newsletter_only", "user_denied", "unknown"}},
        {"breach_exposure", {"with_passwords", "without_passwords", "checked_none", "not_checked"}},
        {"recency", {"within_90_days", "within_365_days", "older", "undated"}},
        {"uncertainty", {"uncertain", "certain"}},
    };
    return tables;
}

int readInt(const json& obj, const std::string& key, const std::string& where, int lo, int hi) {
    if (!obj.contains(key)) throw ConfigError("risk_weights.json: missing '" + key + "' in " + where);
    const json& v = obj[key];
    if (!v.is_number_integer()) throw ConfigError("risk_weights.json: '" + key + "' in " + where + " must be an integer");
    const long long n = v.get<long long>();
    if (n < lo || n > hi) {
        throw ConfigError("risk_weights.json: '" + key + "' in " + where + " must be between " +
                          std::to_string(lo) + " and " + std::to_string(hi));
    }
    return static_cast<int>(n);
}

// Takes the key as const char* so no temporary std::string is bound (avoids -Wdangling-reference).
const json& requireObject(const json& root, const char* key) {
    const auto it = root.find(key);
    if (it == root.end() || !it->is_object()) {
        throw ConfigError(std::string("risk_weights.json: missing object '") + key + "'");
    }
    return *it;
}
}  // namespace

const std::vector<std::string>& RiskConfig::factorNames() {
    static const std::vector<std::string> names = {"recovery_dependency", "sensitivity", "financial_impact",
                                                   "breach_exposure",     "recency",     "uncertainty"};
    return names;
}

const std::vector<std::string>& RiskConfig::categories() {
    static const std::vector<std::string> cats = {"email_cloud", "bank",     "identity", "payments",
                                                  "messaging",   "developer", "social",  "shopping",
                                                  "travel",      "games_media", "unknown"};
    return cats;
}

RiskConfig::RiskConfig(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw ConfigError("risk_weights.json not found in the config directory");
    std::stringstream buffer;
    buffer << in.rdbuf();
    json root;
    try {
        root = json::parse(buffer.str());
    } catch (const json::exception&) {
        throw ConfigError("risk_weights.json is not valid JSON");
    }
    if (!root.is_object()) throw ConfigError("risk_weights.json must be a JSON object");

    const json& w = requireObject(root, "weights");
    int sum = 0;
    for (const auto& f : factorNames()) {
        weights_[f] = readInt(w, f, "weights", 0, 100);
        sum += weights_[f];
    }
    if (sum != 100) throw ConfigError("risk_weights.json: weights must sum to 100 (they sum to " + std::to_string(sum) + ")");

    const json& lv = requireObject(root, "levels");
    for (const char* level : {"critical", "high", "medium"}) levels_[level] = readInt(lv, level, "levels", 1, 100);
    if (!(levels_["critical"] > levels_["high"] && levels_["high"] > levels_["medium"])) {
        throw ConfigError("risk_weights.json: level thresholds must be strictly descending (critical > high > medium)");
    }

    for (const char* table : {"sensitivity", "financial_impact"}) {
        const json& t = requireObject(root, table);
        for (const auto& c : categories()) tables_[table][c] = readInt(t, c, table, 0, 100);
    }
    for (const auto& kv : fixedTables()) {
        const json& t = requireObject(root, kv.first.c_str());
        for (const auto& key : kv.second) tables_[kv.first][key] = readInt(t, key, kv.first, 0, 100);
    }
}

int RiskConfig::weight(const std::string& factor) const {
    const auto it = weights_.find(factor);
    if (it == weights_.end()) throw ConfigError("unknown risk factor");
    return it->second;
}

int RiskConfig::categoryValue(const std::string& table, const std::string& category) const {
    const auto t = tables_.find(table);
    if (t == tables_.end()) throw ConfigError("unknown category table");
    const auto it = t->second.find(category);
    if (it == t->second.end()) throw ConfigError("category '" + category + "' is missing from table '" + table + "'");
    return it->second;
}

int RiskConfig::value(const std::string& table, const std::string& key) const {
    return categoryValue(table, key);
}

int RiskConfig::threshold(const std::string& level) const {
    const auto it = levels_.find(level);
    if (it == levels_.end()) throw ConfigError("unknown risk level");
    return it->second;
}

std::string RiskConfig::levelFor(int score) const {
    if (score >= levels_.at("critical")) return "critical";
    if (score >= levels_.at("high")) return "high";
    if (score >= levels_.at("medium")) return "medium";
    return "low";
}

}  // namespace moveout
