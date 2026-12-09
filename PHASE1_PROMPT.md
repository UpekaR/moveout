# MoveOut v0.2 — Phase 1 implementation prompt for Claude Code

Paste everything below the line into Claude Code, started in the project root (the folder that contains `CLAUDE.md`).

---

You are implementing **Phase 1 only** of MoveOut v0.2: the C++ OOP decision engine and its unit tests.
Read `CLAUDE.md` completely before writing any code. Sections **2a, 7, 8, 9, 10 and 15** are the specification
for this phase; section 2a overrides everything else. If anything in this prompt conflicts with `CLAUDE.md`,
stop and ask me.

## Context

- Phase 0 is done and verified on this Windows laptop: Python 3.11.9, g++ 14.2.0 (C++17 works), CMake 3.30.4,
  Git 2.54.0, 15 pytest tests passing, live iCloud scan working (988 emails, 53 potential accounts).
- Git history: tag `v0.1` (baseline) and a `phase 0` commit. The working tree should be clean when you start.
- Phase 1 builds the engine as a **standalone command-line program**. Python integration is Phase 2. Do **not**
  modify `backend/`, `static/`, `tests/` (Python) or `.env*` in this phase.

## Step 0 — Before writing code

1. Run `git status` and confirm the tree is clean. If it is not, stop and show me.
2. Run `g++ --version` and `cmake --version` and show the output.
3. Download nlohmann/json **v3.11.3** single header from
   `https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp` into `engine/third_party/nlohmann/json.hpp`.
   Create `engine/third_party/README.md` stating the library, version, source URL and MIT licence.
   If the download fails, stop and tell me; do not write a JSON parser yourself.
4. Write a short plan (files you will create, in order) and then start. Do not wait for approval of the plan.

## Scope of Phase 1

Create, under `engine/`:

```
engine/
├─ CMakeLists.txt
├─ build.bat            Windows, g++ (MinGW/MSYS2), no CMake required
├─ build.sh             Linux/macOS
├─ include/moveout/     one header per class (#pragma once)
├─ src/                 matching .cpp files + main.cpp
├─ tests/
│  ├─ test_runner.hpp   tiny self-written test framework (no downloads)
│  ├─ test_*.cpp        test files, see "Tests" below
│  └─ fixtures/         sample_request.json, invalid_json.txt, bad_schema.json, bad_weights/risk_weights.json
└─ third_party/nlohmann/json.hpp
config/
├─ services.json
└─ risk_weights.json
docs/
└─ oop-mapping.md       first draft (file:line references), finalised in Phase 5
```

Build outputs go to `build/` at the project root (already git-ignored):
`build/moveout_engine.exe` and `build/moveout_tests.exe` on Windows.

### Build requirements

- C++17, flags `-std=c++17 -O2 -Wall -Wextra -Wpedantic`. Include `third_party` with `-isystem` so library
  warnings do not count. **Our own code must compile with zero warnings.**
- On Windows link statically (`-static`) so the .exe runs from Python's subprocess without MSYS2 DLLs on PATH.
  Verify by running `build\moveout_engine.exe --version` from a plain PowerShell window, not the MSYS2 shell.
- `build.bat` compiles all `src/*.cpp` except `main.cpp` into the core, then links `moveout_engine.exe`
  (core + `main.cpp`) and `moveout_tests.exe` (core + `tests/*.cpp`). It must print a clear error and exit
  non-zero if g++ is missing or compilation fails.
- `CMakeLists.txt`: static library `moveout_core`, executables `moveout_engine` and `moveout_tests`,
  `enable_testing()` + `add_test(NAME unit COMMAND moveout_tests)`.

## The classes (namespace `moveout`)

Implement every class in `CLAUDE.md` section 8. Required interfaces (you may add private helpers and extra
public methods, but keep these names and signatures so the UML and OOP mapping stay true):

