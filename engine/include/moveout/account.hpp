#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "moveout/date.hpp"
#include "moveout/evidence.hpp"

namespace moveout {

enum class MigrationStatus { Pending, InProgress, Migrated, Closed, Unrelated, NeedsCheck };
enum class Confidence { Potential, BreachHistory, ConfirmedActive, ConfirmedDependency };

std::string toString(MigrationStatus s);
std::string toString(Confidence c);
MigrationStatus statusFromString(const std::string& s);  // throws ValidationError
const std::vector<std::string>& allStatusNames();

// Strength band of a confidence value in hundredths: >= 80 high, >= 50 medium, else low.
std::string strengthBand(int hundredths);

// A potential account at one service. Owns its evidence (composition).
class Account {
public:
    struct SourceSummary {
        std::string source;
        int count = 0;
        std::optional<Date> first;
        std::optional<Date> last;
        bool hasCode = false;
    };

    Account(std::string id, std::string name, std::string category, bool inCatalog);  // validates non-empty

    Account(const Account&) = delete;
    Account& operator=(const Account&) = delete;

    void addEvidence(std::unique_ptr<Evidence> e);  // rejects nullptr (ValidationError)
    void setStatus(MigrationStatus s);
    void confirmActive(bool confirmed);
    void confirmDependency(bool confirmed);

    Confidence confidence() const;
    int confidenceStrengthHundredths() const;  // correlated streams + noisy-OR, cap 95
    bool allNonBreachStreamsWeak() const;      // weak = stream strength < 50; false if no such stream
    bool hasNonBreachEvidence() const;
    bool hasBreachEvidence() const;
    bool hasRecoverySignal() const;            // any observed item implies a recovery dependency
    bool onlyNewsletters() const;              // >= 1 observed non-breach item, all newsletters
    std::optional<Date> lastActivity() const;  // newest non-breach evidence date
    bool isResolved() const;                   // Migrated, Closed, Unrelated

    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    const std::string& category() const { return category_; }
    bool inCatalog() const { return inCatalog_; }
    MigrationStatus status() const { return status_; }
    bool confirmedActive() const { return confirmedActive_; }
    bool confirmedDependency() const { return confirmedDependency_; }
    const std::vector<std::unique_ptr<Evidence>>& evidence() const { return evidence_; }
    std::vector<SourceSummary> evidenceSummary() const;  // per source: email, sms, breach

    // Stream helpers (CLAUDE.md section 2a item 8), public for unit tests.
    std::vector<int> streamStrengths(bool includeBreach) const;
    static int streamStrength(const std::vector<int>& itemStrengths);  // max + 5 per extra (<= +10), cap 95
    static int noisyOr(const std::vector<int>& streamStrengths);       // integer noisy-OR, cap 95

private:
    void removeConfirmation(bool dependency);

    std::string id_;
    std::string name_;
    std::string category_;
    bool inCatalog_;
    MigrationStatus status_ = MigrationStatus::Pending;
    bool confirmedActive_ = false;
    bool confirmedDependency_ = false;
    std::vector<std::unique_ptr<Evidence>> evidence_;  // composition: Account owns its evidence
};

}  // namespace moveout
