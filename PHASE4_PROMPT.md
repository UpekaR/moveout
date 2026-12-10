# MoveOut v0.2 — Phase 4 implementation prompt for Claude Code

Paste everything below the line into Claude Code, started in the project root.

---

You are implementing **Phase 4 only** of MoveOut v0.2: professional downloadable migration reports, a reliable offline
demonstration mode with realistic synthetic data, and one verification-wording correction. Read `CLAUDE.md` first
(sections **2, 2a, 7, 8, 11, 12 and 13**). The C++ engine stays the only source of scores, levels, ranks, deadlines,
progress, recommendations **and report content**. No JavaScript or Python fallback.

Keep it focused: documentation, presentation preparation and video recording still need time after this phase.
**Risk weights and values stay unchanged.** Existing security measures stay in place.

## Context

- Phase 3 is complete at `811388f`, tested and approved: C++ 85 tests / 998 checks / 0 failures; pytest 284 passed,
  1 known warning (Starlette/httpx).
- Manual checks passed: live iCloud scan 42 potential accounts (2 critical, 30 high, 10 medium); countdown and pace
  without rescanning; critical before high; six factors displayed; SEB 78 → 93 after the user confirmed the
  dependency (recovery 50 → 100; a confirmation is evidence, a migration status is not, so D1 still holds);
  statuses change progress but not scores; saved progress survives refresh and rescan; "Forget" works.
- Already in the engine: `ReportGenerator` (abstract) → `JsonReport`, `MarkdownReport`. The response carries
  `report_markdown`. The page has a built-in phone `SAMPLE` in `static/app.js` that posts to `/api/analyze` with
  `synthetic: true` (kind `demo`, storage namespace `moveout:demo:`).
- Phase 3 proposals accepted for this phase: `StartBody` forbids extra fields; print the `MOVEOUT_SECRET` warning
  once instead of twice. Removing `'unsafe-inline'` from the CSP is **optional** (section 6).

## Step 0 — Before writing code

1. `git status` clean; show `git log -3 --oneline` (expect `811388f`). Run `engine\build.bat`,
   `build\moveout_tests.exe`, `python -m pytest -q` and show the summary lines.
2. Read `engine/include/moveout/report_generator.hpp`, `markdown_report.*`, `json_report.*`, `engine.cpp` and
   `cli.cpp`, and note how reports are produced today.
3. Write a short plan, then start. Do not wait for approval of the plan.

## Scope

1. Verification wording correction (section 1).
2. C++ report classes: `HtmlReport`, a report factory, CLI report output (section 2).
3. Report download through the API and the page (section 3).
4. Offline demo mode with server-side synthetic datasets and strict separation (section 4).
5. Small fixes (section 5); optional CSP tightening (section 6).
6. Tests (section 7) and `CLAUDE.md` updates (sections 7, 8, 12 and 13 only).

**Out of scope:** PDF generation libraries, new dependencies, AI, documentation set (Phase 5), OAuth, any change to
risk weights, values, matching rules, IMAP behaviour or OTP rules.

## 1. Verification wording (presentation-blocking)

The hint "We email a 6-digit code. Only the owner of the address can see results." is wrong in development mode and
overclaims in production. Replace it with text chosen from `/api/config` → `verification`:

| Mode | Hint under the email field |
|---|---|
| `simulated` (no SMTP) | "Development mode: no email is sent. The 6-digit code is printed in the server terminal on this computer. This simulates verification and does **not** prove that you own the address." |
| `email_otp` (SMTP set) | "We email a 6-digit code to this address. Entering it shows that you can read its inbox. Results appear only in this browser session." |

- Search `static/`, engine templates and `README.md` for any other wording that implies simulated verification proves
  ownership, or that "only the owner can see results", and correct it.
- Test both modes (server returns the mode; static check that the page contains both texts and no longer contains
  the old sentence).

## 2. C++ report classes (shows OOP: abstraction, inheritance, polymorphism, overriding, factory, exceptions)

