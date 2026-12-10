# CLAUDE.md — MoveOut v0.2

Claude Code reads this file automatically. Follow it for every change in this repository.
If an instruction here conflicts with a request in chat, ask the user before deviating.

---

## 1. Project identity

- **Product:** MoveOut
- **Academic title:** MoveOut: A Digital Identity Migration and Account Security Management System
  (Phase 5: Phase 6 / AI is not implemented, so per 2a item 11 the title has no "AI-Assisted"; AI is future work)
- **Tagline:** Leave your identifier. Not your security.
- **Course:** System and Object-Oriented Programming (C++ OOP is graded)
- **Domain:** preventive cybersecurity, digital identity lifecycle, account takeover prevention
- **What it does:** before a person loses an email address or phone number (graduation, job change,
  new number, closing an account, moving country), MoveOut finds the services that still depend on it,
  scores each by takeover risk, and tracks the migration until the risky dependencies are resolved.

## 2. Golden rules (never break these)

1. **Do not rebuild from scratch.** v0.1 works (live iCloud scan found 53 potential accounts). Refactor and extend.
2. **Keep every v0.1 feature working:** OTP flow, live IMAP scan, SMS (.xml) and MBOX import, sample data,
   checklist, copy checklist, clear.
3. **Commit before each phase** with a message `phase N: <summary>`. Tag `v0.1` before any change, `v0.2` at the end.
4. **Never claim a test passed unless you ran it and saw it pass.** Paste the real command and the real
   summary line. If something was not run, say "not run" and why.
5. **The C++ engine makes every security decision** (classification, scoring, prioritisation, deadlines,
   progress, recommendations, report). Python and JavaScript never re-implement these rules.
   There is no silent JavaScript fallback; if the engine is missing, the API returns 503 with build steps.
6. **Privacy beats convenience.** See section 11. When unsure, send less data.
7. **Honest wording.** Say "potential accounts". Never claim all accounts were found, never issue a
   "safe to abandon" guarantee, always label synthetic data.
8. **Small, verifiable steps.** After each meaningful change: build, run the relevant tests, then continue.

## 2a. Review clarifications (approved 10 Dec 2026 — binding, override anything below)

1. **.gitignore first.** It exists and was verified before the first commit (secrets, `.env*`, mailbox exports,
   SMS backups, reports, build output). Keep it that way; synthetic files in `demo/` are explicitly allowed.
2. **v0.1 preserved** as Git tag `v0.1`. The live iCloud scan path (`fetch_headers`, IMAP login, header parsing)
   must keep working; change it only with a test that proves equivalent behaviour.
3. **Environment** is checked with `tools/check_env.ps1` on Windows before Phase 1.
4. **Exact scoring arithmetic.** Factor values are stored as integer hundredths (0–100) and weights as integers
   summing to 100. `points_hundredths = weight × value_hundredths`; `score = (Σ points_hundredths + 50) / 100`
   (integer division = round half up). No floating point in score or level decisions. Displayed points =
   hundredths / 100. The fixtures 85 / 68 / 35 were recomputed exactly and hold.
   **Weak evidence** = an evidence stream whose strength is below 0.50 (see 8). The uncertainty factor is 1.0
   when the service is not in the catalog **or** every non-breach evidence stream for the account is weak;
   otherwise 0.0. Breach-only accounts: uncertainty 0.0 if the breached service is in the catalog, recency
   "unknown" (0.5) because a breach date is not account activity.
5. **Explicit breach-check state** in every request: `"breach_check": "not_checked" | "checked" | "unavailable"`.
   `not_checked` and `unavailable` (no key, HTTP error) → breach factor 0.3 with the explanation "Breach history
   unknown: no breach check was run." `checked` and no breach for this account → 0.0, "Checked: no known breach
   for this service." `checked` and found → 1.0 with passwords / 0.6 without. The server distinguishes HIBP 404
   (checked, none) from 503 (not configured) and errors. The UI shows one badge: Not run / No breaches found /
   N breaches found / Unavailable.
6. **Privacy tests ignore dates.** The leak test checks only free-text fields (`sender`, `text`, `service_hint`)
   for runs of 4+ digits and for the user's identifier. `date` fields are validated separately as strict
   `YYYY-MM-DD` and excluded from the digit check. Masking replaces digits with `•` in free text only.
7. **Evidence kept in session memory.** The server keeps an in-memory analysis store:
   `analysis_id → {owner, identifier_hash, kind: live|import|demo, synthetic: bool, verification, sanitized
   evidence, breach_check, user_states, expires}`. Expiry follows the session (30 min, sliding on use);
   nothing is written to disk. `POST /api/analyze` (imports) and the live scan endpoints return an
   `analysis_id`; `PUT /api/analysis/{id}/states` re-runs the engine on the stored evidence with new statuses.
   No rescan per status change. Live analyses are bound to the verified session token; import and demo
   analyses to a random owner secret returned once. Statuses are also mirrored in browser `localStorage`
   under `SHA-256(identifier)` so they survive a reload; evidence does not (after expiry the user rescans).
8. **Correlated evidence.** Items are grouped into streams by `(source, normalised sender)`. A stream's
   strength = its strongest item + 0.05 per additional item, capped at +0.10 and at 0.95. Independent streams
   (different senders, channels or a breach) combine by noisy-OR `1 − Π(1 − s)`, capped at 0.95. Only a user
   confirmation sets confidence to confirmed. Strength bands: ≥ 0.80 high, ≥ 0.50 medium, else low.
   Item strengths: code or reset 0.90 · verify or welcome 0.70 · receipt or order 0.60 · catalog sender with
   no signal 0.40 · newsletter or marketing 0.30 · breach record 0.80.
9. **Synthetic data is isolated.** Demo analyses are created only by demo endpoints, carry `synthetic: true`,
   are never merged with live or import analyses, use a separate `localStorage` namespace (`demo:`), show a
   banner on every screen, and the report header reads "SYNTHETIC DEMO DATA — NOT A REAL SCAN".
10. **Simulated verification is unmistakable.** Sessions carry `verification: "email_otp" | "simulated"`.
    Simulated mode exists only when SMTP is not configured **and** the request comes from localhost.
    The terminal line reads `[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for s***@icloud.com: 123456`.
    The UI shows an amber badge "Simulated verification — ownership not proven" instead of the green
    "Inbox access verified (email code)" (Phase 4 wording; "ownership verified" is never used), every API response and the report include the `verification` value, and a test
    asserts both states are distinguishable.
11. **Title.** If Phase 6 (AI) is not implemented and tested, the README and UI use
    "MoveOut: A Digital Identity Migration and Account Security Management System".