```cpp
// errors.hpp
class EngineError : public std::runtime_error { using runtime_error::runtime_error; };
class ValidationError : public EngineError { using EngineError::EngineError; };   // exit code 2
class ConfigError     : public EngineError { using EngineError::EngineError; };   // exit code 3

// date.hpp
class Date {
public:
    explicit Date(const std::string& iso);            // throws ValidationError on bad format/value
    Date(int year, int month, int day);               // throws ValidationError
    int daysUntil(const Date& other) const;           // other - this, in days
    std::string iso() const;
    bool operator<(const Date&) const; bool operator==(const Date&) const;  // + <=, >, >=, !=
};

// evidence.hpp  (abstract base + 4 subclasses in their own headers)
enum class Signal { CodeOrReset, VerifyOrWelcome, ReceiptOrOrder, NoSignal, Newsletter };
class Evidence {
public:
    Evidence(std::string senderKey, std::optional<Date> date);
    virtual ~Evidence() = default;
    virtual int strengthHundredths() const = 0;       // 90 / 70 / 60 / 40 / 30, breach 80
    virtual std::string describe() const = 0;          // one short, non-sensitive sentence
    virtual bool impliesRecoveryDependency() const = 0;
    virtual std::string source() const = 0;            // "email" | "sms" | "breach" | "user"
    const std::string& senderKey() const;  const std::optional<Date>& date() const;
};
class EmailEvidence; class SmsEvidence; class BreachEvidence; class UserConfirmation;   // all `override`

// service.hpp / service_catalog.hpp
struct Service { std::string id, name, category; std::vector<std::string> domains, keywords; std::string how; };
class ServiceCatalog {
public:
    explicit ServiceCatalog(const std::string& servicesJsonPath);   // throws ConfigError
    const Service* match(const std::string& sender) const;                         // overload 1
    const Service* match(const std::string& sender, const std::string& text) const; // overload 2 (SMS: sender + body keywords)
    const Service* byDomain(const std::string& domain) const;
};

// account.hpp
enum class MigrationStatus { Pending, InProgress, Migrated, Closed, Unrelated, NeedsCheck };
enum class Confidence { Potential, BreachHistory, ConfirmedActive, ConfirmedDependency };
class Account {
public:
    Account(std::string id, std::string name, std::string category, bool inCatalog);   // validates non-empty
    void addEvidence(std::unique_ptr<Evidence> e);       // rejects nullptr (ValidationError)
    void setStatus(MigrationStatus s);  void confirmActive(bool);  void confirmDependency(bool);
    Confidence confidence() const;
    int confidenceStrengthHundredths() const;             // correlated streams + noisy-OR, cap 95 (2a item 8)
    bool allNonBreachStreamsWeak() const;                 // weak = stream strength < 50
    std::optional<Date> lastActivity() const;             // newest non-breach evidence date
    bool isResolved() const;                              // Migrated, Closed, Unrelated
    // getters for id, name, category, inCatalog, status, evidence summary per source (count, first, last, has_code)
private:
    std::vector<std::unique_ptr<Evidence>> evidence_;     // composition: Account owns its evidence
    // ...
};

// identifier.hpp
class Identifier { public: virtual ~Identifier() = default;
    virtual std::string type() const = 0; virtual std::string dependencyExplanation() const = 0;
    virtual std::string reassignmentNote() const = 0; };
class EmailIdentifier; class PhoneIdentifier;            // wording from CLAUDE.md section 12, no fixed 45 days

// risk_config.hpp / risk_factor.hpp / risk_engine.hpp
struct Context { Date today; std::string breachCheck; /* "not_checked"|"checked"|"unavailable" */ };
struct FactorResult { std::string name; int valueHundredths; int weight; int pointsHundredths; std::string explanation; };
class RiskConfig { public: explicit RiskConfig(const std::string& path);   // throws ConfigError
    int weight(const std::string& factor) const; int categoryValue(const std::string& table, const std::string& category) const;
    std::string levelFor(int score) const; };
class RiskFactor { public: virtual ~RiskFactor() = default;
    virtual FactorResult evaluate(const Account&, const Context&) const = 0; virtual std::string name() const = 0; };
// SensitivityFactor, RecoveryDependencyFactor, FinancialImpactFactor, BreachExposureFactor, RecencyFactor, UncertaintyFactor
struct RiskResult { int score; std::string level; std::vector<FactorResult> factors; };
class RiskEngine { public: explicit RiskEngine(const RiskConfig&); RiskResult assess(const Account&, const Context&) const;
private: std::vector<std::unique_ptr<RiskFactor>> factors_; };

// discovery.hpp, migration_planner.hpp, progress_analyzer.hpp, recommendation_engine.hpp
class MigrationPlanner { public:
    static int daysRemaining(const Date& today, const Date& deadline);                    // overload 1
    static int daysRemaining(const std::string& todayIso, const std::string& deadlineIso); // overload 2
    /* prioritise(), pacePerWeek() */ };

// report_generator.hpp
class ReportGenerator { public: virtual ~ReportGenerator() = default;
    virtual std::string generate(const AnalysisResult&) const = 0; };
class JsonReport; class MarkdownReport;

// engine.hpp / engine_session.hpp
class Engine { public: Engine(const std::string& configDir); nlohmann::json run(const nlohmann::json& request) const; };
class EngineSession { public: EngineSession(); ~EngineSession();   // RAII: destructor writes ONE line to stderr:
    void setAccountCount(int); };                                   // "moveout_engine: <n> accounts in <ms> ms"

// main.cpp: keep main() tiny. Put the logic in a testable function:
int runCli(int argc, char** argv, std::istream& in, std::ostream& out, std::ostream& err);
```

