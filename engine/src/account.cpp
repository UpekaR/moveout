#include "moveout/account.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "moveout/errors.hpp"
#include "moveout/user_confirmation.hpp"

namespace moveout {

namespace {
constexpr int kStrengthCap = 95;
constexpr int kExtraItemBonus = 5;
constexpr int kMaxExtraBonus = 10;
constexpr int kWeakBelow = 50;

bool isObserved(const Evidence& e) { return e.source() != "user"; }
bool isActivity(const Evidence& e) { return isObserved(e) && e.source() != "breach"; }
}  // namespace

std::string toString(MigrationStatus s) {
    switch (s) {
        case MigrationStatus::Pending: return "pending";
        case MigrationStatus::InProgress: return "in_progress";
        case MigrationStatus::Migrated: return "migrated";
        case MigrationStatus::Closed: return "closed";
        case MigrationStatus::Unrelated: return "unrelated";
        case MigrationStatus::NeedsCheck: return "needs_check";
    }
    return "pending";
}

std::string toString(Confidence c) {
    switch (c) {
        case Confidence::Potential: return "potential";
        case Confidence::BreachHistory: return "breach_history";
        case Confidence::ConfirmedActive: return "confirmed_active";
        case Confidence::ConfirmedDependency: return "confirmed_dependency";
    }
    return "potential";
}

const std::vector<std::string>& allStatusNames() {
    static const std::vector<std::string> names = {"pending",   "in_progress", "migrated",
                                                   "closed",    "unrelated",   "needs_check"};
    return names;
}

MigrationStatus statusFromString(const std::string& s) {
    if (s == "pending") return MigrationStatus::Pending;
    if (s == "in_progress") return MigrationStatus::InProgress;
    if (s == "migrated") return MigrationStatus::Migrated;
    if (s == "closed") return MigrationStatus::Closed;
    if (s == "unrelated") return MigrationStatus::Unrelated;
    if (s == "needs_check") return MigrationStatus::NeedsCheck;
    throw ValidationError("unknown migration status");
}

std::string strengthBand(int hundredths) {
    if (hundredths >= 80) return "high";
    if (hundredths >= 50) return "medium";
    return "low";
}

Account::Account(std::string id, std::string name, std::string category, bool inCatalog)
    : id_(std::move(id)), name_(std::move(name)), category_(std::move(category)), inCatalog_(inCatalog) {
    if (id_.empty() || name_.empty() || category_.empty()) {
        throw ValidationError("account id, name and category must not be empty");
    }
}

void Account::addEvidence(std::unique_ptr<Evidence> e) {
    if (!e) throw ValidationError("evidence must not be null");
    evidence_.push_back(std::move(e));
}

void Account::setStatus(MigrationStatus s) { status_ = s; }

void Account::removeConfirmation(bool dependency) {
    const auto kind = dependency ? UserConfirmation::Kind::Dependency : UserConfirmation::Kind::Active;
    evidence_.erase(std::remove_if(evidence_.begin(), evidence_.end(),
                                   [kind](const std::unique_ptr<Evidence>& e) {
                                       const auto* uc = dynamic_cast<const UserConfirmation*>(e.get());
                                       return uc != nullptr && uc->kind() == kind;
                                   }),
                    evidence_.end());
}

void Account::confirmActive(bool confirmed) {
    removeConfirmation(false);
    confirmedActive_ = confirmed;
    if (confirmed) addEvidence(std::make_unique<UserConfirmation>(UserConfirmation::Kind::Active));
}

void Account::confirmDependency(bool confirmed) {
    removeConfirmation(true);
    confirmedDependency_ = confirmed;
    if (confirmed) addEvidence(std::make_unique<UserConfirmation>(UserConfirmation::Kind::Dependency));
}

Confidence Account::confidence() const {
    if (confirmedDependency_) return Confidence::ConfirmedDependency;
    if (confirmedActive_) return Confidence::ConfirmedActive;
    if (hasBreachEvidence() && !hasNonBreachEvidence()) return Confidence::BreachHistory;
    return Confidence::Potential;
}

int Account::streamStrength(const std::vector<int>& itemStrengths) {
    if (itemStrengths.empty()) return 0;
    const int strongest = *std::max_element(itemStrengths.begin(), itemStrengths.end());
    const int extra = static_cast<int>(itemStrengths.size()) - 1;
    const int bonus = std::min(extra * kExtraItemBonus, kMaxExtraBonus);
    return std::min(strongest + bonus, kStrengthCap);
}

int Account::noisyOr(const std::vector<int>& streamStrengths) {
    if (streamStrengths.empty()) return 0;
    int q = 100;  // probability (in hundredths) that every stream is wrong
    for (int s : streamStrengths) q = (q * (100 - s) + 50) / 100;
    return std::min(100 - q, kStrengthCap);
}

std::vector<int> Account::streamStrengths(bool includeBreach) const {
    std::map<std::pair<std::string, std::string>, std::vector<int>> streams;
    for (const auto& e : evidence_) {
        if (!isObserved(*e)) continue;
        if (!includeBreach && e->source() == "breach") continue;
        streams[{e->source(), e->senderKey()}].push_back(e->strengthHundredths());
    }
    std::vector<int> out;
    for (const auto& kv : streams) out.push_back(streamStrength(kv.second));
    return out;
}

int Account::confidenceStrengthHundredths() const { return noisyOr(streamStrengths(true)); }

bool Account::allNonBreachStreamsWeak() const {
    const std::vector<int> streams = streamStrengths(false);
    if (streams.empty()) return false;
    return std::all_of(streams.begin(), streams.end(), [](int s) { return s < kWeakBelow; });
}

bool Account::hasNonBreachEvidence() const {
    return std::any_of(evidence_.begin(), evidence_.end(), [](const auto& e) { return isActivity(*e); });
}

bool Account::hasBreachEvidence() const {
    return std::any_of(evidence_.begin(), evidence_.end(), [](const auto& e) { return e->source() == "breach"; });
}

bool Account::hasRecoverySignal() const {
    return std::any_of(evidence_.begin(), evidence_.end(),
                       [](const auto& e) { return isObserved(*e) && e->impliesRecoveryDependency(); });
}

bool Account::onlyNewsletters() const {
    bool any = false;
    for (const auto& e : evidence_) {
        if (!isActivity(*e)) continue;
        if (!e->isNewsletter()) return false;
        any = true;
    }
    return any;
}

std::optional<Date> Account::lastActivity() const {
    std::optional<Date> last;
    for (const auto& e : evidence_) {
        if (!isActivity(*e) || !e->date()) continue;
        if (!last || *last < *e->date()) last = e->date();
    }
    return last;
}

bool Account::isResolved() const {
    return status_ == MigrationStatus::Migrated || status_ == MigrationStatus::Closed ||
           status_ == MigrationStatus::Unrelated;
}

std::vector<Account::SourceSummary> Account::evidenceSummary() const {
    std::vector<SourceSummary> out;
    for (const char* src : {"email", "sms", "breach"}) {
        SourceSummary s;
        s.source = src;
        for (const auto& e : evidence_) {
            if (e->source() != src) continue;
            ++s.count;
            if (e->hasCode()) s.hasCode = true;
            if (e->date()) {
                if (!s.first || *e->date() < *s.first) s.first = e->date();
                if (!s.last || *s.last < *e->date()) s.last = e->date();
            }
        }
        if (s.count > 0) out.push_back(s);
    }
    return out;
}

}  // namespace moveout
