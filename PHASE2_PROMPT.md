# MoveOut v0.2 — Phase 2 implementation prompt for Claude Code

Revision 2 — aligned with the Phase 1 implementation report (commit `fb17890`, approved changes D1–D8).
Paste everything below the line into Claude Code, started in the project root.

---

You are implementing **Phase 2 only** of MoveOut v0.2: connecting the Python server to the C++ engine.
Read `CLAUDE.md` first (sections **2, 2a, 7, 11 and 15** matter most). The deadline is tight: build only what
this prompt lists, keep it simple, and never trade away security or tests for speed.

## Context

- Phase 1 is complete and verified on this Windows laptop at commit `fb17890`: C++ 73 tests / 842 checks /
  0 failures; pytest 15 passed with 1 warning (a Starlette deprecation from FastAPI's `TestClient`, present
  before Phase 1); golden fixtures 85 / 68 / 35; 5,001 items in 28 ms; the static `.exe` runs with only the
  Windows system folders on PATH.
- The live iCloud scan works (988 emails → 53 potential accounts in v0.1). **It must still work at the end of
  this phase.** The IMAP code in `fetch_headers` (login, folder selection, header-only fetch) must not change
  behaviour.
- The C++ engine makes every security decision. **There is no JavaScript or Python fallback.** If the engine is
  missing or fails, the API returns an error.
- **The engine at `fb17890` is the source of truth for the contract.** Where this prompt and the engine
  disagree, follow the engine and report the difference.

### Approved Phase 1 changes you must respect

| # | Change | What it means for Phase 2 |
|---|---|---|
| D1 | Migration status never changes the score; `user_denied` is reserved and never produced | Status updates change progress, ranks and resolved counts only. Tests must assert the score stays equal. |
| D2 | Extra response fields (see "Engine response" below) | Validate and use them; do not strip them. |
| D3 | `pace_per_week` is `null` without a deadline (and `days_remaining` may be `null`) | Python and the page must handle `null`. |
| D4 | Disclaimer: "Heuristic prototype. Discovery may be incomplete. This report does not guarantee that the identifier is safe to abandon." | Show `analysis.disclaimer` as given. |
| D5 | Stricter matching: catalog domain → free-mail senders never matched → `exact_names` → distinctive keywords; ambiguous names never searched in SMS text | Keep sender **domains** and SMS sender IDs intact through sanitisation; display names of free-mail senders carry no value. |
| D6 | Free-mail senders never become catalog accounts; they count in `summary.ignored_personal` | Reduce free-mail senders to an opaque stream key + domain (see sanitisation). |
| D7 | Strict input boundary: unknown fields rejected at every level; `identifier.value` rejected; **any `@` in `sender` or `service_hint` rejected; any run of 4+ digits in free text (`sender`, `text`, `service_hint`) rejected**; breach evidence rejected unless `breach_check` is `"checked"` | The sanitiser must produce exactly the allowed keys, no `@` in sender/service_hint, no 4+ digit runs anywhere in free text, and breach items only when the check ran. |
| D8 | `services.json` has `exact_names` | No Python impact; do not edit `config/` in this phase. |

## Step 0 — Before writing code

1. `git status` must be clean and `git log -1` must show `fb17890`. If not, stop and show me.
2. Build and run what exists, and show the summary lines: `engine\build.bat`, `build\moveout_tests.exe`,
   `python -m pytest -q`. The 1 pytest warning is known (Starlette deprecation in `TestClient`); leave it unless
   the fix is a one-line change in our test setup.
3. Read `engine/src/request.cpp`, `engine/src/discovery.cpp`, `engine/src/account.cpp` and
   `engine/src/text_util.cpp`, then write down, in your plan:
   - the exact allowed keys and required/optional status for an email/SMS evidence item and a breach item
     (for example whether `has_code` and `date` are required);
   - **which sender formats the engine accepts and how it extracts the domain** from an email sender without
     an `@` (for example `Revolut <revolut.com>`), and confirm it with a one-off run of the engine;
   - **how the engine builds the stream key** from `(source, sender)`, so that two different free-mail people
     stay in separate streams after sanitisation;
   - how digits and email addresses are detected in `text` (rule at `request.cpp` lines ~60–66).
