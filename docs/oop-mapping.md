# OOP concept mapping (draft, Phase 1)

Every entry points to real code in the C++ engine as `file:line — class::member — explanation`.
Paths are relative to `engine/`. **Draft:** line numbers are correct for the Phase 1 commit and will be
re-checked at the end of Phase 5. Phase 4 entries were added with their current line numbers.

## 1. Classes and objects

- `include/moveout/account.hpp:25 — Account` — one object per potential account; it bundles identity, status, confirmations and the evidence it owns.
- `include/moveout/engine.hpp:18 — Engine` — the facade object that `runCli` creates once per run to validate, discover, score, plan and report.
- `src/discovery.cpp:53 — Discovery::discover` — creates `Account` objects (`std::make_unique<Account>`) from sanitized evidence and deduplicates them by id.

## 2. Encapsulation

- `include/moveout/account.hpp:77 — Account::status_` — private state, changed only through `setStatus()`; confidence is derived by `confidence()`, never stored.
- `src/account.cpp:73 — Account::addEvidence` — the only way to add evidence; it rejects `nullptr` with `ValidationError`, so the invariant "no null evidence" cannot be broken from outside.
- `include/moveout/risk_config.hpp:28 — RiskConfig::weights_` — private map, reachable only through `weight()`, which throws `ConfigError` for unknown factors.

## 3. Inheritance

- `include/moveout/email_evidence.hpp:8 — EmailEvidence : Evidence` — email, SMS (`sms_evidence.hpp`), breach (`breach_evidence.hpp:11`) and user confirmation (`user_confirmation.hpp:9`) all derive from `Evidence`.
- `include/moveout/errors.hpp:15 — ValidationError : EngineError` — the error hierarchy `std::runtime_error → EngineError → ValidationError / ConfigError` (`errors.hpp:9`).
- `include/moveout/phone_identifier.hpp:12 — PhoneIdentifier::reassignmentNote` — `EmailIdentifier` and `PhoneIdentifier` derive from `Identifier` (`identifier.hpp:9`).
- `include/moveout/html_report.hpp:9 — HtmlReport : ReportGenerator` — Phase 4: `JsonReport`, `MarkdownReport` and `HtmlReport` all derive from `ReportGenerator` (`report_generator.hpp:14`).

## 4. Abstraction

- `include/moveout/evidence.hpp:27 — Evidence::strengthHundredths` — pure virtual; `Evidence` (`evidence.hpp:19`) cannot be instantiated and states only what every evidence type must answer.
- `include/moveout/risk_factor.hpp:35 — RiskFactor::evaluate` — pure virtual interface for the six factors; `RiskEngine` depends only on this abstraction.
- `include/moveout/report_generator.hpp:17 — ReportGenerator::generate` — pure virtual, with `format()`, `fileExtension()` and `mimeType()` (Phase 4); `JsonReport`, `MarkdownReport` and `HtmlReport` provide the formats.
- `include/moveout/report_factory.hpp:14 — ReportFactory::create` — returns a `std::unique_ptr<ReportGenerator>`; callers never name a concrete report class (factory).

## 5. Polymorphism

- `src/risk_engine.cpp:25 — RiskEngine::assess` — loops over `std::vector<std::unique_ptr<RiskFactor>>` and calls `evaluate()` through base pointers; each call dispatches to a different factor.
- `src/email_evidence.cpp:12 — EmailEvidence::strengthHundredths` vs `src/breach_evidence.cpp:13 — BreachEvidence::strengthHundredths` — the same call on an `Evidence&` returns 90/70/60/40/30 or 80 depending on the dynamic type (tested in `tests/test_polymorphism.cpp`).
- `src/json_report.cpp:94 — JsonReport::build` and `src/cli.cpp:82 — runCli` — Phase 4: reports are produced through `ReportFactory::create()` and called through the `ReportGenerator` base pointer (`generator->generate(result)`); the same call yields JSON, Markdown or HTML (tested in `tests/test_reports.cpp`, `report_generators_through_base_pointers`).
- `src/engine.cpp:28 — Engine::Engine` together with `src/identifier.cpp` — `Identifier::create()` returns a `std::unique_ptr<Identifier>` whose wording (`noun()`, `reassignmentNote()`) differs by type.

## 6. Constructors and destructors

- `src/date.cpp:22 — Date::Date(const std::string&)` — validating constructor: an invalid `Date` object can never exist.
- `src/account.cpp:66 — Account::Account` — constructor validates that id, name and category are non-empty.
- `src/engine_session.cpp:11 — EngineSession::~EngineSession` — RAII: the destructor writes exactly one timing line to stderr, even when the run fails with an exception.
- `include/moveout/evidence.hpp:22 — Evidence::~Evidence` — virtual destructor, so deleting a derived object through `std::unique_ptr<Evidence>` is safe (also `risk_factor.hpp:30`).

## 7. Overloading

- `include/moveout/service_catalog.hpp:18 — ServiceCatalog::match(const std::string&)` and `:21 — match(const std::string&, const std::string&)` — sender only (email) vs sender plus SMS body.
- `include/moveout/migration_planner.hpp:20 — MigrationPlanner::daysRemaining(const Date&, const Date&)` and `:22 — daysRemaining(const std::string&, const std::string&)` — same operation for objects and ISO strings.
- `include/moveout/date.hpp:22 — Date::operator<` (with `==, !=, <=, >, >=`) — operator overloading; implemented at `src/date.cpp:87`.

## 8. Overriding

- `include/moveout/recency_factor.hpp:12 — RecencyFactor::evaluate ... override` — each of the six factors overrides `RiskFactor::evaluate` and `name`.
- `include/moveout/markdown_report.hpp:11 — MarkdownReport::generate ... override` — overrides `ReportGenerator::generate` (also `format`, `fileExtension`, `mimeType`).
- `include/moveout/html_report.hpp:11 — HtmlReport::generate ... override` — Phase 4: self-contained, escaped, print-ready HTML for the same `AnalysisResult`.
- `include/moveout/phone_identifier.hpp:12 — PhoneIdentifier::reassignmentNote ... override` — carrier wording instead of the email wording.

## 9. Exception handling

- `src/date.cpp:24 — Date::Date` — throws `ValidationError` for a malformed date.
- `src/risk_config.cpp:79 — RiskConfig::RiskConfig` — throws `ConfigError` when weights do not sum to 100.
- `src/request.cpp:126 — RequestParser::parse` — throws `ValidationError` if the request carries an identifier value (privacy boundary).
- `src/report_factory.cpp:14 — ReportFactory::create` — Phase 4: throws `ValidationError` for an unknown format; `src/cli.cpp:65` turns it into exit 2 (`--format pdf`).
- `src/cli.cpp:70 — runCli` — catches `ValidationError` → exit 2 (`:72` `ConfigError` → exit 3, `:77` anything else → exit 1); `src/main.cpp:9` is a final `catch (...)` so no exception escapes `main()`.
