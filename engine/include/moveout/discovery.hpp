#pragma once

#include <memory>
#include <string>
#include <vector>

#include "moveout/account.hpp"
#include "moveout/evidence.hpp"
#include "moveout/request.hpp"
#include "moveout/service_catalog.hpp"

namespace moveout {

struct DiscoveryResult {
    std::vector<std::unique_ptr<Account>> accounts;  // in order of first appearance
    int ignoredPersonal = 0;                         // free-mail senders that match no service
    int ignoredUnmatched = 0;                        // unknown senders without an account signal
    // Extra distinct senders that joined an existing account (catalog alias domains, subdomains of one
    // registrable domain, several display names on one domain): sum over accounts of (distinct senders - 1).
    int mergedDuplicates = 0;
};

// Turns sanitized evidence into deduplicated potential accounts (CLAUDE.md section 10).
class Discovery {
public:
    explicit Discovery(const ServiceCatalog& catalog);

    DiscoveryResult discover(const std::vector<RawEvidence>& evidence) const;

    // Signal of one message: has_code or code/reset/password -> CodeOrReset, and so on.
    static Signal classify(const std::string& text, bool hasCode);
    // Unknown email senders count only with one of these words in the subject.
    static bool hasAccountSignal(const std::string& text);

private:
    const ServiceCatalog& catalog_;
};

}  // namespace moveout
