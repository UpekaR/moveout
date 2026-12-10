# OOP concept mapping

Every entry points to real code in the C++ engine as `file:line — name — explanation`. Paths are relative to
`engine/`. The named class, member or exception appears on the cited line. `tests/test_docs.py` checks this
automatically, so the references cannot drift silently. Final line numbers: Phase 5 (v0.2).

## 1. Classes and objects

- `include/moveout/account.hpp:25 — Account` — one object per potential account; it bundles identity, status, confirmations and the evidence it owns.
- `include/moveout/engine.hpp:18 — Engine` — the facade object that `runCli` creates once per run to validate, discover, score, plan and report.
- `src/discovery.cpp:54 — Discovery::discover` — creates `Account` objects (`std::make_unique<Account>`) from sanitized evidence and deduplicates them by id.
- `include/moveout/recommendation_engine.hpp:14 — RecommendationEngine` — one advisor object per run, built with the identifier and scenario; it writes per-account advice and (Phase 5) the identifier-specific guidance.

## 2. Encapsulation

- `include/moveout/account.hpp:77 — Account::status_` — private state, changed only through `setStatus()`; confidence is derived by `confidence()`, never stored.
- `src/account.cpp:73 — Account::addEvidence` — the only way to add evidence; it rejects `nullptr` with `ValidationError`, so the invariant "no null evidence" cannot be broken from outside.
- `include/moveout/risk_config.hpp:28 — RiskConfig::weights_` — private map, reachable only through `weight()`, which throws `ConfigError` for unknown factors.
- `include/moveout/recommendation_engine.hpp:28 — RecommendationEngine::howToChange` — Phase 5: callers get the guidance text and a `generic` flag; how the identifier type selects `how_email` or `how_phone` stays inside the class.

## 3. Inheritance

- `include/moveout/email_evidence.hpp:8 — EmailEvidence : Evidence` — email, SMS (`sms_evidence.hpp`), breach (`breach_evidence.hpp:11`) and user confirmation (`user_confirmation.hpp:9`) all derive from `Evidence`.
- `include/moveout/errors.hpp:15 — ValidationError : EngineError` — the error hierarchy `std::runtime_error → EngineError → ValidationError / ConfigError` (`errors.hpp:9`).
- `include/moveout/phone_identifier.hpp:12 — PhoneIdentifier::reassignmentNote` — `EmailIdentifier` and `PhoneIdentifier` derive from `Identifier` (`identifier.hpp:9`).
- `include/moveout/html_report.hpp:9 — HtmlReport : ReportGenerator` — `JsonReport`, `MarkdownReport` and `HtmlReport` all derive from `ReportGenerator` (`report_generator.hpp:14`).

## 4. Abstraction

- `include/moveout/evidence.hpp:27 — Evidence::strengthHundredths` — pure virtual; `Evidence` (`evidence.hpp:19`) cannot be instantiated and states only what every evidence type must answer.
- `include/moveout/risk_factor.hpp:36 — RiskFactor::evaluate` — pure virtual interface for the six factors; `RiskEngine` depends only on this abstraction.
- `include/moveout/report_generator.hpp:17 — ReportGenerator::generate` — pure virtual, with `format()`, `fileExtension()` and `mimeType()`; `JsonReport`, `MarkdownReport` and `HtmlReport` provide the formats.
- `include/moveout/report_factory.hpp:14 — ReportFactory::create` — returns a `std::unique_ptr<ReportGenerator>`; callers never name a concrete report class (factory).

## 5. Polymorphism

- `src/risk_engine.cpp:26 — RiskFactor::evaluate` — inside `RiskEngine::assess` (line 22) the loop over `std::vector<std::unique_ptr<RiskFactor>>` calls `factor->evaluate(...)`; each call dispatches to a different factor.
- `src/email_evidence.cpp:12 — EmailEvidence::strengthHundredths` vs `src/breach_evidence.cpp:13 — BreachEvidence::strengthHundredths` — the same call on an `Evidence&` returns 90/70/60/40/30 or 80 depending on the dynamic type (tested in `tests/test_polymorphism.cpp`).
- `src/json_report.cpp:96 — ReportGenerator::generate` — inside `JsonReport::build`, each requested report is created by `ReportFactory::create()` (line 95) and produced through the base pointer; `src/cli.cpp:82 — ReportGenerator::generate` does the same for `--format` (tested in `tests/test_reports.cpp`, `report_generators_through_base_pointers`).
- `src/recommendation_engine.cpp:20 — Identifier::type` — Phase 5: `howToChange` asks the `Identifier` base reference for its type; `EmailIdentifier` and `PhoneIdentifier` (from `Identifier::create`, used at `src/engine.cpp:28`) answer differently, so the same code picks email or phone guidance.

## 6. Constructors and destructors

- `src/date.cpp:22 — Date::Date` — validating constructor: an invalid `Date` object can never exist.
- `src/account.cpp:66 — Account::Account` — constructor validates that id, name and category are non-empty.
- `src/engine_session.cpp:11 — EngineSession::~EngineSession` — RAII: the destructor writes exactly one timing line to stderr, even when the run fails with an exception.
- `include/moveout/evidence.hpp:22 — Evidence::~Evidence` — virtual destructor, so deleting a derived object through `std::unique_ptr<Evidence>` is safe (also `risk_factor.hpp:31`).

## 7. Overloading

- `include/moveout/service_catalog.hpp:18 — ServiceCatalog::match` — sender only (email), overloaded at `:21` with `match(sender, text)` for SMS sender plus body.
- `include/moveout/migration_planner.hpp:20 — MigrationPlanner::daysRemaining` — `(const Date&, const Date&)`, overloaded at `:22` with `(const std::string&, const std::string&)` for ISO strings.
- `include/moveout/date.hpp:23 — Date::operator<` — operator overloading, with `==, !=, <=, >, >=` on the following lines; implemented in `src/date.cpp`.

## 8. Overriding

- `include/moveout/recency_factor.hpp:12 — RecencyFactor::evaluate ... override` — each of the six factors overrides `RiskFactor::evaluate` and `name`.
- `include/moveout/markdown_report.hpp:11 — MarkdownReport::generate ... override` — overrides `ReportGenerator::generate` (also `format`, `fileExtension`, `mimeType`).
- `include/moveout/html_report.hpp:11 — HtmlReport::generate ... override` — self-contained, escaped, print-ready HTML for the same `AnalysisResult`.
- `include/moveout/phone_identifier.hpp:12 — PhoneIdentifier::reassignmentNote ... override` — carrier wording instead of the email wording.

## 9. Exception handling

- `src/date.cpp:24 — ValidationError` — thrown by `Date::Date` for a malformed date.
- `src/risk_config.cpp:79 — ConfigError` — thrown by `RiskConfig::RiskConfig` when the weights do not sum to 100.
- `src/request.cpp:126 — ValidationError` — thrown by `RequestParser::parse` if the request carries an identifier value (privacy boundary).
- `src/report_factory.cpp:14 — ValidationError` — thrown by `ReportFactory::create` for an unknown format; `src/cli.cpp:66 — ValidationError` catches it and returns exit 2 (`--format pdf`).
- `src/service_catalog.cpp:88 — ConfigError` — Phase 5: a catalog entry that still uses the old `how` key is rejected.
- `src/cli.cpp:85 — ValidationError` — `runCli` maps `ValidationError` to exit 2, `src/cli.cpp:87 — ConfigError` to exit 3 and anything else to exit 1; `src/main.cpp:9 — catch` is a final `catch (...)`, so no exception escapes `main()`.
