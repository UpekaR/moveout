# MoveOut: A Digital Identity Migration and Account Security Management System

**Leave your identifier. Not your security.**

## Project Author & Maintainer

**Upeka Rathnayaka**  
BSc Information Systems — Riga Nordic University

- GitHub: [@UpekaR](https://github.com/UpekaR)
- Academic project: System and Object-Oriented Programming

### Development Acknowledgements

MoveOut was developed under my direction, with AI-assisted planning, implementation, testing and documentation using Claude and ChatGPT.

Before you lose an email address or a phone number (when you graduate, leave a job, close an account or change
number), MoveOut finds the services that still send login and reset codes to it, scores each one by account-takeover
risk with an explainable C++ engine, and tracks the migration until the risky dependencies are dealt with. It runs on
your own computer, analyses only sanitised message headers, and never claims to have found every account.

![Email demo dashboard (synthetic data)](docs/screenshots/dashboard-email-demo.png)

## The problem

People change identifiers all the time, but their accounts do not follow automatically. Banks, shops, social networks
and work tools keep sending password resets and one-time codes to the old address or number. Phone carriers reassign
disconnected numbers to new customers, and some providers and institutions delete addresses and may later reissue
them. Whoever receives those codes next can take over the accounts. Researchers at Princeton (Lee and Narayanan, 2021) showed that recycled phone numbers expose previous owners to exactly this kind of takeover. The usual advice,
"update your contact details everywhere", fails because nobody has a list of "everywhere".

## What MoveOut does

- **Finds potential accounts** that depend on the identifier, from inbox headers (live IMAP scan), an Android SMS
  backup (`.xml`) or an MBOX export, plus an optional breach check.
- **Scores each account** from 0 to 100 with six weighted, explained factors (recovery dependency, sensitivity,
  financial impact, breach exposure, recency, uncertainty) and ranks them: Critical, High, Medium, Low.
- **Plans the migration** for a scenario and a date: days remaining, weekly pace, the next action, and guidance on
  where to change the identifier, specific to email or phone.
- **Tracks progress** with six statuses and two confirmations; changes re-run the engine on stored evidence, without
  rescanning.
- **Produces reports** in HTML (print to PDF) and Markdown, written entirely by the engine, without the identifier.
- **Runs an offline demo** with invented data for presentations, clearly marked and kept apart from real data.

## What it does not do

- It does not look up addresses or numbers you do not control: scans use only the address whose inbox you showed
  you can read, and phone numbers can only be analysed from your own SMS backup.
- It does not store mail: headers are sanitised at once, kept in memory for 30 minutes, never written to disk.
- It does not guarantee completeness or safety: results are potential accounts, and nothing says an identifier is
  "safe to abandon".

## Screenshots

All images show synthetic demo data for the invented person Alex Demo; no live scan was captured.

|                                                                                              |                                                                           |
| -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------- |
| ![Expanded account card with the six factor bars](docs/screenshots/account-card-factors.png) | ![Phone demo with 32 potential accounts](docs/screenshots/phone-demo.png) |
| Expanded account: six factors, explanations, guidance                                        | Phone demo (43 invented texts)                                            |
| ![HTML report page](docs/screenshots/report-html.png)                                        | ![Report printed to PDF, page 2](docs/screenshots/report-pdf-page.png)    |
| HTML report                                                                                  | The same report printed to PDF (A4)                                       |

## Architecture

```mermaid
flowchart LR
    B["Browser: index.html + app.js"] -- "HTTP JSON" --> S["server.py (FastAPI)"]
    S --> Z["sanitize.py: privacy boundary"]
    Z --> A["analysis_store.py: memory, 30 min"]
    A -- "stdin JSON" --> E["C++ engine: Discovery, RiskEngine,<br/>MigrationPlanner, ReportFactory"]
    E -- "stdout JSON" --> A
    C[("services.json, risk_weights.json")] --> E
    D["demo.py: demo/*.json"] --> Z
```

The browser talks only to its own server; the server is the only part that reaches the network (SMTP, allowlisted
IMAP hosts, HIBP). The engine makes every decision and never sees the identifier.

```mermaid
sequenceDiagram
    participant B as Browser
    participant S as server.py
    participant Z as sanitize.py
    participant A as analysis_store.py
    participant E as C++ engine
    B->>S: verify (emailed 6-digit code)
    B->>S: scan (app password, used once)
    S->>Z: headers
    Z->>A: sanitised evidence only
    A->>E: request without address, codes or people
    E-->>B: scores, plan, guidance (dashboard)
    B->>S: download report
    S->>E: re-run on stored evidence
    E-->>B: HTML or Markdown report
```

Every request to the engine passes a privacy guard first; the demo feeds invented data through the same path.
Details: [docs/architecture.md](docs/architecture.md).

## C++ engine and OOP

The engine (C++17, about 3,800 lines of sources and headers, no dependencies except the single-header nlohmann/json) reads one JSON
request on stdin and writes one JSON response on stdout. It never touches the network and reads only `config/`.
Class diagram: [docs/uml.md](docs/uml.md). Every concept with line references: [docs/oop-mapping.md](docs/oop-mapping.md)
(checked automatically by `tests/test_docs.py`). Paths are relative to `engine/`.

| Concept                      | Where (file:line — name)                                                       |
| ---------------------------- | ------------------------------------------------------------------------------ |
| Classes and objects          | `include/moveout/account.hpp:25 — Account`                                     |
| Encapsulation                | `src/account.cpp:73 — Account::addEvidence`                                    |
| Inheritance                  | `include/moveout/html_report.hpp:9 — HtmlReport : ReportGenerator`             |
| Abstraction                  | `include/moveout/risk_factor.hpp:36 — RiskFactor::evaluate`                    |
| Polymorphism                 | `src/risk_engine.cpp:26 — RiskFactor::evaluate`                                |
| Constructors and destructors | `src/engine_session.cpp:11 — EngineSession::~EngineSession`                    |
| Overloading                  | `include/moveout/service_catalog.hpp:18 — ServiceCatalog::match`               |
| Overriding                   | `include/moveout/recency_factor.hpp:12 — RecencyFactor::evaluate ... override` |
| Exception handling           | `src/report_factory.cpp:14 — ValidationError`                                  |

## Risk scoring

**Heuristic prototype, not a validated risk model.** Values are integer hundredths; weights sum to 100.

| Factor              | Weight | Values (0–100)                                                                                                                     |
| ------------------- | -----: | ---------------------------------------------------------------------------------------------------------------------------------- |
| Recovery dependency |     30 | user confirmed 100 · codes or resets seen 90 · only newsletters 20 · unknown 50                                                    |
| Sensitivity         |     25 | email and cloud, bank, identity 100 · payments 90 · messaging, work tools 70 · social 60 · shopping, travel, games 40 · unknown 50 |
| Financial impact    |     20 | bank, payments 100 · shopping 50 · travel 40 · others 20 · unknown 50                                                              |
| Breach exposure     |     10 | breach with passwords 100 · without 60 · checked, none 0 · not checked 30                                                          |
| Recency             |     10 | ≤ 90 days 100 · ≤ 365 days 60 · older 30 · undated 50                                                                              |
| Uncertainty         |      5 | not in the catalog or only weak evidence 100 · otherwise 0                                                                         |

`score = (Σ weight × value + 50) / 100` (integer division, round half up). Levels: Critical ≥ 70, High 50–69,
Medium 30–49, Low < 30. Golden examples (tested in C++ and through the API):

| Case                                             | Score           |
| ------------------------------------------------ | --------------- |
| Revolut, a code email last week, no breach check | **85 critical** |
| Unknown "NovaPay", one code SMS                  | **68 high**     |
| Spotify, one welcome email two years ago         | **35 medium**   |

**Unknown raises risk:** an account MoveOut cannot classify is scored as "could matter", which is why many unknown
services are High, and why nothing drops below Medium until a breach check has run. Migration status never changes the
score. Details: [docs/risk-model.md](docs/risk-model.md).

## Security and privacy

- Inbox access is verified with an emailed 6-digit code (HMAC-hashed, 10 minutes, single use, 5 tries). This shows
  that you can read the inbox, not that you own the address. Without a mail server, development mode prints the code
  in the terminal, works only from localhost and is labelled "simulated" everywhere.
- The app password is used for one IMAP login to an allowlisted host and discarded; never stored, logged or returned.
- `sanitize.py` removes addresses and numbers, keys people by HMAC, masks every digit run and drops reply threads
  before anything reaches the engine; a guard blocks the run otherwise.
- Strict CSP (no inline script or style), no external origins, no cookies; only a salt and statuses are kept in the
  browser, under a salted hash (hashing is not encryption).
- Reports never contain the identifier, but service names and domains can reveal an institution or personal
  circumstances: treat report files as personal documents. Report filenames are ignored by Git.
- Before publishing a copy, run `tools\check_repo_privacy.ps1 -Address <your address>`: it searches the working tree
  and the full Git history and prints only file names and commit hashes.

### Verification status

| Integration                                                                 | Status                                                                      |
| --------------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| Real OTP delivery over SMTP                                                 | Not tested end to end (tests replace the send function)                     |
| Live HIBP breach lookup with a real API key                                 | Not tested (mocked only)                                                    |
| Outlook.com IMAP with an app password                                       | Unverified (Microsoft may refuse app passwords)                             |
| Live iCloud IMAP scan                                                       | Tested manually by the author (911 messages scanned, 42 potential accounts) |
| Everything else (engine, sanitiser, API, demo, reports, wording, isolation) | Automated tests, see [Testing](#testing)                                    |

Full review: [docs/security.md](docs/security.md).

## Getting started on Windows

Prerequisites: Python 3.11+, MinGW-w64 g++ 13+ (MSYS2 or a standalone build) on PATH, Git; Microsoft Edge for the
print check.

```powershell
git clone <repository-url> moveout
cd moveout
python -m venv .venv
.venv\Scripts\Activate.ps1
pip install -r requirements.txt -r requirements-dev.txt
engine\build.bat                                         # builds build\moveout_engine.exe and build\moveout_tests.exe
build\moveout_tests.exe
python -m pytest -q
powershell -ExecutionPolicy Bypass -File tools\start_demo.ps1   # offline demo at http://127.0.0.1:8000
```

**Live mode:** `uvicorn backend.server:app --reload`, then open http://localhost:8000. Without `.env` it runs in
development mode (simulated verification). For real codes by email, copy `.env.example` to `.env` and set the
`SMTP_*` values and `MOVEOUT_SECRET`; `HIBP_API_KEY` enables the breach check. Never commit `.env`.

**Linux / macOS:** `bash engine/build.sh`, `./build/moveout_tests`, `python -m pytest -q`,
`MOVEOUT_DEMO=1 uvicorn backend.server:app --host 127.0.0.1`.

Step-by-step guide and troubleshooting: [docs/windows-setup.md](docs/windows-setup.md). Presentation script:
[docs/demo-script.md](docs/demo-script.md).

## Testing

| What                                                                                                                                    | Command                                                                                          |
| --------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| C++ unit tests (self-written runner)                                                                                                    | `build\moveout_tests.exe`                                                                        |
| Python tests (FastAPI TestClient, fakes for SMTP, IMAP and HIBP, the real engine)                                                       | `python -m pytest -q`                                                                            |
| Print check: both demo reports to PDF with Edge headless; every account, explanation, method line and the disclaimer must be in the PDF | `python tools\check_print.py`                                                                    |
| Repository privacy check (your address as a parameter; prints names and hashes only)                                                    | `powershell -ExecutionPolicy Bypass -File tools\check_repo_privacy.ps1 -Address you@example.com` |

### Test results (10 Dec 2026)

Final run from a clean clone of commit `8aa45a9` in a temporary folder, with a fresh venv (Windows 11, g++ 14.2, Python 3.11.9); `tools\start_demo.ps1` was also started there (`demo_default: true`, email demo 37 accounts):

| Suite                         | Result                                                              |
| ----------------------------- | ------------------------------------------------------------------- |
| `engine\build.bat`            | 0 warnings (`-Wall -Wextra`)                                        |
| `build\moveout_tests.exe`     | 108 tests, 2069 checks, 0 failures                                  |
| `python -m pytest -q`         | 347 passed, 1 warning (Starlette/httpx deprecation)                 |
| `python tools\check_print.py` | PASSED: email demo 25 pages, phone demo 22 pages, 0 strings missing |

## Project structure

```
backend/         FastAPI server: verification, scan, sanitiser, engine bridge, analysis store, demo loader
engine/          C++17 engine: include/moveout/*.hpp, src/*.cpp, tests/ (unit tests), build.bat, build.sh, CMakeLists.txt
config/          services.json (catalog with verified domains), risk_weights.json (the risk model)
demo/            synthetic inbox, SMS and breaches for the invented Alex Demo; demo_request.json for the CLI
static/          index.html, app.js, app.css: the page (no frameworks, no external resources)
tests/           pytest suites (security, privacy boundary, isolation, reports, demo, docs, ...)
tools/           start_demo.ps1, check_print.py, check_repo_privacy.ps1, check_env.ps1
docs/            architecture, UML, OOP mapping, risk model, security, Windows setup, roadmap, demo script, screenshots
```

## Limitations

- Heuristic, unvalidated risk model; discovery is incomplete (headers only; iCloud IMAP reads the inbox only).
- Masking reduces but does not remove personal text (names in service subjects can remain); the display-name
  heuristic can keep a person's name or drop a brand; subjects of unknown non-free-mail senders are kept.
- Without `MOVEOUT_SECRET`, anonymous sender keys change at every start.
- App passwords grant broad mailbox access; the breach check needs a paid HIBP key; SMS import is Android-only;
  Outlook app passwords may not work.
- Local single-user prototype on plain HTTP over loopback.
- Low is impossible while breach history is unknown (minimum 31).
- Windows PowerShell 5.1 may garble non-ASCII characters in redirected Markdown output (HTML is pure ASCII).
- Reports and dashboards can identify a person indirectly through domains and the list of services.

## Roadmap

OAuth with read-only header scopes instead of app passwords; an Android companion app; an engine-exported signal
vocabulary for stricter text minimisation; a larger community-maintained catalog with verified domains; AI-assisted
explanations from sanitised metadata (opt-in, never deciding); validation of the risk weights. See
[docs/roadmap.md](docs/roadmap.md) and the [changelog](CHANGELOG.md).

## Academic context

Built for the course **System and Object-Oriented Programming**. The C++ engine demonstrates classes and objects,
encapsulation, inheritance, abstraction, polymorphism, constructors and destructors, overloading, overriding and
exception handling, each with references to real code (table above).

## License

License: to be decided by the author.
