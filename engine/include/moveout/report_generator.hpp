#pragma once

#include <string>

#include "moveout/analysis_result.hpp"

namespace moveout {

// The disclaimer used by every report (CLAUDE.md section 2 rule 7).
extern const char* const kDisclaimer;

// Abstract base of the report formats. Engine code holds reports as std::unique_ptr<ReportGenerator>
// (see ReportFactory) and calls these through the base pointer.
class ReportGenerator {
public:
    virtual ~ReportGenerator() = default;
    virtual std::string generate(const AnalysisResult& result) const = 0;
    virtual std::string format() const = 0;         // "json" | "markdown" | "html"
    virtual std::string fileExtension() const = 0;  // ".json" | ".md" | ".html"
    virtual std::string mimeType() const = 0;       // e.g. "text/html; charset=utf-8"
};

// Wording shared by the human-readable reports, so Markdown and HTML say exactly the same thing.
// Every function returns plain text; each report escapes it for its own format.
namespace report {

extern const char* const kTitle;              // "MoveOut migration report"
extern const char* const kSyntheticBanner;    // "SYNTHETIC DEMO DATA — NOT A REAL SCAN"
extern const char* const kSensitiveWarning;   // store the report securely
extern const char* const kNoIdentifier;       // the report does not include the address or number
extern const char* const kMethodNote;         // "Heuristic prototype — not a validated risk model."
extern const char* const kIncomplete;         // "Discovery may be incomplete."
extern const char* const kIndirect;           // Phase 5: service names and domains can identify a person indirectly

std::string displayDate(const std::string& iso);  // "2026-11-02" -> "2 Nov 2026"
std::string identifierTypeLabel(const std::string& type);
std::string identifierWord(const std::string& type);  // "address" | "number"
std::string scenarioLabel(const std::string& scenario);
std::string sourceLabel(const std::string& source);
std::string verificationLabel(const std::string& verification, const std::string& source);
std::string breachLabel(const std::string& state);
std::string deadlineText(const AnalysisResult& r);  // date + days remaining / passed, or "No date set"
std::string levelLabel(const std::string& level);
std::string statusLabel(MigrationStatus status);
std::string confidenceLabel(Confidence c, const std::string& identifierType);
std::string factorLabel(const std::string& name);
std::string points(int hundredths);  // 2700 -> "27.0"
const FactorResult& strongestFactor(const RiskResult& risk);  // most points; first in factor order on ties
std::string evidenceLine(const Account::SourceSummary& s);
std::string countsLine(const Summary& s);
int sharePct(int count, int total);

}  // namespace report

}  // namespace moveout