## Behaviour specification

### Input and output

- Contract: `CLAUDE.md` section 7, **schema_version 1**, including the fields added in 2a:
  `breach_check`, `verification`, `synthetic`. Echo `verification` and `synthetic` in the response.
- CLI: `moveout_engine [--config-dir <path>]` reads all of stdin, writes one JSON object to stdout.
  Default config dir: `config` relative to the current working directory. `--version` prints
  `moveout_engine 0.2.0` and exits 0. Unknown arguments → exit 2.
- Exit codes: 0 success · 2 `ValidationError` (also invalid JSON, unknown enum, missing field) · 3 `ConfigError`
  · 1 anything else. On non-zero exit, stdout holds `{"error": "<safe message>", "code": <n>}` and nothing else.
  No exception may escape `main()`.
- Validation (throw `ValidationError` with a safe message): stdin ≤ 5 MB; `schema_version == 1`; `today` ISO;
  `identifier.type` ∈ {email, phone}; `scenario` ∈ the five values; `deadline` null or ISO;
  `breach_check` ∈ {not_checked, checked, unavailable}; `verification` ∈ {email_otp, simulated, none};
  `synthetic` boolean; ≤ 20,000 evidence items; every string ≤ 300 characters; evidence `source` ∈
  {email, sms, breach}; dates ISO or null; `user_states` keys ≤ 100 chars, `status` ∈ the six values.
- The engine never needs and must not accept the user's identifier. If a request contains
  `identifier.value`, reject it with exit 2 ("identifier values must not be sent to the engine").

### Discovery (CLAUDE.md section 10 + 2a item 8)

- **Email:** match on the sender only (display name + address domain), never the subject. Match the catalog by
  registrable domain first (handle `co.uk`, `com.au`, `co.jp`, `com.br`), then display-name keywords.
- **Personal mail filter:** sender domain in the free-mail list and no catalog match → ignored, counted in
  `summary.ignored_personal`.
- **Unknown email senders** become accounts only if the subject has an account signal
  (code, verify, verification, confirm, password, reset, security, sign in, sign-in, login, log in, welcome, account).
  Id `u:<registrable domain>`, name = registrable domain, category `unknown`, `in_catalog: false`.
