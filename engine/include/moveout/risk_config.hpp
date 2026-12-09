#pragma once

#include <map>
#include <string>
#include <vector>

namespace moveout {

// Weights, level thresholds and factor values from config/risk_weights.json.
// Every number is an integer: weights sum to 100, values are hundredths in 0..100.
class RiskConfig {
public:
    explicit RiskConfig(const std::string& path);  // throws ConfigError

    int weight(const std::string& factor) const;
    // Category tables "sensitivity" and "financial_impact". Throws ConfigError if missing.
    int categoryValue(const std::string& table, const std::string& category) const;
    // Fixed values, e.g. value("recency", "within_90_days").
    int value(const std::string& table, const std::string& key) const;
    // critical >= levels.critical, high >= levels.high, medium >= levels.medium, else low.
    std::string levelFor(int score) const;

    int threshold(const std::string& level) const;
    static const std::vector<std::string>& factorNames();  // fixed order used in every response
    static const std::vector<std::string>& categories();

private:
    std::map<std::string, int> weights_;
    std::map<std::string, int> levels_;
    std::map<std::string, std::map<std::string, int>> tables_;
};

}  // namespace moveout