4. If a required behaviour cannot be met without changing the engine, stop and tell me before changing it.

## Scope

### In scope

1. `backend/settings.py` — configuration in one place.
2. `backend/sanitize.py` — the privacy boundary, matched to the engine's validator.
3. `backend/engine_client.py` — subprocess bridge, errors and timeouts.
4. `backend/analysis_store.py` — sanitised evidence in session memory.
5. Server changes: `/api/inbox`, `/api/breaches`, new `/api/analyze`, new `PUT /api/analysis/{id}/states`,
   `/api/config` engine status, session `verification` field, IMAP allowlist, masked dev-mode log line.
6. **Minimal** frontend changes in `static/index.html` so the page shows engine results. Removing the JavaScript
   classifier is pulled forward from Phase 3 on purpose: once raw headers stop reaching the browser, the old
   classifier cannot run, and keeping it would be a fallback.
7. Tests listed below, and `CLAUDE.md` updates (sections 3, 7, 9 and 10 only) to match the real contract and D1–D8.

### Out of scope (later phases — do not build)

New dashboard design, scenario selector UI, provider-specific help, six-value status dropdowns, confirm toggles,
report download, offline demo mode, demo endpoints, AI, `config/` edits. Do not modify `engine/` except to fix a
real bug; if you do, add a C++ test for it and report it.

## 1. `backend/settings.py`

- Move the `.env` loader and settings out of `server.py` here, unchanged in behaviour.
- `PROJECT_ROOT`; `ENGINE_PATH` (env `MOVEOUT_ENGINE`, default `build/moveout_engine.exe` on Windows,
  `build/moveout_engine` elsewhere); `CONFIG_DIR` (default `config/`); `ENGINE_TIMEOUT_S` (default 10);
  `MAX_REQUEST_BYTES` 5 MB; `MAX_RESPONSE_BYTES` 10 MB; `MAX_EVIDENCE_ITEMS` 20,000; `MAX_TEXT` 300;
  `MAX_CLASSES` 100. These mirror `RequestParser` limits; a test reads `engine/include/moveout/request.hpp`
  and fails if the numbers drift apart.
- Paths are resolved from `PROJECT_ROOT`, never from the current working directory.

## 2. `backend/sanitize.py` — nothing personal crosses this line

Pure functions, no I/O, fully unit-tested. `build_engine_request(...)` is the only function that builds engine
requests. Its output must always pass the engine's validator (D7); a dedicated test proves this.

**Detection (before masking):**
- `has_code_sms(text)`: True if the text has a code keyword (code, kods, kodu, код, verif, OTP, PIN, parol,
  password, login, log in, sign in, apstiprin) **and** a 4–8 digit code (also `123-456`, `123 456`). Same rule as v0.1.
- `has_code_email(subject)`: True if the subject contains code, verification code, one-time, OTP, password,
  reset, security code or sign-in code, or a 4–8 digit run.

**Free text (`text`):**
- `scrub_text(text, identifier=None)`: replace the user's identifier (case-insensitive; for email also its local
  part on its own; for phone the national number with or without spaces, `+` or country code) with `[you]`;
  replace any other email address with `[address]` and any phone-like sequence with `[number]`; replace every
  remaining `@` with ` at `; mask every digit with `•`; collapse whitespace; truncate to `MAX_TEXT` characters.