- **SMS:** `match(sender, text)`. Unknown SMS senders become accounts only if `has_code` is true.
  Id `u:sms:<lowercase alphanumeric sender>`, name = sender as given (trimmed).
- **Breach:** `service_hint` matched by domain or name; unknown → id `b:<domain or name>`, category `unknown`.
- **Signal per item:** `has_code` or subject/body with code/reset/password → CodeOrReset (90);
  verify/verification/confirm/welcome → VerifyOrWelcome (70); receipt/order/invoice/payment received →
  ReceiptOrOrder (60); newsletter/digest/offer/sale/% off/deal → Newsletter (30); otherwise NoSignal (40).
- **Streams:** group an account's items by `(source, normalised sender)`. Stream strength = strongest item
  + 5 per extra item, at most +10, capped at 95. Account confidence strength = noisy-OR over streams in
  integers without overflow: start `q = 100`; for each stream `q = (q × (100 − s) + 50) / 100`; strength =
  `min(100 − q, 95)`. Example: streams 70 and 60 → q = 30, then 12 → strength 88.
  Bands: ≥ 80 high, ≥ 50 medium, else low.
  20 newsletters from one sender must stay at 40 (weak). Only user confirmation sets Confirmed* confidence.

### Risk (CLAUDE.md section 9 + 2a items 4 and 5) — integer hundredths only

- `config/risk_weights.json` holds: `weights` (6 factors, must sum to 100), `levels`
  (`critical: 70, high: 50, medium: 30`), category tables `sensitivity` and `financial_impact`
  (categories: email_cloud, bank, identity, payments, messaging, developer, social, shopping, travel,
  games_media, unknown), and the fixed values for recovery, breach, recency and uncertainty, all as
  integers 0–100. `RiskConfig` throws `ConfigError` if weights do not sum to 100, a value is outside 0–100,
  a factor or category is missing, or thresholds are not strictly descending.
- Factor values:
  - **recovery_dependency:** confirmed dependency 100 · any stream with CodeOrReset 90 · every item Newsletter 20 ·
    status Unrelated 0 · otherwise unknown 50.
  - **sensitivity / financial_impact:** from the category tables; `unknown` → 50.
  - **breach_exposure:** `not_checked` or `unavailable` → 30, explanation "Breach history unknown: no breach check
    was run."; `checked` + breach with a class containing "Password" → 100; `checked` + other breach → 60;
    `checked` + none for this account → 0, "Checked: no known breach for this service."
  - **recency:** last non-breach evidence ≤ 90 days before `today` → 100 · ≤ 365 → 60 · older → 30 · none dated → 50.
  - **uncertainty:** 100 if `in_catalog` is false, or if every non-breach stream is weak (< 50); breach-only
    catalog accounts → 0; otherwise 0.
- `points_hundredths = weight × value_hundredths`; `score = (Σ points_hundredths + 50) / 100` (integer division).
  Each factor's explanation is one plain sentence. Migration status never changes the score.
- **Golden fixtures** (must be reproduced through the full `Engine::run` path, with `today` fixed):

  | Request evidence | Expected values (rec, sens, fin, breach, recency, unc) | Score / level |
  |---|---|---|
  | Email from `Revolut <no-reply@revolut.com>`, subject "Your verification code", `has_code: true`, 7 days before today; `breach_check: not_checked` | 90, 100, 100, 30, 100, 0 | **85 critical** |
  | SMS from `NovaPay`, `has_code: true`, 3 days before today; not in catalog | 90, 50, 50, 30, 100, 100 | **68 high** |
  | Email from `Spotify <no-reply@spotify.com>`, subject "Welcome to Spotify", 730 days before today | 50, 40, 20, 30, 30, 0 | **35 medium** |

### Planning, progress, recommendations, reports

- **Priority order:** unresolved accounts first (Pending, InProgress, NeedsCheck), by score descending, then name;
  resolved accounts last. `priority_rank` starts at 1.
