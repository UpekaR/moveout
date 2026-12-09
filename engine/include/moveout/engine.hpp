#pragma once

#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "moveout/analysis_result.hpp"
#include "moveout/request.hpp"
#include "moveout/risk_config.hpp"
#include "moveout/risk_engine.hpp"
#include "moveout/service_catalog.hpp"

namespace moveout {

// Facade: validate -> discover -> score -> plan -> report.
// Reads only config/risk_weights.json and config/services.json; no network, no file writes.
class Engine {
public:
    explicit Engine(const std::string& configDir);  // throws ConfigError

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    nlohmann::json run(const nlohmann::json& request) const;  // throws ValidationError
    AnalysisResult analyze(const Request& request) const;

    const ServiceCatalog& catalog() const { return catalog_; }
    const RiskConfig& riskConfig() const { return config_; }

private:
    RiskConfig config_;    // loaded first: a bad weights file is reported as such
    ServiceCatalog catalog_;
    RiskEngine riskEngine_;  // holds a reference to config_ (declared after it)
};

}  // namespace moveout