## 3. Starting point (v0.1) and current state (Phase 2)

```
backend/server.py         FastAPI: /api/config, /api/start, /api/verify, /api/breaches, /api/inbox,
                          /api/analyze, PUT /api/analysis/{id}/states, /   (run: uvicorn backend.server:app --reload)
backend/settings.py       .env loader, paths (from PROJECT_ROOT), engine limits mirrored from request.hpp
backend/sanitize.py       privacy boundary: has_code, scrub_text, sender/breach sanitisers, request builder, guard
backend/engine_client.py  subprocess bridge to the engine (stdin/stdout only), error mapping
backend/analysis_store.py in-memory analyses (sanitised evidence only), owner-bound, 30-min sliding expiry
static/index.html         UI + JS: local SMS/MBOX parsing and masking, renders engine results (no classifier)
engine/                   C++17 engine (Phase 1)      config/  services.json, risk_weights.json
tests/                    pytest: conftest.py (fakes for SMTP/IMAP/HIBP, real engine), fake_engine.py, test_*.py
tools/check_env.ps1       Windows environment check
requirements.txt          fastapi, uvicorn          requirements-dev.txt  pytest, httpx
.env.example  .gitignore  README.md  CLAUDE.md
```

v0.1 issues and their state:
- `/api/inbox` accepted a custom `imap_host` → **fixed in Phase 2** (allowlist only; unknown field → 422).
- Dev mode printed the full address with the code → **fixed in Phase 2** (masked address, labelled simulated
  verification, localhost only).
- Raw inbox headers were returned to the browser → **fixed in Phase 2** (only the engine's analysis is returned).
- Classification and risk lived in JavaScript → **fixed in Phase 2** (removed; the C++ engine decides).
- Gmail-only app-password instructions → provider-specific text (Phase 3).
- One migration status (done/not done) shared across identifiers → statuses now live in the server-side analysis;
  six-value UI and per-identifier `localStorage` mirror in Phase 3.

## 4. Target architecture

```
Browser (static/)           Python server (backend/)             C++ engine (engine/)
- parse SMS/MBOX locally    - OTP, sessions, rate limits         - Discovery + dedup
- mask digits               - IMAP header scan (allowlist)       - RiskEngine (weighted, explainable)
- dashboard, statuses       - HIBP client                        - MigrationPlanner, ProgressAnalyzer
- report download           - sanitize.py (strip identifiers)    - RecommendationEngine
        |  HTTP JSON        - engine_client.py  --stdin JSON-->  - JsonReport, MarkdownReport
        +------------------>- demo.py (offline synthetic data)   <--stdout JSON--
                            - ai_assist.py (optional)            reads config/*.json only
```

- The browser never calls external services.
- The engine never touches the network or the disk except reading `config/`.
- Offline demo mode feeds synthetic data from `demo/` through the same pipeline.

## 5. Commands

### Windows (VS Code terminal, PowerShell)

```powershell
# one-time
python -m venv .venv
.venv\Scripts\Activate.ps1
pip install -r requirements.txt -r requirements-dev.txt

# build the engine (MSYS2 MinGW-w64 g++ on PATH, or run from a "Developer Command Prompt" for MSVC)
engine\build.bat            # -> build\moveout_engine.exe and build\moveout_tests.exe

# run C++ unit tests
build\moveout_tests.exe

# run Python tests (needs the engine built)
python -m pytest -q

# run the app
uvicorn backend.server:app --reload
# open http://localhost:8000
```

### Linux / macOS

```bash
python3 -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt -r requirements-dev.txt
bash engine/build.sh        # -> build/moveout_engine and build/moveout_tests
./build/moveout_tests
python -m pytest -q
uvicorn backend.server:app --reload
```

### CMake (optional, either OS)

```bash
cmake -S engine -B build && cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

Toolchain check (Phase 0): `g++ --version` must print g++ 9 or newer (C++17). If it fails, stop and
tell the user how to install MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc`, add `C:\msys64\ucrt64\bin` to PATH)
or Visual Studio Build Tools. Do not write engine code until a compiler works.

## 6. Folder structure

```
moveout/
├─ CLAUDE.md  README.md  .env.example  .gitignore
├─ requirements.txt  requirements-dev.txt
├─ backend/   __init__.py server.py otp.py mail_scan.py breaches.py engine_client.py
│             sanitize.py demo.py ai_assist.py settings.py
├─ engine/    CMakeLists.txt build.bat build.sh
│             include/moveout/*.hpp   src/*.cpp (+ main.cpp)
│             tests/test_runner.hpp tests/test_*.cpp
│             third_party/nlohmann/json.hpp
├─ config/    services.json  risk_weights.json
├─ demo/      synthetic_email.json  synthetic_sms.xml  synthetic_breaches.json
├─ static/    index.html (may split into app.js, app.css)
├─ tests/     test_security.py test_engine_integration.py test_discovery.py
│             test_scoring.py test_migration.py test_invalid_input.py conftest.py
├─ docs/      architecture.md uml.md oop-mapping.md risk-model.md security.md
│             roadmap.md windows-setup.md
└─ build/     (git-ignored)
```

`json.hpp`: download once from the nlohmann/json GitHub release (single header, v3.11.x), commit it,
note the version and MIT license in `engine/third_party/README.md`.

## 7. Python ↔ C++ contract (schema_version 1)

The engine at `fb17890` (plus the Phase 2 sender-format fix and the Phase 3 changes below) is the source of truth;
this section describes it. Phases 3 and 4 added fields but no breaking change, so `schema_version` stays 1.

CLI (Phase 4, for presentations): `moveout_engine --config-dir config --format json|markdown|html` (default `json`).
With `markdown` or `html` only that report is printed (`--format pdf` or a missing value → exit 2). Example:
`Get-Content demo\demo_request.json | build\moveout_engine.exe --config-dir config --format html > report.html`.
The HTML report is pure ASCII (non-ASCII as numeric entities), so Windows PowerShell redirection cannot garble it.

Transport: `subprocess.run([ENGINE_PATH, "--config-dir", CONFIG_DIR], input=bytes, capture_output=True,
timeout=10, cwd=PROJECT_ROOT)`; on Windows add `creationflags=subprocess.CREATE_NO_WINDOW`. Data only via stdin,
never argv. `backend/engine_client.py` runs `sanitize.assert_engine_safe` on **every** request first.

Limits (mirrored in `backend/settings.py`, checked by a test against `engine/include/moveout/request.hpp`):
request ≤ 5 MB, response ≤ 10 MB, ≤ 20,000 evidence items, strings ≤ 300 characters (code points),
≤ 100 breach classes, `user_states` ≤ 20,000 entries with keys of 1–100 characters.