**Email sender (`sender`) — must contain no `@` and no digits:**
- `sanitize_email_sender(raw_from, identifier, key_secret)` returns one of:
  1. `None` — the sender is the user's own address (mail you sent yourself is not a service); the item is dropped.
  2. **Service-like sender** (domain not in the free-mail list): `"<display name> <domain>"`, e.g.
     `Revolut <no-reply@revolut.com>` → `Revolut <revolut.com>`. The local part is always removed. The display
     name is scrubbed like text; if it contains an address, the identifier or nothing useful, it is dropped and the
     result is `"<domain>"` in whatever form the engine accepts (confirmed in Step 0).
  3. **Free-mail sender** (domain in the same free-mail list as `config/services.json` → `personal_domains`,
     loaded once at start-up, `gmx.*` handled): `"<stream key> <domain>"`, e.g. `Anna <anna@gmail.com>` →
     `person-kxqzvbtm <gmail.com>`. The stream key is `person-` + 8 letters made from
     `HMAC-SHA256(key_secret, lowercased address)`: `"".join(chr(97 + b % 26) for b in digest[:8])`
     (letters only, so it contains no digits).
     The display name is discarded. Different people → different keys → separate streams; the address cannot be
     recovered from the key. `key_secret` is the server's in-memory `MOVEOUT_SECRET`.
- Digits in the domain are masked with `•` (rare; matching may then miss the service, which is acceptable and
  conservative).

**SMS sender (`sender`):**
- `sanitize_sms_sender(raw, identifier, key_secret)`: alphanumeric sender IDs containing at least one letter are
  kept exactly as given (trimmed, ≤ 64 characters) so `exact_names` matching works, with any digits masked.
  Senders made only of digits, `+`, spaces or dashes (phone numbers and short codes) become `number-<8 letters>`
  from the same letters-only HMAC, so different numbers stay separate and no digits reach the engine.
  If the sender is the user's own number, return `None` and drop the item.

**Breach items:**
- `sanitize_breach(record)`: `service_hint` = the HIBP `Domain` if present, otherwise `Name`; scrubbed, no `@`,
  digits masked. `classes` = the HIBP `DataClasses`, each string ≤ `MAX_TEXT`, at most `MAX_CLASSES` entries.
  `date` = `BreachDate` normalised.

**Dates:**
- `normalise_date(value)`: ISO `YYYY-MM-DD` or `None`. Accepts ISO datetimes and RFC 2822 dates.

**Request builder:**
- `provider_for(identifier_type, address)`: gmail.com/googlemail.com → `gmail`; icloud.com/me.com/mac.com →
  `icloud`; outlook.com/hotmail.com/live.com/msn.com → `outlook`; yahoo.com → `yahoo`; inbox.lv → `inboxlv`;
  other email → `other`; phone or unknown → `none`.
- `build_engine_request(*, today, identifier_type, provider, scenario, deadline, breach_check, verification,
  synthetic, evidence, user_states, identifier=None, key_secret)`: sanitises every evidence item, drops items that
  became `None`, includes breach items **only** when `breach_check == "checked"`, caps evidence at
  `MAX_EVIDENCE_ITEMS`, and emits **exactly** the keys the engine allows (no extras, ever). It never includes the
  identifier, passwords, OTPs, tokens, session data or raw text. `has_code` is computed before masking.
  `user_states` is passed through only with the allowed keys (`status`, `confirmed_active`, `confirmed_dependency`).

**Guard:**
- `assert_engine_safe(request, identifier=None)`: called by `engine_client` on **every** request, not only in
  tests. Raises `PrivacyViolation` if: any `sender` or `service_hint` contains `@`; any free-text field contains a
  run of 4+ digits, the identifier or its local part; `identifier` contains `value`; any unexpected key is present.
  `date`, `today` and `deadline` are checked by ISO format instead, so dates are never mistaken for codes
  (clarification 6).

## 3. `backend/engine_client.py`

```python
class EngineUnavailable(Exception)   # binary missing or not executable      -> HTTP 503
class EngineInputError(Exception)    # exit 2                                 -> HTTP 400 (engine's safe message)
class EngineFailure(Exception)       # exit 1, 3, timeout, bad/oversized JSON -> HTTP 500 (generic message)

class EngineClient:
    def __init__(self, command: list[str] | None = None, config_dir: Path = ..., timeout_s: float = ...): ...
    def version(self) -> str | None: ...                 # runs --version, cached; None if unavailable
    def analyse(self, request: dict, identifier: str | None = None) -> dict: ...
```

