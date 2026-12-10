#include "moveout/json_report.hpp"

#include "moveout/report_factory.hpp"

namespace moveout {

namespace {
using nlohmann::json;

json optionalInt(const std::optional<int>& v) { return v ? json(*v) : json(nullptr); }
json optionalDate(const std::optional<Date>& d) { return d ? json(d->iso()) : json(nullptr); }
}  // namespace

std::string JsonReport::format() const { return "json"; }
std::string JsonReport::fileExtension() const { return ".json"; }
std::string JsonReport::mimeType() const { return "application/json"; }

json JsonReport::build(const AnalysisResult& r) const {
    const Summary& s = r.summary;
    json summary = {
        {"total", s.total},
        {"by_level", s.byLevel},
        {"by_status", s.byStatus},
        {"resolved", s.resolved},
        {"unresolved_critical", s.unresolvedCritical},
        {"unresolved_high", s.unresolvedHigh},
        {"days_remaining", optionalInt(s.daysRemaining)},
        {"progress_pct", s.progressPct},
        {"pace_per_week", optionalInt(s.pacePerWeek)},
        {"ignored_personal", s.ignoredPersonal},
        {"ignored_unmatched", s.ignoredUnmatched},
        {"merged_duplicates", s.mergedDuplicates},
    };

    json accounts = json::array();
    for (const auto& a : r.accounts) {
        const Account& acc = *a.account;
        json evidence = json::array();
        for (const auto& src : acc.evidenceSummary()) {
            evidence.push_back({{"source", src.source},
                                {"count", src.count},
                                {"first", optionalDate(src.first)},
                                {"last", optionalDate(src.last)},
                                {"has_code", src.hasCode}});
        }
        json factors = json::array();
        for (const auto& f : a.risk.factors) {
            factors.push_back({{"name", f.name},
                               {"value", f.valueHundredths / 100.0},  // display only
                               {"value_hundredths", f.valueHundredths},
                               {"weight", f.weight},
                               {"points", f.pointsHundredths / 100.0},  // display only
                               {"points_hundredths", f.pointsHundredths},
                               {"explanation", f.explanation}});
        }
        const int strength = acc.confidenceStrengthHundredths();
        accounts.push_back({{"id", acc.id()},
                            {"name", acc.name()},
                            {"category", acc.category()},
                            {"in_catalog", acc.inCatalog()},
                            {"how", a.how},
                            {"how_is_generic", a.howIsGeneric},
                            {"url", a.url},
                            {"confidence", toString(acc.confidence())},
                            {"confidence_strength", strengthBand(strength)},
                            {"confidence_strength_hundredths", strength},
                            {"confirmed_active", acc.confirmedActive()},
                            {"confirmed_dependency", acc.confirmedDependency()},
                            {"evidence", evidence},
                            {"score", a.risk.score},
                            {"level", a.risk.level},
                            {"status", toString(acc.status())},
                            {"resolved", acc.isResolved()},
                            {"factors", factors},
                            {"recommendation", a.recommendation},
                            {"priority_rank", a.priorityRank}});
    }

    json out{{"schema_version", 1},
                {"today", r.meta.today},
                {"identifier_type", r.meta.identifierType},
                {"scenario", r.meta.scenario},
                {"deadline", r.meta.deadline ? json(*r.meta.deadline) : json(nullptr)},
                {"breach_check", r.meta.breachCheck},
                {"verification", r.meta.verification},
                {"synthetic", r.meta.synthetic},
                {"summary", summary},
                {"accounts", accounts},
                {"next_action", r.nextAction},
                {"identifier_note", r.identifierNote},
                {"source", r.meta.source},
                {"disclaimer", kDisclaimer}};
    json files = json::object();
    for (const auto& format : r.meta.reports) {  // only "markdown" / "html" pass request validation
        const std::unique_ptr<ReportGenerator> generator = ReportFactory::create(format);
        out["report_" + generator->format()] = generator->generate(r);
        files[generator->format()] = {{"mime_type", generator->mimeType()}, {"extension", generator->fileExtension()}};
    }
    out["report_files"] = files;
    return out;
}

std::string JsonReport::generate(const AnalysisResult& r) const {
    return build(r).dump(-1, ' ', true);  // ensure_ascii: safe for any console encoding
}

}  // namespace moveout