Exit codes → HTTP:

| Exit | Meaning | HTTP | Message to user |
|---|---|---|---|
| 0 | success | 200 | — |
| 2 | ValidationError (bad request, incl. invalid JSON) | 400 for browser imports (engine's safe message); 500 "Analysis failed (input check)." for live scans | — |
| 3 | ConfigError (bad config file) | 500 | "Engine configuration error — check config/." |
| 1 / timeout / bad or oversized JSON out / missing keys | internal | 500 | "Analysis failed." |
| binary missing | — | 503 | "The analysis engine is not built. Run engine\\build.bat." |
| `PrivacyViolation` (guard) | — | 500 | "Analysis blocked by privacy check." |

On a non-zero exit stdout holds only `{"error": "...", "code": N}`. Log only exit code, duration and byte counts
(request, response, stderr length). Never log stdin, stdout or stderr content.

### Request

```json
{
  "schema_version": 1,
  "today": "YYYY-MM-DD",
  "identifier": { "type": "email|phone", "provider": "gmail|icloud|outlook|yahoo|inboxlv|other|none" },
  "scenario": "phone_change|graduation|leaving_job|closing_email|moving_country",
  "deadline": "YYYY-MM-DD | null",
  "breach_check": "not_checked|checked|unavailable",
  "verification": "email_otp|simulated|none",
  "synthetic": false,
  "source": "live|import|demo",            // optional (Phase 4); derived when absent
  "reports": ["markdown", "html"],         // optional (Phase 4); default ["markdown"]
  "evidence": [
    { "source": "email|sms", "sender": "string", "text": "masked string", "date": "YYYY-MM-DD|null", "has_code": true },
    { "source": "breach", "service_hint": "domain or name", "date": "YYYY-MM-DD|null", "classes": ["..."] }
  ],
  "user_states": {
    "<account_id>": { "status": "pending|in_progress|migrated|closed|unrelated|needs_check",
                      "confirmed_active": false, "confirmed_dependency": false }
  }
}
```

Engine validation (D7): unknown fields are rejected at every level; `identifier.value` is rejected;
email/sms items allow exactly `source, sender, text, date, has_code` (`sender` required; `text`, `date`,
`has_code` optional); breach items allow exactly `source, service_hint, date, classes` (`service_hint` required,
non-empty); breach items are rejected unless `breach_check` is `"checked"`; any run of 4+ ASCII digits in
`sender`, `text` or `service_hint` is rejected; `@` is rejected in `text` and `service_hint`. (The engine still
accepts `@` in `sender`; the Python guard forbids it, so it never arrives.) `user_states` is optional.
Phase 3: `evidence` may be empty (used by `POST /api/plan`); the scenario must fit the identifier type —
`phone_change` only for phone, `graduation`/`leaving_job`/`closing_email` only for email, `moving_country` for
both — otherwise exit 2.
Phase 4: `source` is `live|import|demo` (Python sets it from the analysis kind; absent → `demo` if synthetic, else
`import` for verification `none`, else `live`); `source: demo` ⇔ `synthetic: true`, otherwise exit 2. `reports` holds
unique values from `{"markdown","html"}` (unknown or duplicate → exit 2); absent → `["markdown"]`.

**Sender format produced by `backend/sanitize.py`** (no `@`, no digits):
- service email sender → `"<display name> <domain>"` or `"<domain>"` (`Revolut <no-reply@revolut.com>` →
  `Revolut <revolut.com>`). The engine reads the bracketed value as the domain when it has no `@` and looks
  like a domain. Display names that hold an address, a number or the identifier, or that look like a person's
  name in the mailbox name (`John Smith <john.smith@uni.example>`), are dropped.
- free-mail sender (domain in `config/services.json` → `personal_domains`, `gmx.*` for any TLD) →
  `"person-<8 letters> <domain>"`, the key = letters from `HMAC-SHA256(MOVEOUT_SECRET, lower-cased address)`;
  display name and subject discarded. The engine keys address-free senders by the whole lower-cased sender, so
  different people stay separate streams and count in `summary.ignored_personal`.
- SMS alphanumeric sender ID → kept (trimmed, ≤ 64 characters, digits masked); phone numbers and short codes →
  `number-<8 letters>` (same HMAC). Text of a `number-` sender without a code is discarded (a conversation).
- the user's own address or number → item dropped (self-sent; live scans report the count as `dropped_self_sent`).
- a display-name word that appears anywhere in the domain is a brand, not a person (`Apple <appleid@appleid.com>`
  → `Apple <appleid.com>`; Phase 3 fix).
- reply/forward subjects (`Re:`, `Fwd:`, `AW:` …) → text discarded **and** `has_code` false, in the IMAP path,
  the import re-check and the browser alike (Phase 3 fix found by the 2d regression).

The request never contains the email address, phone number, passwords, OTPs, session tokens or unmasked digits.
Stored evidence is sanitised once, when it arrives; status updates resend the stored items unchanged, so stream
keys and account ids stay stable.

### Response

```json
{
  "schema_version": 1, "today": "YYYY-MM-DD", "scenario": "graduation", "deadline": "YYYY-MM-DD|null",
  "identifier_type": "email", "breach_check": "checked", "verification": "simulated", "synthetic": true,
  "summary": { "total": 6, "by_level": {"critical":1,"high":3,"medium":2,"low":0},
               "by_status": {"pending":5,"in_progress":0,"migrated":1,"closed":0,"unrelated":0,"needs_check":0},
               "resolved": 1, "unresolved_critical": 1, "unresolved_high": 3,
               "days_remaining": "int|null", "progress_pct": 17, "pace_per_week": "int|null",
               "ignored_personal": 1, "ignored_unmatched": 0, "merged_duplicates": 0 },
  "accounts": [ {
      "id": "revolut", "name": "Revolut", "category": "bank", "in_catalog": true,
      "confidence": "potential|breach_history|confirmed_active|confirmed_dependency",
      "confidence_strength": "low|medium|high", "confidence_strength_hundredths": 90,
      "confirmed_active": false, "confirmed_dependency": false,
      "evidence": [ { "source": "email", "count": 1, "first": "YYYY-MM-DD", "last": "YYYY-MM-DD", "has_code": true } ],
      "score": 85, "level": "critical", "status": "pending", "resolved": false,
      "factors": [ { "name": "recovery_dependency", "value": 0.9, "value_hundredths": 90, "weight": 30,
                     "points": 27.0, "points_hundredths": 2700,
                     "explanation": "Login or reset codes were sent to this address: 3 messages, last on 2 Nov 2026." } ],
      "recommendation": "string", "priority_rank": 1, "how": "string", "how_is_generic": true, "url": "string" } ],
  "next_action": "string",
  "identifier_note": "string (phone vs email explanation)",
  "source": "live|import|demo",
  "report_markdown": "string (only if requested; requested by default)",
  "report_html": "string (only if requested)",
  "report_files": { "html": { "mime_type": "text/html; charset=utf-8", "extension": ".html" } },
  "disclaimer": "Heuristic prototype. Discovery may be incomplete. This report does not guarantee that the identifier is safe to abandon."
}
```

Account ids: catalog id; `u:<registrable domain>` for unknown email senders; `u:sms:<alphanumeric sender>` for
unknown SMS senders; `b:<hint>` for breaches of services not in the catalog. Phase 5: a breach of an unknown site whose
hint has a **certain** registrable domain joins an existing `u:<that domain>` account instead (exact match only; counted
once per breach site in `merged_duplicates`); uncertain domains — not a domain, a bare public suffix, a 2-letter country
TLD with a generic second label not in the explicit list (`shop.com.cn`), shared hosting (`*.github.io`) — stay `b:`.
`how` (Phase 5) is the guidance for this identifier type: the catalog's `how_email` or `how_phone` when present, else
generic text naming the service ("Sign in to <Service>, open your account or security settings, change the email
address / phone number, then check …"); `how_is_generic` tells which. It is never empty. Catalog entries may not use the
old `how` key (ConfigError).
`pace_per_week` (and `days_remaining`) are `null` without a deadline (D3).
`merged_duplicates` = for each account, distinct `(source, sender key)` streams minus one, summed — how many
senders were folded into an existing account (catalog aliases, several names on one domain).
Accounts are always returned in `priority_rank` order: unresolved by score (so critical before high), then
resolved. The page never re-sorts.

### HTTP API (Phase 4)

| Endpoint | Auth | Body | Response |
|---|---|---|---|
| `POST /api/inbox` | session (10 / 10 min / IP) | `{app_password, scenario?, deadline?}` | `{analysis_id, scanned, kept, dropped_self_sent, verification, breach_check, analysis}` — no raw headers |
| `GET /api/breaches` | session (20 / 10 min / IP) | — | `{email, breaches, breach_check, analysis_id, analysis}`; 503 with `analysis: null` when the key is missing |
| `POST /api/analyze` | none (20 / 10 min / IP); `synthetic: true` → 400 (Phase 4) | `{identifier_type, identifier?, scenario?, deadline?, synthetic, evidence:[{source, sender, text, date, has_code}]}` | `{analysis_id, owner_secret, dropped_self_sent: null, analysis}` |
| `PUT /api/analysis/{id}/states` | session (live) or `X-Analysis-Secret` (import/demo); 120 / 10 min / IP | `{user_states}` (replaces the map) | `{analysis_id, analysis}`; 404 for unknown, expired or wrong-owner ids |
| `GET /api/analysis/{id}/report?format=markdown\|html` | same owner rules as `…/states`; 30 / 10 min / IP | — | the engine's report as an attachment: `Content-Type` from the engine, `Content-Disposition: attachment; filename="MoveOut-report-YYYY-MM-DD.md\|.html"` (demo: `SYNTHETIC-MoveOut-demo-report-…`), `no-store`; invalid format → 400; re-runs the engine on stored evidence |
| `POST /api/demo/start` | none (30 / 10 min / IP) | `{dataset: "email"\|"phone", scenario?, deadline?}` | `{analysis_id, owner_secret, dataset, dropped_self_sent, analysis}` — kind `demo`, `synthetic: true`, `verification: "none"`, `breach_check: "not_checked"` |
| `POST /api/demo/{id}/breaches` | `X-Analysis-Secret` of a demo analysis (30 / 10 min / IP); any other kind → 404; phone demo → 400 | — | `{breaches, breach_check: "checked", analysis_id, dropped_self_sent, analysis}` from `demo/demo_breaches.json` |
| `PUT /api/analysis/{id}/settings` | same owner rules as `…/states`; 60 / 10 min / IP | `{scenario, deadline}` | `{analysis_id, analysis}` — re-runs the engine on stored evidence, never rescans |
| `POST /api/plan` | none (60 / 10 min / IP) | `{identifier_type, scenario?, deadline?}` | `{scenario, deadline, days_remaining, identifier_note, next_action}` (engine run with empty evidence) |
| `GET /api/config` | none | — | `{dev, breaches, inbox_limit, verification, demo_default, engine: {available, version}}` |

All request bodies use Pydantic models with `extra="forbid"` (including `/api/start` and `/api/verify` since Phase 4). `today` is the server's local date. Default
scenario: `closing_email` (email) / `phone_change` (phone); default deadline `null`. A scenario that does not fit the
identifier type → 400 "The scenario X does not apply to …" (the engine rejects it too). 422 bodies name the field and
rule only and never echo the submitted value. Every account `url` passes `safe_url` (https, a hostname, no
credentials, no quotes, angle brackets, spaces or backslashes) or is replaced by `""`.
`dropped_self_sent` is a server count for live scans and demo analyses (`null` for imports: the browser drops
self-sent items before upload). Python only selects the report format and sets `source`; the engine writes every
word of the report.

Bump `schema_version` for any breaking change and update both sides plus tests in the same commit.

## 8. C++ engine

### Standards

- C++17, namespace `moveout`, headers in `engine/include/moveout/`, sources in `engine/src/`.
- One main class per header; `#pragma once`; no `using namespace std;` in headers.
- Compile clean with `-Wall -Wextra` (MSVC `/W4`). Treat new warnings as bugs.
- Ownership with `std::unique_ptr`; no raw `new`/`delete`.
- Every base class has a `virtual` destructor; every overriding method says `override`.
- Exceptions are used inside the engine; `main()` catches everything and converts to exit codes.
  No exception may escape `main()`.
- No network, no file writes, no reading anything except `config/` and stdin.
- Deterministic: "today" comes from the request, never the system clock.
- Reports (Phase 4): Markdown and HTML carry the same information — title, synthetic banner, sensitive-information
  warning, "This report does not include the address or number being retired.", details table (date, identifier
  type, scenario label, retirement date / days, data source, verification wording, breach check), summary with counts
  line, risk distribution, Needs action (priority order, strongest factor), Resolved, account details appendix (six
  factors, evidence summary, how, site as plain text), method with weights and thresholds **read from the loaded
  config**, limitations and disclaimer. Verification wording: `email_otp` "Inbox access verified by email code"
  (an emailed code shows inbox access, not legal ownership); `simulated` "Simulated verification — ownership not
  proven"; `none` + import "Imported file — ownership not verified"; `none` + demo "Demo — no verification (synthetic
  data)". HTML: one self-contained file, inline `<style>` only, no scripts, links or external resources, every dynamic
  string through `HtmlReport::escape` (also non-ASCII → entities), A4 print layout, repeated footer. Markdown:
  `MarkdownReport::escape` handles `| \` [ ] * _ < >` and newlines.
- Print layout (Phase 5): no `position: fixed/absolute`, no `overflow: hidden`, no `max-height` and no fixed heights on
  content in the report CSS; the only sized element is the empty, decorative risk bar (`min-height`, `aria-hidden`, its
  numbers repeated in the table). Page furniture in `@page` margin boxes (`@bottom-left` "MoveOut · generated <date>",
  `@bottom-right` "Page N of M", `@top-center` synthetic marking only for synthetic reports). Every table has a
  `<colgroup>` whose widths add up to 100 %. Guidance shows "General guidance" when `how_is_generic`. The limitations
  section includes the indirect-identification warning (`report::kIndirect`). `tools/check_print.py` checks the PDF text.

### Classes (must exist; keep docs/uml.md and docs/oop-mapping.md in sync)

| Module | Class | Notes |
|---|---|---|
| core | `Date` | parse ISO, compare (operators overloaded), `daysUntil(const Date&)`; throws `ValidationError` |
| core | `Evidence` (abstract) | `source()`, `date()`, pure virtual `strength()`, `describe()`, `impliesRecoveryDependency()` |
| core | `EmailEvidence`, `SmsEvidence`, `BreachEvidence`, `UserConfirmation` | override the three virtuals |
| core | `Service` | id, name, category, domains, keywords, sensitivity, financial impact |
| core | `ServiceCatalog` | loads `config/services.json`; **overloads** `match(sender)` and `match(sender, text)` |
| core | `Account` | private service + `std::vector<std::unique_ptr<Evidence>>` + status + risk; `addEvidence()`, `setStatus()` validate; `confidence()` derived |
| identity | `Identifier` (abstract) → `EmailIdentifier`, `PhoneIdentifier` | `dependencyExplanation()`, `reassignmentNote()` differ by type |
| risk | `RiskFactor` (abstract) | `evaluate(const Account&, const Context&) const -> FactorResult` |
| risk | `SensitivityFactor`, `RecoveryDependencyFactor`, `FinancialImpactFactor`, `BreachExposureFactor`, `RecencyFactor`, `UncertaintyFactor` | one per factor |
| risk | `RiskConfig` | loads `config/risk_weights.json`; weights must sum to 100, values in [0,1], else `ConfigError` |
| risk | `RiskEngine` | owns `std::vector<std::unique_ptr<RiskFactor>>`; polymorphic loop; returns score, level, factors |
| analysis | `Discovery` | evidence → deduplicated accounts; personal-mail filter |
| analysis | `MigrationPlanner` | priority order; **overloads** `daysRemaining(const Date&, const Date&)` and `daysRemaining(const std::string&, const std::string&)`; weekly pace |
| analysis | `ProgressAnalyzer` | counts, unresolved critical/high, progress % |
| analysis | `RecommendationEngine` | per-account and overall next action, by scenario and identifier type |
| report | `ReportGenerator` (abstract) → `JsonReport`, `MarkdownReport`, `HtmlReport` | pure virtual `generate(const AnalysisResult&)`, `format()`, `fileExtension()`, `mimeType()`; shared wording in `moveout::report` (`report_generator.cpp`) |
| report | `ReportFactory` | `create(format)` → `std::unique_ptr<ReportGenerator>` (throws `ValidationError` for unknown formats), `formats()`; used by `JsonReport::build` and the CLI `--format` |
| app | `Engine` | facade: validate → discover → score → plan → report |
| app | `EngineSession` | RAII; destructor writes one line to stderr: duration + account count (nothing personal) |
| errors | `EngineError : std::runtime_error` → `ValidationError`, `ConfigError` | exit codes 2 and 3 |

### Required OOP evidence (grading)

Classes/objects, encapsulation, inheritance, abstraction, polymorphism, constructors/destructors,
overloading, overriding, exception handling. Each must point to real code in `docs/oop-mapping.md`
as `file:line — class::member — one-sentence explanation`. Update line numbers at the end of Phase 5.

## 9. Risk model (implement exactly; values live in config/risk_weights.json)

Integer arithmetic only (section 2a item 4): values are hundredths 0–100, weights integers summing to 100,
`points_hundredths = weight × value_hundredths`, `score = (Σ points_hundredths + 50) / 100`.
"Weak evidence" and the breach-check state are defined in 2a.

| Factor | Weight | Values (hundredths) | Unknown |
|---|---|---|---|
| recovery_dependency | 30 | user confirmed 100 · codes/reset seen 90 · only newsletters 20 · `user_denied` 0 is reserved and never produced (D1) | 50 |
| sensitivity | 25 | email_cloud, bank, identity 100 · payments 90 · messaging, developer 70 · social 60 · shopping, travel, games_media 40 | 50 (unknown service) |
| financial_impact | 20 | bank, payments 100 · shopping 50 · travel 40 · others 20 | 50 |
| breach_exposure | 10 | breach with passwords 100 · without passwords 60 · checked, none 0 | 30 (`not_checked` or `unavailable`) |
| recency | 10 | last non-breach evidence ≤ 90 days 100 · ≤ 365 days 60 · older 30 | 50 (undated; breach dates are not activity) |
| uncertainty | 5 | 100 if not in catalog or every non-breach stream is weak (< 50) · else 0 · breach-only catalog accounts 0 | — |

Levels: critical ≥ 70, high 50–69, medium 30–49, low < 30.
**Migration status never changes the score (D1)**; it changes only `status`, `resolved`, ranks, progress and pace.
migrated/closed/unrelated count as resolved. Every factor returns a one-sentence explanation.
Factor points must sum to the score ±1.
Explanations describe the evidence, not a conclusion ("Login or reset codes were sent to this address: 3 messages,
last on 2 Nov 2026.", "The latest message was on …, within the last 90 days.", "Checked: a breach of this service
in 2019 exposed passwords."). "confirm(ed)" appears only where the user set a toggle.
Why unknown services often land in **high** (no weight change): an unknown sender with one recent welcome mail has
recovery 50 (unknown), sensitivity 50, financial 50 (unknown service), breach 30 (not checked), recency 100,
uncertainty 100 → 50·30 + 50·25 + 50·20 + 30·10 + 100·10 + 100·5 = 5550 → 56, high. Undated → 51 (high); last mail
over a year ago → 49 (medium); a code mail → 68 (high). Unknown is scored as "could matter", by design.

**Golden test fixtures (pass in C++ and through `POST /api/analyze` in Python):**

| Case | Values (rec, sens, fin, breach, recency, unc) | Score / level |
|---|---|---|
| Revolut, code email last week, no breach check | 90, 100, 100, 30, 100, 0 | 85 critical |
| Unknown "NovaPay", one code SMS | 90, 50, 50, 30, 100, 100 | 68 high |
| Spotify, one welcome email 2 years ago | 50, 40, 20, 30, 30, 0 | 35 medium |

Document in `docs/risk-model.md` and the UI: "Heuristic prototype, not a validated risk model."

## 10. Account model and discovery rules

Two independent fields:
- **Confidence** (engine-derived): `confirmed_dependency` if the user confirmed it; else `confirmed_active`
  if the user confirmed it; else `breach_history` if only breach evidence; else `potential`.
  `confidence_strength` uses correlated streams, never one item per email (section 2a item 8).
- **Migration status** (user-set): pending, in_progress, migrated, closed, unrelated, needs_check.

Discovery (as implemented, approved changes D5/D6):
1. Email is matched on the **sender only**, never the subject, in this order: (a) a catalog domain (exact or
   subdomain); (b) a sender on a personal free-mail domain is never matched — its display name is not trusted;
   (c) `exact_names` from `config/services.json`: the whole normalised display name must equal the name
   (ambiguous names such as Signal, Wise, Bolt, SEB, Steam, Uber, Booking, Discord, Telegram, DPD, Outlook,
   Apple); (d) distinctive keywords as whole words. SMS: the sender ID by exact name or keyword; the SMS text by
   distinctive keywords only (ambiguous names are never searched in text).
2. Deduplicate by catalog id; unknown senders by registrable domain (email; handle `co.uk`, `com.au`, etc.)
   or normalised alphanumeric sender (SMS); unknown-site breaches join `u:<domain>` on a certain exact registrable-domain
   match (Phase 5, see section 7). The domain is read from `x@domain` or, for sanitised senders, from an
   address-free `<domain>`. Brand families are merged only through curated catalog `domains` (Phase 3: Apple =
   apple.com, id.apple.com, email.apple.com, appleid.com, insideicloud.icloud.com) — never by fuzzy name similarity.
   No domain may appear in two catalog entries, and no catalog domain may be a `personal_domains` entry:
   `icloud.com` is deliberately **not** an Apple domain, because catalog domains are checked first and every friend
   writing from an iCloud address would become an "Apple" account. Merges are counted in `summary.merged_duplicates`.
3. **Personal-mail filter:** senders on free-mail domains (`personal_domains`: gmail.com, googlemail.com,
   icloud.com, me.com, mac.com, outlook.com, hotmail.com, live.com, msn.com, yahoo.com, inbox.lv, proton.me,
   protonmail.com, gmx.*) are people and never become accounts; they count in `summary.ignored_personal`.
   Unknown non-free-mail senders count only with account signals in the subject (code, verify, confirm, password,
   reset, security, sign in, login, welcome, account); otherwise they count in `summary.ignored_unmatched`.
4. SMS evidence needs a code (`has_code`: a code keyword and a 4–8 digit code before masking; a bare year such as
   2026 is not a code) or a catalog match.
5. Keep first and last evidence dates and counts per source.
6. Streams are keyed by `(source, sender key)`: the address for `x@domain` senders, otherwise the whole
   lower-cased sanitised sender (`person-…`, `number-…`, `Name <domain>`), so different people stay apart.

## 11. Security and privacy rules (MUST)

- **OTP:** 6 digits, HMAC-SHA256 hash in memory only, 10-minute expiry, single use, burned after 5 wrong tries.
- **Rate limits:** 1 code / 30 s and 3 / 10 min per address; per IP per 10 min: start 10, verify 30, analyze 20,
  inbox 10 (plus 3 / 5 min per address), breaches 20 (plus 5 / 5 min per address), plan 60, settings 60, states 120
  (`settings.RATE_LIMITS`).
- **Sessions:** 32-byte random token, 30-minute expiry, kept in browser memory (not localStorage).
- **Scan binding:** `/api/inbox` and `/api/breaches` use the session's address only. Never accept an address from the request.
- **Ownership ≠ mailbox access:** show two separate badges; the app password is used for one IMAP login
  and discarded; never stored, logged or returned.
- **IMAP allowlist (no other hosts):** gmail.com, googlemail.com → imap.gmail.com · icloud.com, me.com,
  mac.com → imap.mail.me.com · outlook.com, hotmail.com, live.com, msn.com → outlook.office365.com ·
  yahoo.com → imap.mail.yahoo.com · inbox.lv → mail.inbox.lv. Other domains: explain that the provider
  is not supported. (Outlook.com may no longer accept app passwords over IMAP; say so in the UI and docs
  instead of promising it works.)
- **Dev mode:** when `SMTP_HOST` is empty, print `[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for
  s***@icloud.com: 123456` (localhost only); the page shows the amber "Simulated verification — ownership not proven
  (development mode)" badge and the simulated hint under the email field (section 12). Never print codes when SMTP is
  configured.
- **Logging:** no request bodies, addresses, phone numbers, codes, passwords, subjects, engine I/O or API keys.
  Errors are logged as type name + safe text. Uvicorn access log (method, path, status) is acceptable.
- **Never persist:** mailbox credentials, OTPs, raw inbox content, identifiers, API keys. No files written
  except `build/`. Browser `localStorage` holds only a random salt (`moveout:v2:salt`) and statuses + the two toggles
  under `moveout:v2:<SHA-256(salt | identifier type | normalised identifier)>` (Web Crypto; the page refuses to
  run without `crypto.subtle`, no weak fallback); demo progress under `moveout:demo:`. Imports without an identifier
  are not persisted and the page says so. "Forget saved progress for this identifier" removes the entry. **Hashing is
  not encryption and does not guarantee anonymity:** anyone with the browser profile can test a guessed address
  against the salted hash. Changing the identifier or its type clears the current analysis, so evidence and
  statuses of two identifiers never mix.
- **Remaining personal text (documented, accepted):** masking reduces but does not remove personal text. Names inside
  service subjects ("Anna, your order…") can remain; the person-name heuristic for display names is a heuristic
  (it can keep a person's name or drop a brand); subjects of unknown non-free-mail senders are kept because they
  carry the account signal. MoveOut never claims complete anonymisation.
- **Browser hardening:** CSP `default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self'
  data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'`, plus `nosniff`,
  `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY` on every response and `Cache-Control: no-store` on `/api/`.
  No inline script or `on*=` handlers; JS in `static/app.js` served by StaticFiles; values rendered with
  `textContent` only (no HTML-string APIs); links only through `safeHref` (https) with `rel="noopener noreferrer"`.
  No Google Fonts or other external origins.
- **Startup warnings:** "MOVEOUT_SECRET not set: anonymous sender keys reset on restart" when the secret is not in
  the environment; a warning when development mode runs with a non-loopback `--host`.
- **Validation:** Pydantic models with max lengths; enums for scenario/status/type; ISO dates; the engine validates again.
- **Engine boundary:** `sanitize.py` removes addresses/numbers, masks every digit run in free text, truncates
  strings, enforces limits. A test asserts the free-text fields of the engine stdin contain neither the user's
  identifier nor any run of 4+ digits; ISO `date` fields are checked by format instead (2a item 6).
- **Secrets:** `.env` only; `.gitignore` covers `.env`, `.venv/`, `build/`, `__pycache__/`, `*.exe`, `exports/`.

## 12. Frontend requirements

Keep the yellow/black/white identity. Fonts: "Hanken Grotesk" only if installed locally, then system fonts; nothing
is downloaded, so the page renders offline.
Phase 4 CSP: `style-src 'self'` (no `'unsafe-inline'`; section 11 now quotes the same string). Served
pages therefore contain no `style=` attributes or `<style>` blocks; dynamic widths are set through the CSSOM
(`element.style.width`), which CSP allows. Downloaded HTML reports are files, not served pages, and keep inline style.

- Controls in this order: identifier type, identifier, scenario (only those that fit the type; defaults
  closing_email / phone_change), date. The countdown works before a scan (`POST /api/plan`) and after it
  (`PUT …/settings`), debounced 300 ms; "Deadline passed N days ago" for negative values, nothing without a date.
  No date arithmetic in JavaScript.
- Scenario phrases (engine): graduation "your university address", leaving_job "your work address", closing_email
  "this email address", moving_country "this address"/"this number", phone_change "your old number". "university"
  never appears outside graduation.
- Wording: phone → "Carriers may give a disconnected number to a new customer after a period that varies
  by country and carrier." Email → "Some providers and institutions delete addresses; some may later
  reissue them. Either way, password resets sent there stop reaching you." Never state a fixed 45 days.
- Provider-specific app-password help (show only the one matching the address):
  Gmail (Google Account → Security → 2-Step Verification → App passwords),
  iCloud (account.apple.com → Sign-In and Security → App-Specific Passwords),
  Yahoo (Account security → Generate app password), Outlook (may fail; never promised), inbox.lv (enable IMAP in
  settings). Phone: numbers cannot be scanned; use the SMS (.xml) import.
- Dashboard: total potential accounts, risk distribution, days remaining, progress %, unresolved critical,
  next action. Per account: score + level, expandable factor breakdown, confidence + strength, evidence
  sources with dates and counts, recommendation, status dropdown (6 values), confirm-active and
  confirm-dependency toggles.
- Layout top to bottom: header (pill "Analysed on this computer · only your migration progress is saved, in this
  browser"), setup bar with yellow countdown, action panel with breach badge (Not run / No breaches found / N breaches
  found / Unavailable), summary cards, stacked risk bar + legend, next-action callout, account list (chips All,
  Critical, High, Medium, Low, Unresolved, Resolved; search; "Needs action" then "Resolved" sections in engine order),
  footer (disclaimer, counts line `ignored_personal`, `ignored_unmatched`, `dropped_self_sent`, `merged_duplicates`,
  "Heuristic prototype — not a validated risk model.").
- Total line: "N potential accounts found — based on the messages scanned; some accounts may be missing."
  Confidence labels: Possible account / Seen in a data breach / You confirmed you use it / You confirmed it relies on
  this address, each with a one-line meaning.
- Badges: green "Inbox access verified (email code)" (Phase 4: never "ownership verified") or amber "Simulated
  verification — ownership not proven (development mode)"; after a scan "Mailbox access: used once for this scan, not
  stored"; in demo mode a neutral "Demo — no verification".
- Verification hint under the email field, chosen from `/api/config` → `verification`: simulated "Development mode:
  no email is sent. The 6-digit code is printed in the server terminal on this computer. This simulates verification
  and does not prove that you own the address."; email_otp "We email a 6-digit code to this address. Entering it shows
  that you can read its inbox. Results appear only in this browser session."
- Confidence label "You confirmed it relies on this number" for phones (reports use the same wording).
- "Synthetic demo data" banner whenever demo data is shown; real and demo results are never mixed. Phase 5: the demo
  banner's wrapper (`.sticky-top`) sits directly under `<body>`, outside `<header>`, so it stays on screen while scrolling.
- Guidance (Phase 5): the account card shows "How:" with the engine's `how` and a "General guidance" label when
  `how_is_generic` is true. The footer carries the academic title.
- "Download report" under the summary: "HTML (print to PDF)" and "Markdown", disabled until an analysis exists;
  `fetch` with the owner header (session for live, `X-Analysis-Secret` otherwise) → `Blob` → object URL →
  `<a download>`; never a token or secret in a URL. Hint: "Open the HTML file in your browser and choose Print → Save
  as PDF." No guarantee of safety.
- Status and toggle changes call `PUT /api/analysis/{id}/states` with the **complete** map (it replaces); the engine
  recomputes plan and progress on stored evidence. Scenario/date changes call `PUT …/settings`.

## 13. Offline demo mode

- Datasets (one source of truth, server side, committed): `demo/demo_inbox.json` (120 email headers for the invented
  person Alex Demo, `alex.demo@example.org`), `demo/demo_sms.json` (43 texts; the former page `SAMPLE` moved here),
  `demo/demo_breaches.json` (3 HIBP-shaped records of catalog services, one with passwords), `demo/demo_request.json`
  (valid engine request, fixed `today`, for the CLI), `demo/README.md`. Records carry `days_ago`; dates are
  `today − days_ago` at load time. Codes are realistic digits and are masked by the normal sanitiser.
- `POST /api/demo/start` loads a dataset and runs it through the same sanitiser functions (`sanitize_email_header`,
  `sanitize_import_item`, `sanitize_breach`) and the same engine path as real data; `POST /api/demo/{id}/breaches`
  adds the synthetic breaches (email demo only). `backend/demo.py` reads only `demo/`.
- **Separation (enforced and tested):** `/api/analyze` rejects `synthetic: true`; demo endpoints accept no client
  evidence and never use the session, IMAP or HIBP; demo and real analyses never share evidence, owners or storage keys
  (`moveout:demo:<dataset>` vs `moveout:v2:<hash>`); demo responses, reports (`source: demo`, banner) and filenames
  (`SYNTHETIC-…`) always carry the synthetic marking.
- Page: "Try the demo (synthetic data)" with a dataset choice (Email inbox / Phone SMS); in demo mode a striped banner
  "DEMO MODE — synthetic data, not a real scan" with "Exit demo", verification, live-scan and import controls hidden,
  "Check breaches (synthetic)", badge "Demo — no verification". Exit keeps demo progress in its own namespace.
- `MOVEOUT_DEMO=1` (environment or `.env`) → `/api/config` `demo_default: true` → the page opens the email demo.
  `tools\start_demo.ps1` sets it, binds to 127.0.0.1 and starts uvicorn. No network, SMTP, IMAP, HIBP or AI needed.
- Levels: the email demo shows Critical, High and Medium; after "Check breaches (synthetic)" all four levels including
  Low (the risk rules make Low impossible while breach history is unknown: minimum 31). Expected totals are pinned
  in `tests/test_demo.py` (fixed `today`).

## 14. AI integration (optional, Phase 6 only)

- `backend/ai_assist.py`, endpoint `/api/explain`, enabled only if `AI_API_KEY` is set and the user clicks an opt-in button.
- Payload allowed: catalog service names, categories, factor names/values/points, levels, statuses, scenario, identifier type.
- Payload forbidden: addresses, phone numbers, subjects, sender strings of unknown services, codes, dates finer than month, passwords, tokens.
- The AI explains and suggests; it never changes scores, levels or statuses. Suggestions for unknown
  services are shown as "AI suggestion" and need user confirmation.
- Without a key the button shows the engine's rule-based explanation. The app must be fully usable without AI.
- Test: assert the outgoing payload has no `@`, no 4+ digit runs and no non-catalog sender names.

## 15. Testing (required)

C++ (`engine/tests/`, small self-written runner, no downloads; `moveout_tests` returns non-zero on failure):
- Date parsing/compare/invalid input; catalog matching and both `match` overloads; dedup; personal-mail filter;
  each risk factor; weights validation (`ConfigError`); the three golden fixtures; level thresholds;
  planner ordering and both `daysRemaining` overloads; progress counts; exceptions → exit codes.

Python (`tests/`, pytest + FastAPI TestClient; mock SMTP, IMAP and HIBP; use the real engine binary):
- `test_security.py`: all v0.1 checks (unverified scan refused, invalid email, resend limit, wrong code count,
  other-address code, reuse, forged token, 5-try burn, expiry) + session binding + IMAP allowlist + no secrets in captured logs.
- `test_engine_integration.py`: happy path, exit 2 → 400, exit 3 → 500, missing binary → 503, timeout, oversized input, schema check.
- `test_discovery.py`: dedup across email + SMS + breach; personal mail ignored; subject-only matches ignored.
- `test_scoring.py`: golden fixtures through the API; points sum to score; weight change via temp config dir.
- `test_migration.py`: statuses, per-identifier separation, progress, unresolved critical, report has no guarantee wording;
  a status update re-uses stored evidence (no second scan call); expired analyses return 404/410.
- `test_isolation.py`: demo analyses never mix with live or import analyses; simulated vs real verification
  is visible in API responses and reports; simulated mode refused when SMTP is configured or the client is not localhost;
  breach states not_checked / checked-none / found / unavailable give different factor values and explanations;
  repeated emails from one sender never raise confidence above the stream cap.
- `test_invalid_input.py`: wrong types, huge strings, bad dates, unknown enums, empty evidence → 4xx, never 500.

Reporting results: run `build\moveout_tests.exe` and `python -m pytest -q`, copy the final summary lines
verbatim into the chat and into `README.md` → "Test results" with the date. Never round up, never omit failures.

## 16. Documentation deliverables

README.md (overview, features, screenshots placeholder, Windows install, C++ build, run, demo mode,
live mode, test results, limitations, roadmap, license) · docs/architecture.md (Mermaid flowchart) ·
docs/uml.md (Mermaid classDiagram matching the code) · docs/oop-mapping.md · docs/risk-model.md ·
docs/security.md · docs/windows-setup.md · docs/roadmap.md · .env.example · .gitignore.

Known limitations to state: heuristic risk model; discovery incomplete; iCloud IMAP reads the inbox only
(no All Mail); app passwords grant broad access (OAuth planned); breach check needs a paid HIBP key;
SMS export is Android-only; Outlook app-password support uncertain; local single-user prototype.

## 17. Phases (time budget ≈ 4 h 45 min)

| Phase | Time | Goal |
|---|---|---|
| 0 | 15 min | Git safety net, toolchain check, folders, v0.1 runs from `backend/` |
| 1 | 90 min | C++ engine + unit tests + build scripts |
| 2 | 45 min | Python bridge, `/api/analyze`, live scan via engine, integration tests |
| 3 | 50 min | Security fixes, account model, scenarios, provider help, dashboard wiring |
| 4 | 30 min | Report + offline demo mode |
| 5 | 30 min | Docs, UML, OOP mapping, full test run, tag v0.2 |
| 6 | 25 min | Optional AI (also the buffer) |

If a phase runs 15+ minutes over, cut scope inside it, never its tests. Cut order: Phase 6 → printable HTML
report (keep Markdown) → scenario-specific wording (keep phone/email wording).

Acceptance checklists are in the plan document; each phase ends with: build passes, its tests pass (run, not assumed),
v0.1 security tests still pass, commit made.

## 18. Definition of done (v0.2)

- [ ] `engine\build.bat` builds both binaries with no warnings
- [ ] `build\moveout_tests.exe` passes (output pasted)
- [ ] `python -m pytest -q` passes (output pasted)
- [ ] Offline demo runs end to end with networking off
- [ ] Live iCloud scan still works (manual check by the user)
- [ ] No secrets or identifiers in logs during a full demo run
- [ ] README, docs and OOP mapping match the code
- [ ] Git tags `v0.1` and `v0.2` exist

## 19. Do not

- Do not delete or rewrite working v0.1 behaviour without an equivalent replacement and tests.
- Do not add frameworks (React, databases, ORMs, Docker) — out of scope.
- Do not call any network service from the engine or the browser.
- Do not send identifiers or raw content to the AI or the engine.
- Do not print, log or store OTPs (except the labelled dev-mode line), passwords or API keys.
- Do not accept arbitrary IMAP hosts.
- Do not write "all accounts found", "safe to abandon", "guaranteed", or present synthetic data as real.
- Do not mark a checklist item done unless it was verified.