- `command` defaults to `[ENGINE_PATH]`; tests may pass `[sys.executable, "fake_engine.py"]`.
- `analyse` calls `assert_engine_safe`, serialises with `json.dumps(..., ensure_ascii=False)`, refuses requests
  over `MAX_REQUEST_BYTES`, then runs `subprocess.run(command + ["--config-dir", str(config_dir)],
  input=payload_bytes, capture_output=True, timeout=timeout_s, cwd=PROJECT_ROOT, check=False)`, adding
  `creationflags=subprocess.CREATE_NO_WINDOW` on Windows. **Data goes through stdin only, never argv.**
- **Exit 0:** parse stdout as UTF-8 (≤ `MAX_RESPONSE_BYTES`); require `schema_version == 1` and every top-level key
  of the real response: `schema_version, today, scenario, deadline, identifier_type, breach_check, verification,
  synthetic, summary, accounts, next_action, identifier_note, report_markdown, disclaimer`; return the dict.
- **Non-zero exit:** stdout holds only `{"error": "...", "code": N}`. Exit 2 → `EngineInputError(error)`;
  exit 3 → `EngineFailure("Engine configuration error — check config/.")`; anything else, `TimeoutExpired`,
  invalid JSON or an oversized response → `EngineFailure("Analysis failed.")`.
  `FileNotFoundError` / `PermissionError` → `EngineUnavailable("The analysis engine is not built. Run engine\\build.bat.")`.
- An exit-2 response during a live scan means the sanitiser and the engine disagree. Log it as
  `engine rejected sanitised request` (no content) and return HTTP 500 "Analysis failed (input check)." instead
  of passing the engine's message to the browser, because it may describe the user's data.
  For `/api/analyze` (browser imports), return the engine's message with HTTP 400.
- Logging: one line per call with exit code, duration in ms, request and response sizes in bytes. The engine's
  stderr summary line (`moveout_engine: N accounts in M ms`) is non-sensitive, but **do not log stderr content
  anyway**; log only its length. Never log stdin or stdout.

## 4. `backend/analysis_store.py` — clarification 7

In-memory only, thread-safe (`threading.Lock`), nothing written to disk.

```python
@dataclass
class Analysis:
    id: str; owner: str; kind: str          # "live" | "import" | "demo"
    synthetic: bool; verification: str      # "email_otp" | "simulated" | "none"
    identifier_type: str; provider: str; scenario: str; deadline: str | None
    breach_check: str                       # "not_checked" | "checked" | "unavailable"
    email_evidence: list[dict]              # sanitised engine items only
    breach_evidence: list[dict]             # sanitised engine items only
    user_states: dict; expires: float
```

- `create(...)` returns the analysis; ids are `secrets.token_urlsafe(16)`.
- **Owners:** a live analysis is owned by the session token (one live analysis per session, shared by the inbox
  scan and the breach check). Import and demo analyses get a random `owner_secret` returned once to the browser.
- `get(id, owner)` returns `None` for unknown, expired **or wrong-owner** ids (the API answers 404 for all three).
- Expiry: 30 minutes, sliding on every successful `get`; live analyses also end when their session ends.
- Limits: at most 3 analyses per owner (oldest replaced) and 200 in total (oldest evicted).
- `kind` and `synthetic` never change; evidence is never copied between a synthetic and a real analysis
  (clarification 9).
- A new inbox scan replaces `email_evidence`; a new breach check replaces `breach_evidence` and `breach_check`.
  `user_states` are kept across both.

## 5. Server changes (`backend/server.py`)

Keep `/api/start` and `/api/verify` behaviour, rate limits and messages exactly as they are, except:

- Sessions store `verification`: `"email_otp"` when SMTP is configured, `"simulated"` in dev mode. In dev mode
  `/api/start` is only accepted from `127.0.0.1` / `::1`; other clients get HTTP 403. `/api/verify` returns
  `verification` in its response. Put the check in `is_local_client(request)`. `TestClient` reports its host as
  `testclient`, so make the fixtures connect as `127.0.0.1` (`TestClient(app, client=("127.0.0.1", 50000))` if
  supported, otherwise monkeypatch `is_local_client` in `conftest.py`); keep one test proving a non-local client
  gets 403.
- Dev-mode terminal line becomes
  `[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for s***@icloud.com: 123456`
  (first character of the local part, then `***`). No other log line may contain an address or a code.
- **IMAP allowlist:** remove `imap_host` from `InboxBody`. Only the domains in `CLAUDE.md` section 11 are accepted;
  anything else → HTTP 400 "This email provider is not supported yet." Request models use
  `model_config = ConfigDict(extra="forbid")`.

| Endpoint | Auth | Body | Behaviour | Response |
|---|---|---|---|---|
| `POST /api/inbox` | session | `{app_password, scenario?, deadline?}` | Unchanged IMAP fetch. Headers are sanitised immediately (identifier = session address), the raw list is discarded, the session's live analysis is created or its email evidence replaced, then the engine runs. | `{analysis_id, scanned, kept, verification, breach_check, analysis}` — `scanned` = headers read, `kept` = items sent to the engine. **No raw headers.** |
| `GET /api/breaches` | session | — | HIBP lookup as before. HIBP 404 → `checked`, no items; key missing → `unavailable`, HTTP 503 as before; other errors → `unavailable`, same errors as before. Breach items are stored (only for `checked`) and the engine re-runs on the live analysis. | `{email, breaches, breach_check, analysis_id, analysis}`; `analysis` is `null` with 503 |
| `POST /api/analyze` | none (20 per 10 min per IP) | `{identifier_type, identifier?, scenario, deadline?, synthetic, evidence:[{source, sender, text, date, has_code}]}` | Browser imports (SMS .xml, MBOX). The server **re-sanitises** everything; the browser is not trusted. `identifier` is optional, used only to scrub and drop self-sent items, then discarded — never stored, logged or sent to the engine. `has_code` is the one value taken from the browser because digits are masked before upload. `synthetic: true` → kind `demo`. Breach check is `not_checked`. | `{analysis_id, owner_secret, analysis}` |
| `PUT /api/analysis/{id}/states` | session (live) or header `X-Analysis-Secret` (import/demo) | `{user_states}` | Re-runs the engine on the **stored** evidence with the new statuses. Never rescans. | `{analysis_id, analysis}` |
| `GET /api/config` | none | — | Add `engine: {"available": bool, "version": str or null}`. | as before + `engine` |

- Engine errors map to HTTP: `EngineUnavailable` → 503, `EngineInputError` → 400 (imports) / 500 (live, see above),
  `EngineFailure` → 500, `PrivacyViolation` → 500 "Analysis blocked by privacy check." (log only the error type).
- `today` = the server's local date (`date.today().isoformat()`).
- Defaults: `scenario` `graduation` for email and `phone_change` for phone; `deadline` `null`.
- All request bodies are Pydantic models with `extra="forbid"`, length limits and enums matching the engine.

## 6. Minimal frontend changes (`static/index.html`)

- **Remove:** the JS catalog `C`, `CATS`, `add()`, `riskOf()`, `why()` and any code that decides service,
  category, risk or level. `config/services.json` is now the only catalog.
- **Keep** browser-side SMS/MBOX parsing. For each item compute `has_code` with the same rules as `sanitize.py`,
  mask digits in `text` **and** `sender`, then post to `/api/analyze` with the identifier the user typed (if any).
  The sample button posts with `synthetic: true` and keeps the visible "Sample data — not a real scan" note.
