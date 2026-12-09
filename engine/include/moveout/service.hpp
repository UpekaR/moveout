#pragma once

#include <string>
#include <vector>

namespace moveout {

// One known service from config/services.json.
struct Service {
    std::string id;
    std::string name;
    std::string category;               // key into the sensitivity / financial_impact tables
    std::vector<std::string> domains;   // lower case, e.g. "revolut.com"
    std::vector<std::string> keywords;  // lower case display-name keywords, matched as whole words
    std::string how;                    // where to change the identifier (same text as v0.1)
    std::string url;
};

}  // namespace moveout
