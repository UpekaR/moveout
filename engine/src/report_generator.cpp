#include "moveout/report_generator.hpp"

#include <sstream>

#include "moveout/date.hpp"
#include "moveout/errors.hpp"

namespace moveout {

const char* const kDisclaimer =
    "Heuristic prototype. Discovery may be incomplete. This report does not guarantee that the identifier is "
    "safe to abandon.";

namespace report {

const char* const kTitle = "MoveOut migration report";
const char* const kSyntheticBanner = "SYNTHETIC DEMO DATA \xE2\x80\x94 NOT A REAL SCAN";
const char* const kSensitiveWarning =
    "This report contains potentially sensitive account information. Store it securely and delete it when you no "
    "longer need it.";
const char* const kNoIdentifier = "This report does not include the address or number being retired.";
const char* const kMethodNote = "Heuristic prototype \xE2\x80\x94 not a validated risk model.";
const char* const kIncomplete = "Discovery may be incomplete.";
const char* const kIndirect =
    "Even without the address, the list of services and domains can reveal an institution (for example a school or an employer) or personal circumstances (banking, health, travel, dating). Do not commit or share this file casually.";

std::string displayDate(const std::string& iso) {
    try {
        return Date(iso).display();
    } catch (const ValidationError&) {
        return iso;  // dates come from the validated request, so this is not reached in practice
    }
}

std::string identifierTypeLabel(const std::string& type) {
    return type == "phone" ? "Phone number" : "Email address";
}

std::string identifierWord(const std::string& type) { return type == "phone" ? "number" : "address"; }

std::string scenarioLabel(const std::string& s) {
    if (s == "closing_email") return "Closing this email address";
    if (s == "graduation") return "Graduating (university address)";
    if (s == "leaving_job") return "Leaving a job (work address)";
    if (s == "moving_country") return "Moving country";
    if (s == "phone_change") return "Changing my number";
    return s;
}

std::string sourceLabel(const std::string& source) {
    if (source == "live") return "Live mailbox scan";
    if (source == "demo") return "Synthetic demo";
    return "Imported file";
}

// Phase 4 wording: an emailed code shows that someone can read the inbox, not who legally owns the address.
std::string verificationLabel(const std::string& verification, const std::string& source) {
    if (verification == "email_otp") return "Inbox access verified by email code";
    if (verification == "simulated") return "Simulated verification \xE2\x80\x94 ownership not proven";
    if (source == "demo") return "Demo \xE2\x80\x94 no verification (synthetic data)";
    if (source == "import") return "Imported file \xE2\x80\x94 ownership not verified";
    return "Not verified";
}

std::string breachLabel(const std::string& state) {
    if (state == "checked") return "Checked";
    if (state == "unavailable") return "Unavailable (breach history unknown)";
    return "Not run (breach history unknown)";
}

namespace {
std::string days(int n) { return std::to_string(n) + (n == 1 ? " day" : " days"); }
}  // namespace

std::string deadlineText(const AnalysisResult& r) {
    if (!r.meta.deadline || !r.summary.daysRemaining) return "No date set";
    const int d = *r.summary.daysRemaining;
    const std::string date = displayDate(*r.meta.deadline);
    if (d < 0) return date + " (deadline passed " + days(-d) + " ago)";
    if (d == 0) return date + " (today)";
    return date + " (" + days(d) + " remaining)";
}

std::string levelLabel(const std::string& level) {
    if (level == "critical") return "Critical";
    if (level == "high") return "High";
    if (level == "medium") return "Medium";
    return "Low";
}

std::string statusLabel(MigrationStatus s) {
    switch (s) {
        case MigrationStatus::Pending: return "Pending";
        case MigrationStatus::InProgress: return "In progress";
        case MigrationStatus::Migrated: return "Migrated";
        case MigrationStatus::Closed: return "Account closed";
        case MigrationStatus::Unrelated: return "Unrelated";
        case MigrationStatus::NeedsCheck: return "Needs manual check";
    }
    return "Pending";
}

std::string confidenceLabel(Confidence c, const std::string& identifierType) {
    switch (c) {
        case Confidence::Potential: return "Possible account";
        case Confidence::BreachHistory: return "Seen in a data breach";
        case Confidence::ConfirmedActive: return "You confirmed you use it";
        case Confidence::ConfirmedDependency: return "You confirmed it relies on this " + identifierWord(identifierType);
    }
    return "Possible account";
}

std::string factorLabel(const std::string& name) {
    if (name == "recovery_dependency") return "Recovery dependency";
    if (name == "sensitivity") return "Sensitivity";
    if (name == "financial_impact") return "Financial impact";
    if (name == "breach_exposure") return "Breach exposure";
    if (name == "recency") return "Recency";
    if (name == "uncertainty") return "Uncertainty";
    return name;
}

std::string points(int hundredths) {
    std::ostringstream o;
    o << hundredths / 100 << '.' << (hundredths % 100) / 10;
    return o.str();
}

const FactorResult& strongestFactor(const RiskResult& risk) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < risk.factors.size(); ++i) {
        if (risk.factors[i].pointsHundredths > risk.factors[best].pointsHundredths) best = i;
    }
    return risk.factors.at(best);  // RiskEngine always returns six factors
}

std::string evidenceLine(const Account::SourceSummary& s) {
    std::string src = s.source == "sms" ? "SMS" : s.source == "breach" ? "Breach record" : "Email";
    std::string line = src + ": " + std::to_string(s.count) + (s.count == 1 ? " item" : " items");
    if (s.first && s.last && *s.first != *s.last) {
        line += ", " + s.first->display() + " to " + s.last->display();
    } else if (s.last) {
        line += ", " + s.last->display();
    } else {
        line += ", undated";
    }
    if (s.hasCode) line += ", with login or reset codes";
    return line;
}

std::string countsLine(const Summary& s) {
    return "ignored_personal " + std::to_string(s.ignoredPersonal) + " (people on free-mail addresses), " +
           "ignored_unmatched " + std::to_string(s.ignoredUnmatched) + " (unknown senders without account signals), " +
           "merged_duplicates " + std::to_string(s.mergedDuplicates) + " (senders folded into an existing account)";
}

int sharePct(int count, int total) { return total > 0 ? (count * 100 + total / 2) / total : 0; }

}  // namespace report
}  // namespace moveout