- **Render** `analysis.accounts`: name, level tag, `score/100`, category, confidence + strength, evidence summary
  (source, count, last date), the top 2 factor explanations, `recommendation`, `how`, and an "Open site" link
  only when `url` is present. Resolved accounts appear struck through, after unresolved ones (`priority_rank`).
- Meters and counts come from `analysis.summary` (`by_level`, `resolved`, `unresolved_critical`,
  `unresolved_high`, `progress_pct`); show `days_remaining` and `pace_per_week` only when not `null`.
  Show `analysis.next_action` and `analysis.disclaimer`, and the line
  "`ignored_personal` personal emails and `ignored_unmatched` unrelated senders were not counted as accounts."
- The existing checkbox maps to `migrated` (checked) / `pending` (unchecked) and calls
  `PUT /api/analysis/{id}/states`; re-render from the response. The score must not change when ticking (D1).
- On any API error show the server's message. **No fallback.** Keep the existing visual design.

## 7. Tests (pytest; real engine binary; external services faked)

If the engine binary is missing, integration tests must **fail** with "Build the engine first: engine\build.bat",
not skip.

| File | Must cover |
|---|---|
| `tests/test_sanitize.py` | `has_code_sms` / `has_code_email` positives and negatives (a year like "2026" alone is not a code); `scrub_text` removes the identifier, its local part, other addresses, phone numbers and stray `@`, masks digits, truncates at 300; email sender → `Name <domain>` with no `@`; free-mail sender → `person-<letters> <domain>` with the display name discarded; **two different Gmail senders get different keys, the same sender always the same key**; self-sent mail dropped; SMS alphanumeric IDs kept exactly, numeric senders → `number-<letters>`; breach `service_hint` from Domain/Name; date normalisation incl. RFC 2822; provider mapping; `build_engine_request` emits only allowed keys and never contains the identifier (search the whole JSON string); breach items included only when `checked` |
| `tests/test_sanitizer_engine_agreement.py` | **Generate a varied synthetic corpus** (≥ 300 items: service senders, free-mail people, self-sent mail, subjects with codes, phone numbers, `@`, emoji, 400-char strings, numeric and alphanumeric SMS senders, breach records with digits) → `build_engine_request` → real engine → **exit 0 every time**. This proves the sanitiser always satisfies D7. Also: two different free-mail people stay separate streams (check `ignored_personal` and stream behaviour as observed in Step 0). |
| `tests/test_privacy_boundary.py` | spy on the bytes sent to the engine during a full live scan, breach check, import and status update; the serialised stdin contains **none** of: the user's address, its local part, the app password, the OTP, the session token, any `@` in `sender`/`service_hint`, any 4+ digit run in free-text fields; ISO dates are present and allowed; `assert_engine_safe` raises on each forbidden pattern and on an extra key; `identifier.value` is blocked before the subprocess starts |
| `tests/test_engine_integration.py` | real binary: happy path returns every required top-level key; **golden fixtures through `POST /api/analyze` give 85 / 68 / 35** with the expected factor values (Revolut sender `Revolut <no-reply@revolut.com>` must still match `revolut` after sanitisation; dates relative to `date.today()`); fake engine scripts: exit 2 → 400 on import, exit 3 → 500, exit 1 → 500, sleep past timeout → 500 within timeout + 2 s, invalid JSON → 500, oversized stdout → 500; missing binary → 503 with build hint; oversized request refused before the subprocess starts; `/api/config` reports availability and `0.2.0`; a test that the Python limits equal the constants in `engine/include/moveout/request.hpp` |
| `tests/test_analysis_store.py` | create/get; wrong owner, unknown and expired → `None`; sliding expiry; per-owner and global limits; live analysis ends with its session; kind/synthetic immutable; a new scan replaces email evidence but keeps user_states |
| `tests/test_live_flow.py` | with faked IMAP/HIBP: verify → inbox scan → analysis returned, no raw headers in the response; breach check before and after a scan; breach states `not_checked`, `checked` (none → factor 0), `checked` (found with passwords → 100), `unavailable` (→ 30) reach the engine; **`fetch_headers` called exactly once across a scan + 3 status updates**; **score identical before and after marking an account migrated, while `progress_pct` and `resolved` change** (D1); wrong token or secret on a status update → 404 |
| `tests/test_isolation.py` | a synthetic import and a live scan stay separate analyses; `synthetic` and `verification` appear in responses; simulated verification only in dev mode and only from localhost (non-local → 403); `email_otp` vs `simulated` distinguishable in session responses |
| `tests/test_invalid_input.py` | unknown fields, wrong types, bad enums, bad dates, 301-char strings, 20,001 evidence items, empty evidence, missing app password, `imap_host` field → 4xx, never 500 |
| `tests/test_security.py` | all 15 existing tests still pass; update assertions only where the response shape changed (e.g. `count` → `scanned`), keeping every security property; add: unsupported IMAP domain → 400, dev-mode log line masks the address |
| `tests/test_logging.py` | full flow with `caplog` and `capsys`: captured output contains none of the full address, app password, OTP (except in the one labelled simulated line), session token, subject lines, engine stdin/stdout |