- **days_remaining:** `null` when there is no deadline; negative when the deadline has passed (report it as passed,
  never clamp silently).
- **pace_per_week:** unresolved critical + high accounts divided by remaining weeks (`ceil(days / 7)`, minimum 1),
  rounded up; if the deadline has passed, all of them.
- **progress_pct:** resolved ÷ total × 100, rounded half up; 0 when total is 0.
- **Recommendations:** one sentence per account, depending on status, level and identifier type
  (e.g. critical + pending + email → "Change the email in Revolut first: it receives login or reset codes.").
  `next_action` names up to two top-ranked unresolved accounts, or says that no unresolved critical or high
  accounts remain **without** saying the identifier is safe to abandon.
- **MarkdownReport:** title, generation date (`today`), a header line `SYNTHETIC DEMO DATA — NOT A REAL SCAN`
  when `synthetic` is true, a line `Verification: simulated — ownership not proven` when `verification` is
  `simulated`, summary, unresolved accounts by priority (score, level, top factors, recommendation), resolved
  accounts, methodology, and the disclaimer "Heuristic prototype. Discovery may be incomplete. This report does
  not guarantee that the identifier is safe to abandon." It must never contain the words "guarantee that it is
  safe", "all accounts", "certificate", or "safe to abandon" outside that disclaimer sentence.
- **JsonReport:** builds the response object of section 7.

### Config: services.json

- Port every service from the v0.1 JavaScript catalog in `static/index.html` (the array `C`): keep the same
  `id`, `name` and `how` text so the frontend stays compatible. Map categories: core→email_cloud, bank→bank,
  pay→payments, id→identity, msg→messaging, social→social, shop→shopping, move→travel, fun→games_media,
  dev→developer. Add `domains` (e.g. revolut → revolut.com; google → google.com, accounts.google.com) and
  display-name `keywords` for each.
- Add the free-mail domain list as `personal_domains` in the same file.

## Tests (must be written and run in this phase)

Use the self-written runner (`CHECK(expr)`, `CHECK_EQ(a, b)`, `CHECK_THROWS(expr, ExceptionType)`, a registry,
a summary line `N tests, M checks, F failures`, exit code = number of failed tests capped at 255).
Minimum test cases:

| File | Must cover |
|---|---|
| `test_date.cpp` | valid parse; leap day 2028-02-29 valid and 2027-02-29 invalid; bad formats throw; daysUntil across a year; comparison operators |
| `test_catalog.cpp` | both `match` overloads; domain match beats keyword; registrable domain (`mail.revolut.com`, `example.co.uk`); missing/broken services.json → ConfigError |
| `test_discovery.cpp` | email matched on sender not subject (subject "Your Apple receipt" from an unknown free-mail friend → ignored); personal-mail filter counted; unknown sender with/without signal; SMS with/without code; email + SMS + breach for the same service → one account; dedup by domain |
| `test_evidence_streams.cpp` | 20 newsletters from one sender stay at 40 and weak; 10 code emails → 95 cap; two independent 90 streams → 95 cap; one 70 + one 60 → 88; user confirmation sets Confirmed* confidence |
| `test_risk_factors.cpp` | every factor and branch, including all four breach states (not_checked, unavailable, checked-none, checked-found with and without passwords) and recency boundaries (90 / 91 / 365 / 366 days) |
| `test_risk_engine.cpp` | the three golden fixtures exactly (score, level and every factor value); points sum to the score ±1; level boundaries 29/30, 49/50, 69/70; status change does not change score |
| `test_config.cpp` | weights summing to 99 → ConfigError; value 101 → ConfigError; missing category → ConfigError; non-descending thresholds → ConfigError; changing a weight in a temp config changes the score without recompiling |
| `test_planner.cpp` | priority ordering with mixed statuses; both `daysRemaining` overloads agree; null deadline; passed deadline negative; pace calculation |
| `test_progress.cpp` | counts by level and status; unresolved critical/high; progress % rounding; empty input |
| `test_reports.cpp` | Markdown includes synthetic header only when synthetic; simulated-verification line only when simulated; disclaimer present; forbidden phrases absent; JSON report has every required key |
| `test_cli.cpp` | `runCli` with sample request → exit 0 and valid JSON; invalid JSON → 2; schema_version 2 → 2; `identifier.value` present → 2; string of 301 chars → 2; broken config dir → 3; `--version`; unknown flag → 2; stdout on error contains only the error object |
| `test_performance.cpp` | 5,000 generated evidence items analysed in under 2,000 ms (measure with `std::chrono`, print the time) |
| `test_polymorphism.cpp` | a `std::vector<std::unique_ptr<Evidence>>` of all four subclasses returns the right strengths via base pointers; deleting through a base pointer is safe (virtual destructor); same for `RiskFactor` and `ReportGenerator` |

