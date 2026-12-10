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
    std::vector<std::string> keywords;  // distinctive words, matched as whole words in display name / SMS body
    // Ambiguous names ("signal", "wise", "bolt", "seb"): they match only when the whole display name
    // or SMS sender ID equals one of them, never inside longer names or message text.
    std::vector<std::string> exactNames;
    // Where to change the identifier, per identifier type (Phase 5). Empty = no reliably known path: the engine
    // then uses generic guidance (RecommendationEngine::howToChange).
    std::string howEmail;
    std::string howPhone;
    std::string url;
};

}  // namespace moveout