## 8. Acceptance criteria (prove each by running it)

1. `engine\build.bat` and `build\moveout_tests.exe` still pass (summary line shown; engine untouched or changes reported).
2. `python -m pytest -q` passes; show the summary line. Every row of the test table exists. Warnings explained.
3. A search of `static/index.html` shows no service catalog, category table or risk logic left in JavaScript.
4. `uvicorn backend.server:app` starts; `/api/config` shows `"engine": {"available": true, "version": "0.2.0"}`.
5. With the server running, a PowerShell `POST /api/analyze` with the NovaPay fixture returns score 68, and a
   `PUT /api/analysis/{id}/states` marking it migrated changes `progress_pct` but **not** the score.
6. Rename `build\moveout_engine.exe` temporarily: `/api/analyze` returns 503 with the build hint and the page shows
   the error (no fallback). Restore it.
7. In the browser (dev mode): sample data loads through the engine with the sample note visible; ticking an account
   updates progress without a rescan.
8. **Live iCloud check — I will run it myself.** Give me exact steps. Expected: the scan completes and shows
   engine-scored accounts. When I report `scanned`, `kept`, total accounts, `ignored_personal` and
   `ignored_unmatched`, compare them with v0.1's 53 and explain plausible differences (D5 stricter matching,
   free-mail senders ignored, self-sent mail dropped) without asking for personal details.
9. `CLAUDE.md` sections 3, 7, 9 and 10 updated to match the real contract and D1–D8 (including `exact_names`,
   the free-mail stream key, the `@`/digit rules and the new endpoints). No other `CLAUDE.md` changes.
10. One commit: `phase 2: python-engine integration, sanitisation, analysis store`. Do not tag.

## Rules

- Do not change IMAP behaviour in `fetch_headers`, OTP rules, rate limits or session lifetime.
- No new Python dependencies.
- No JavaScript or Python fallback for any decision the engine makes.
- Only sanitised evidence is stored; raw headers, passwords, codes and identifiers live only for the single request
  that needs them.
- Budget about 60 minutes. If time runs short, finish sanitisation, the agreement test, the engine client, the store,
  the endpoints and their tests first; keep the frontend change minimal but working.
- **Never claim a test passed or a command worked unless you ran it and saw the output.**

## When you finish — report, then STOP

Reply with:

1. What Step 0 found (evidence keys, accepted sender format, stream-key rule) and how the sanitiser follows it.
2. Files created and changed, with a one-line purpose each.
3. Every acceptance command with its real output (summary lines verbatim) and exit code.
4. The privacy-boundary and sanitiser–engine agreement results, stated precisely.
5. The exact steps for my live iCloud check.
6. Deviations, open questions and proposed changes for Phase 3.
7. The commit hash.

Then **stop and wait for my approval before starting Phase 3.**