Also add CLI fixtures in `engine/tests/fixtures/` and run them manually (see acceptance criteria).

## Acceptance criteria (all must be checked by actually running commands)

1. `engine\build.bat` completes with **zero warnings from our code** and produces `build\moveout_engine.exe`
   and `build\moveout_tests.exe`.
2. `cmake -S engine -B build\cmake && cmake --build build\cmake && ctest --test-dir build\cmake --output-on-failure` passes.
3. `build\moveout_tests.exe` exits 0; the summary line shows 0 failures. Every row of the test table above exists.
4. From a plain PowerShell window:
   - `build\moveout_engine.exe --version` → `moveout_engine 0.2.0`
   - `Get-Content engine\tests\fixtures\sample_request.json | build\moveout_engine.exe --config-dir config` → valid JSON, exit 0
   - same with `invalid_json.txt` → exit 2, only `{"error":...,"code":2}` on stdout
   - same with `bad_schema.json` → exit 2
   - `--config-dir engine\tests\fixtures\bad_weights` → exit 3
   Show each command, its stdout (shortened if long) and `$LASTEXITCODE`.
5. The three golden fixtures give **85 / 68 / 35** with the exact factor values in the table.
6. Changing a weight in a copy of `risk_weights.json` changes a score without recompiling (covered by a test).
7. The engine never reads or writes anything except `config/` and stdin/stdout; it has no network code.
8. No exception escapes `main()` (covered by `test_cli.cpp`).
9. `python -m pytest -q` still shows **15 passed** (Python is untouched, but prove it).
10. `docs/oop-mapping.md` draft lists, for each of the nine OOP concepts, at least one real `file:line — class::member`
    reference from the code you wrote.
11. All new files are committed in one commit: `phase 1: C++ engine, config, unit tests`. Do not tag.

## Rules for this phase

- Follow `CLAUDE.md` coding standards: `override` everywhere, virtual destructors on bases, `std::unique_ptr`,
  no raw `new`/`delete`, no `using namespace std;` in headers, deterministic (today comes from the request).
- Do not modify `backend/`, `static/`, Python tests, `.env*`, `.gitignore` or `CLAUDE.md`. If you believe a
  change to `CLAUDE.md` or the contract is needed, list it in your report instead.
- Do not add dependencies other than `json.hpp`.
- Budget: about 90 minutes. If you are running over, finish the engine and the tests first; keep the Markdown
  report minimal but compliant. Never skip or weaken a test to make it pass.
- **Never say a test passed or a command worked unless you ran it and saw the output.** If a command could not
  be run, say so and why.

## When you finish — report, then STOP

Reply with:

1. Files created (tree) and approximate line counts.
2. Every command from the acceptance criteria with its real output (summary lines verbatim) and exit code.
3. The C++ test summary line and the pytest summary line, copied exactly.
4. The golden fixture results (score, level, factor values).
5. Any deviation from this prompt or `CLAUDE.md`, any proposed contract changes, and any open questions.
6. The commit hash.

Then **stop and wait for my approval before starting Phase 2.** Do not begin Python integration.