### 2a. Extend the abstraction

```cpp
class ReportGenerator {
public:
    virtual ~ReportGenerator() = default;
    virtual std::string generate(const AnalysisResult&) const = 0;
    virtual std::string format() const = 0;          // "json" | "markdown" | "html"
    virtual std::string fileExtension() const = 0;   // ".json" | ".md" | ".html"
    virtual std::string mimeType() const = 0;        // "application/json" | "text/markdown; charset=utf-8" | "text/html; charset=utf-8"
};
class JsonReport;      // existing, add the three overrides
class MarkdownReport;  // existing, add the three overrides, improve content (2c)
class HtmlReport;      // new
class ReportFactory {
public:
    static std::unique_ptr<ReportGenerator> create(const std::string& format);  // throws ValidationError for unknown
    static std::vector<std::string> formats();                                  // {"json","markdown","html"}
};
```

### 2b. Request and CLI

- **Request (additive, schema_version stays 1):** optional `"reports": ["markdown", "html"]`, unique values from
  `{"markdown","html"}`, default `["markdown"]` (keeps today's behaviour). The engine loops over the requested formats
  through `ReportFactory` and a `std::unique_ptr<ReportGenerator>` (polymorphism by base pointer) and adds
  `report_markdown` and/or `report_html` to the response. Unknown or duplicate values → exit 2.
- **CLI (for the presentation):** `moveout_engine --format json|markdown|html` (default `json`). With `markdown` or
  `html` the engine prints only that report to stdout. Example for the slide/video:
  `Get-Content demo\demo_request.json | build\moveout_engine.exe --config-dir config --format html > report.html`.
  Add `demo/demo_request.json` (synthetic, valid, fixed `today`).

### 2c. Report content (Markdown and HTML, same information)

The engine never receives the identifier, so **reports never contain the user's address or number**. State this in
the report ("This report does not include the address or number being retired.").

1. **Title:** "MoveOut migration report".
2. **Banner when synthetic:** "SYNTHETIC DEMO DATA — NOT A REAL SCAN" at the top (HTML: repeated in the print footer of
   every page).
3. **Details table:** generated on (`today`, display format), identifier type, scenario (human label), retirement date
   and days remaining or "deadline passed N days ago" or "no date set", data source (Live mailbox scan / Imported file /
   Synthetic demo — passed in the request as an additive field `source`: `live|import|demo`, set by Python from the
   analysis kind), verification (see wording below), breach check state.
4. **Summary:** potential accounts, by level, unresolved critical and high, resolved, progress %, pace per week
   (if set), `next_action`, and the counts line (`ignored_personal`, `ignored_unmatched`, `merged_duplicates`;
   `dropped_self_sent` is not known to the engine and is omitted).
5. **Risk distribution:** Markdown as a small table; HTML as a stacked bar made with CSS widths plus a text table.
6. **Needs action:** table in `priority_rank` order — rank, service, level, score/100, confidence label, strongest
   factor (name and points), recommendation, status.
7. **Resolved:** table — service, level, score, status.
8. **Account details (appendix):** per account, the six factors (value, weight, points, explanation), evidence summary
   (source, count, first/last date), `how`, and the site link as plain text.
9. **Method:** the six factors with their weights **read from the loaded config**, the level thresholds, and
   "Heuristic prototype — not a validated risk model."
10. **Limitations and disclaimer:** "Discovery may be incomplete." and the existing disclaimer sentence.
   Never "safe to abandon" (except inside the disclaimer sentence), "certificate", "guarantee that it is safe",
   "all accounts".

**Verification wording in reports:** `email_otp` → "Ownership verified by email code"; `simulated` → "Simulated
verification — ownership not proven"; `none` with `source: import` → "Imported file — ownership not verified";
`none` with `source: demo` → "Demo — no verification (synthetic data)". Confidence labels exactly as in the
dashboard (Possible account, Seen in a data breach, You confirmed you use it, You confirmed it relies on this address).

### 2d. HTML report requirements

- One self-contained file: inline `<style>` only, **no scripts, no external resources, no remote fonts or images**.
- Professional and print-ready: A4 `@page` margins, black/white with the MoveOut yellow used sparingly, level badges with
  text (not colour only), tables that do not split rows across pages, page breaks before the appendix, a footer with
  "MoveOut · generated <date> · page counter" where the browser supports it.
- **Every dynamic string is HTML-escaped** (`& < > " '`) in one helper. Account names come from senders an attacker
  controls. Links are written as escaped plain text, never as `<a href>`.
- Opens correctly in Chrome and Edge from disk and prints to PDF with "Save as PDF".

### 2e. Markdown escaping

Escape `|`, backticks, `[`, `]`, `*`, `_`, `<`, `>` and newlines in table cells and names, so a hostile name cannot break
the table or inject links or HTML.

## 3. Report download (API and page)

- `GET /api/analysis/{id}/report?format=markdown|html` — same owner rules as `…/states` (session for live,
  `X-Analysis-Secret` for import/demo); unknown, expired or wrong-owner → 404; invalid format → 400; rate limit
  30 per 10 min per IP. It re-runs the engine on the **stored** evidence with `reports: [format]` and `source` set from
  the analysis kind, and returns the report as an attachment:
  - `Content-Type` from the engine's MIME type; `Content-Disposition: attachment; filename="..."`;
    `Cache-Control: no-store`; the existing security headers.
  - Filenames: `MoveOut-report-YYYY-MM-DD.md` / `.html`; for demo data `SYNTHETIC-MoveOut-demo-report-YYYY-MM-DD.md` / `.html`.
- Page: a **"Download report"** area under the summary with two buttons, "HTML (print to PDF)" and "Markdown".
  Use `fetch` with the auth header, then a `Blob` and an object URL with `<a download>`. Never put a token or secret in
  a URL. Show a short hint: "Open the HTML file in your browser and choose Print → Save as PDF."
- Disabled until an analysis exists.

## 4. Offline demo mode — realistic, synthetic, strictly separated

### 4a. Datasets (one source of truth, on the server)

Create in `demo/` (they are synthetic and committed; `.gitignore` already allows `demo/**`):

- `demo_inbox.json` — about 120 email header records for an invented person "Alex Demo" (identifier
  `alex.demo@example.org`, used only server-side for the self-sent rule). Mix: banks and payments (e.g. Revolut,
  Swedbank, SEB, PayPal) with code and reset mails; Google, Apple, Microsoft notices; GitHub, LinkedIn; shopping,
  travel and delivery; streaming and games; newsletters; several unknown services on `.example` domains with welcome
  or code mails; **free-mail people** on gmail.com/icloud.com with ordinary and account-like subjects; **self-sent**
  mails; Re:/Fwd: threads; Apple alias domains (to show deduplication). Each record: `from`, `subject`, `days_ago`.
- `demo_sms.json` — about 40 SMS records (`sender`, `body`, `days_ago`), including Latvian bank and delivery
  messages with codes, alphanumeric and numeric senders. Move the content of the current JS `SAMPLE` here and
  **remove `SAMPLE` from `app.js`**, so there is one source.
- `demo_breaches.json` — 3–4 HIBP-shaped records (`Name`, `Title`, `Domain`, `BreachDate`, `DataClasses`), at least one
  with `Passwords`, matching services that appear in the inbox.
- `README.md` in `demo/`: "All data in this folder is invented for demonstrations. People use example.org/example.com
  addresses. Real company names appear only as message senders."

Dates are computed at load time as `today − days_ago`, so the demo stays current. Codes in the data are realistic
digits; they are masked by the normal sanitiser like real data.

### 4b. Endpoints (synthetic only; can never touch real data)

- `POST /api/demo/start` (no auth, 30 per 10 min per IP), body `{dataset: "email"|"phone", scenario?, deadline?}`.
  Loads the dataset from `demo/`, runs it through **the same sanitiser and engine path** as real data, and creates an
  analysis with kind `demo`, `synthetic: true`, `verification: "none"`, `breach_check: "not_checked"`.
  Returns `{analysis_id, owner_secret, analysis}`.
- `POST /api/demo/{id}/breaches` (owner secret; demo analyses only, any other kind → 404): adds `demo_breaches.json`
  through the normal breach path and sets `breach_check: "checked"`.
- The existing `…/states`, `…/settings` and `…/report` endpoints work for demo analyses with the owner secret.
- **Separation rules (enforced and tested):**
  - `POST /api/analyze` now **rejects `synthetic: true`** (400); synthetic analyses come only from `/api/demo/*`.
  - Demo endpoints read only from `demo/`, accept no evidence from the client, and never use the session, IMAP or HIBP.
  - Demo and real analyses never share evidence, owners or storage keys (`moveout:demo:<dataset>` vs `moveout:v2:<hash>`).
  - Responses, reports and filenames of demo analyses always carry the synthetic marking.

### 4c. Page

- A prominent **"Try the demo (synthetic data)"** button in the setup bar with a dataset choice (Email inbox / Phone SMS).
- In demo mode: a persistent striped banner "DEMO MODE — synthetic data, not a real scan" with an **"Exit demo"**
  button; verification and live-scan controls are hidden; the breach button calls the demo breach endpoint and is
  labelled "Check breaches (synthetic)"; a neutral badge "Demo — no verification".
- "Exit demo" discards the demo analysis view and returns to the normal flow; demo progress stays in the demo namespace.
- **Start-up option for the presentation:** `MOVEOUT_DEMO=1` in `.env` or the environment makes the page open in demo
  mode (exposed as `demo_default` in `/api/config`). Add `tools\start_demo.ps1`, which sets it, binds to `127.0.0.1`
  and starts uvicorn.
- Everything works with the network unplugged: no external requests anywhere.

### 4d. Expected demo result

Record the demo totals (accounts, by level, counts line) with a fixed `today` in a test, so the presentation numbers are
stable and any change is noticed. Put the numbers for today's date in the report for my slides.

## 5. Small fixes

1. `StartBody` (and any other remaining body) uses `extra="forbid"`; test.
2. The `MOVEOUT_SECRET` warning appears once at start-up (log only, no extra print); test.
3. Keep every Phase 3 security test passing.

## 6. Optional — only if everything else is done and passing

Remove `'unsafe-inline'` from `style-src`. Replace inline `style=` attributes and `<style>` blocks in served pages
with classes in `app.css`; dynamic widths may stay as `element.style` set from JavaScript (CSSOM is allowed by CSP).
Downloaded HTML reports are files, not served pages, and keep their inline style. If anything renders wrongly, revert
this change and report it. Tell me exactly what to check visually.

## 7. Tests

| Area | Must cover |
|---|---|
| C++ `test_reports.cpp` (extend) | `ReportFactory` returns the right subclass for each format and throws `ValidationError` for unknown; a `std::vector<std::unique_ptr<ReportGenerator>>` of all three generates through base pointers with correct `format()`, `fileExtension()`, `mimeType()`; HTML escapes a name like `<img src=x onerror=alert(1)> & "x"`; HTML has no `<script`, no `http`/`https` in `src=`/`href=`, no `<a ` tags; Markdown escapes `|`, backticks, brackets and newlines; synthetic banner only when synthetic; the four verification/source wordings; deadline states (future, passed, none); method section shows weights from a modified temp config; forbidden phrases absent; both reports list the same accounts in the same order |
| C++ `test_cli.cpp` (extend) | `--format markdown` and `--format html` print only the report; `--format pdf` → exit 2; `reports` field validation (unknown, duplicate → exit 2; default markdown only) |
| `tests/test_reports_api.py` | owner rules (session, secret, wrong owner → 404); format validation; headers (`Content-Type`, `Content-Disposition` filename, `no-store`, CSP); demo filenames start with `SYNTHETIC-`; **a live-flow report (fake IMAP) contains neither the user's address nor its local part**; report re-run uses stored evidence (`fetch_headers` called once) |
| `tests/test_demo.py` | both datasets load and analyse; every demo analysis is `synthetic: true`, kind `demo`, `verification: "none"`; demo breaches only for demo analyses; demo evidence passes through the same sanitiser (spy on engine stdin: no `@` in senders, no 4+ digit runs); `/api/analyze` with `synthetic: true` → 400; demo cannot read or modify a live analysis and vice versa; fixed-`today` expected totals |
| `tests/test_demo_offline.py` | with outbound network blocked (monkeypatch `socket.socket.connect` to raise for non-loopback), the whole demo flow (start, breaches, status change, settings, both reports) succeeds |
| `tests/test_demo_data.py` | dataset lint: people only on example.org/example.com or listed free-mail domains with invented names; no real-looking personal phone numbers; every record has `days_ago`; `demo/README.md` present; `SAMPLE` no longer in `app.js` |
| `tests/test_wording.py` (extend) | old verification sentence gone; both new hints present; reports use the verification wordings above |
| Existing | all Phase 3 tests pass (update only where `synthetic: true` imports moved to the demo endpoint, keeping every security property) |

## 8. Acceptance criteria (prove each by running it)

1. `engine\build.bat` zero warnings from our code; `build\moveout_tests.exe` 0 failures (summary line).
2. `python -m pytest -q` passes (summary line); every test-table row exists; only the known warning.
3. `Get-Content demo\demo_request.json | build\moveout_engine.exe --config-dir config --format html > report.html`
   produces a file that opens in the browser; show its size and first lines of `<head>`.
4. Server started with `tools\start_demo.ps1` opens in demo mode; email demo and phone demo both work; reports download
   with `SYNTHETIC-` filenames. Tell me what I should see.
5. The offline test passes, and you list every external origin the page loads (expected: none).
6. A live-mode report (fake IMAP in tests) never contains the identifier.
7. `CLAUDE.md` sections 7, 8, 12 and 13 updated (`reports`, `source`, `report_html`, `--format`, `HtmlReport`,
   `ReportFactory`, demo endpoints and separation rules). Add the new classes to `docs/oop-mapping.md` (line numbers
   are finalised in Phase 5).
8. One commit: `phase 4: html and markdown reports, report factory, offline demo mode, verification wording`. Do not tag.

## 9. My manual check — prepare it

A numbered click-through (about 10 steps): start with `tools\start_demo.ps1` with the network off → email demo →
check breaches (synthetic) → change statuses → download HTML and print to PDF → download Markdown → exit demo → phone
demo → back to live mode (dev mode) and confirm the new verification hint → one live iCloud scan and a live report,
checking that the report contains no address. Say what I should see at each step.

## Rules

- The engine produces all report content; Python only selects the format, sets `source` and returns the file.
- Do not change risk weights or values, matching rules, the sanitiser's guarantees, IMAP behaviour, OTP rules or
  session lifetime.
- No new dependencies, no CDN, no frameworks.
- Budget about 75 minutes. If time runs short, finish in this order: section 1, 2a–2b, 2d–2e, 2c, 3, 4a–4b, 4c, 5,
  4d, 6. Never skip tests.
- **Never claim a test passed or a command worked unless you ran it and saw the output.**

## When you finish — report, then STOP

Reply with:

1. Files created and changed, one line each; engine and contract changes listed separately.
2. Every acceptance command with its real output (summary lines verbatim) and exit code.
3. The demo totals for today's date and the fixed-`today` test values.
4. Whether section 6 was attempted and its result.
5. My manual click-through (section 9).
6. Deviations, open questions and proposals for Phase 5 (documentation).
7. The commit hash.

Then **stop and wait for my approval before starting Phase 5.**
