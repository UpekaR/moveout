# MoveOut v0.2 — Phase 5 implementation prompt for Claude Code

Paste everything below the line into Claude Code, started in the project root.

---

You are implementing **Phase 5 only** of MoveOut v0.2: final polishing, fixes from manual testing, a final security and
privacy review, and GitHub-ready documentation. This is the last implementation phase before the presentation.
Read `CLAUDE.md` first. The C++ engine stays the only source of scores, levels, ranks, deadlines, progress,
recommendations and report content. No JavaScript or Python fallback.

**Do not change risk weights, risk values or level thresholds.** The golden fixtures must still score **85 / 68 / 35**.
Prefer stability: the live demo depends on this build.

## Context

- Phase 4 is complete at `fb5aa84`: C++ 96 tests / 1,150 checks / 0 failures, 0 compiler warnings; pytest 331 passed,
  1 known warning (Starlette/httpx); CSP now `style-src 'self'` (no `'unsafe-inline'`).
- Manual tests passed: email demo 120 invented emails → 37 potential accounts (4 critical, 18 high, 15 medium; after
  synthetic breaches 4 / 15 / 16 / 2 low); phone demo 43 SMS → 32 accounts (5 / 26 / 1); live iCloud scan 911 scanned,
  904 analysed, 42 potential accounts (2 critical, 30 high, 10 medium); HTML, Markdown and browser PDF exports work;
  simulated verification and unknown breach history shown correctly in live reports; demo and live stay distinct.
- Phase 6 (AI) will **not** be implemented. Per `CLAUDE.md` 2a item 11 the title becomes
  **"MoveOut: A Digital Identity Migration and Account Security Management System"** everywhere; AI is future work.

## Step 0 — Before writing code

1. `git status` clean; `git log -3 --oneline` shows `fb5aa84`. Run `engine\build.bat`, `build\moveout_tests.exe`,
   `python -m pytest -q`; show the summary lines.
2. Generate the synthetic email-demo HTML report (with synthetic breaches and a few statuses set) and print it to PDF
   with Microsoft Edge headless, which is installed on Windows:
   `& "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe" --headless --disable-gpu --no-pdf-header-footer --print-to-pdf="%TEMP%\moveout_before.pdf" "file:///<path to report.html>"`
   Keep outputs in `%TEMP%`, never in the repo. Note the page count. This is the "before" baseline for section 1.
3. Write a short plan, then start. Do not wait for approval of the plan.

## Scope and priority order

1. PDF print layout (section 1).
2. Identifier-specific migration instructions (section 2).
3. Service catalog additions and breach-domain merge (section 3).
4. Final security and privacy review (section 4).
5. GitHub documentation (section 5).
6. Final verification from a clean clone (section 6).

If time runs short, complete them in this order and keep tests intact. Do not add features beyond this list.

## 1. PDF print layout (C++ `HtmlReport`, print CSS)

Fix every reported problem: the fixed footer overlaps content; risk-distribution rows are clipped; some evidence
summaries and method text are hidden; page breaks, table readability, print colours and spacing need work.
**No content may be lost when printing.**

- **Remove any `position: fixed` footer or header.** Use `@page { size: A4; margin: 18mm 14mm 20mm; }` with page-margin
  boxes (`@bottom-left { content: "MoveOut · generated <date>"; }`, `@bottom-right { content: "Page " counter(page)
  " of " counter(pages); }`) — supported by current Chrome and Edge, and harmless where unsupported. For synthetic
  reports put "SYNTHETIC DEMO DATA — NOT A REAL SCAN" in `@top-center` **and** keep the in-flow banner at the top.
- **No clipping anywhere:** remove `overflow: hidden`, fixed heights and `max-height` from report elements; long
  domains and sentences wrap (`overflow-wrap: anywhere`).
- **Risk distribution:** render the CSS bar plus a normal text table; no element may depend on a fixed row height.
- **Tables:** `table-layout: fixed` with explicit column widths that fit A4 portrait, `thead { display:
  table-header-group }` so headers repeat on each page, `tr { break-inside: avoid }`, 10–10.5 pt body text, line height
  ≥ 1.35, cell padding ≥ 4 pt, light zebra rows.
- **Breaks:** headings never stranded at a page end (`break-after: avoid`); each account in the appendix keeps its
  heading with its factor table (`break-inside: avoid` on the account block; it must stay shorter than a page); the
  appendix starts on a new page.
- **Print colours:** `print-color-adjust: exact` for level badges and the bar; level badges always carry the level as
  text; sufficient contrast in greyscale (check the report printed in black and white is still readable).
- **Screen view** of the HTML file stays readable too (max width ~ 900 px, centred).
- **Automated check** (`tools/check_print.py`, dev-only): renders the synthetic email and phone demo reports to PDF with
  Edge headless (skips with a clear message if Edge is not found) and uses `pypdf` (add to `requirements-dev.txt`
  only; never a runtime dependency) to assert that **every account name, every factor explanation sentence, every
  method line and the disclaimer appear in the PDF text**. Run it and report the result and page counts before/after.
- C++ tests: no `position:fixed`, no `overflow:hidden` and no fixed `height:` in the report CSS; `@page` rules present;
  synthetic top banner only when synthetic.
- Tell me exactly what to check visually in the PDF (footer, distribution, appendix, colours).

## 2. Identifier-specific migration instructions

Several services show phone instructions in email mode (for example "Profile → Personal details → Phone").

- Replace the single `how` field in `config/services.json` with **`how_email`** and **`how_phone`**. Keep a precise
  path only where it is clearly correct and current; otherwise **omit it** and let the engine use safe generic text.
- Engine: choose the text by identifier type. Generic fallbacks (the engine fills in the service name):
  - email: "Sign in to <Service>, open your account or security settings, change the email address, then check that
    password-reset and recovery options use the new address."
  - phone: "Sign in to <Service>, open your account or security settings, change the phone number, then check that
    two-step verification and recovery use the new number."
- The response field `how` stays (backward-compatible) and now holds the chosen text; add `how_is_generic: bool`.
  Reports and the dashboard show "General guidance" next to generic text.
- Tests (C++ and Python): for every catalog service, email-mode `how` contains no "phone", "SMS" or "number" and
  phone-mode `how` contains no "email address"; generic text used when a field is missing; `ConfigError` if a service
  still has the old `how` key.

## 3. Service catalog and breach merge

### 3a. New services — verified domains only

Consider: Canva, Coursera, Udemy, WordPress.com, WordPress.org, OpenAI, Slack, Credly, Finnair, Turkish Airlines, and
other common services you are confident about (for example Zoom, Dropbox, Notion, Netflix, Adobe, Duolingo, Airbnb,
Ryanair). Rules:

- Add a service **only with domains you are confident are its own official sending or account domains**
  (for example `canva.com`, `coursera.org`, `udemy.com`, `wordpress.com`, `wordpress.org`, `openai.com`, `slack.com`,
  `credly.com`, `finnair.com`, `turkishairlines.com` / `thy.com`). If unsure about a domain or a service, leave it out
  and list it in your report. **WordPress.com and WordPress.org stay separate entries** (different services).
- **Domain matching only for names that are common words** (Slack, Notion, Zoom, Canva, Credly, Udemy): no `keywords`
  and no `exact_names` for them, so ordinary words in display names or SMS text never match.
- **Use existing categories only** (no new categories: that would change the risk model). Proposed mapping, adjust only
  with a reason: Slack, OpenAI, Canva, Notion, Zoom, WordPress.com, WordPress.org, Coursera, Udemy, Credly, Duolingo →
  `developer` (shown as work and productivity); Dropbox → `email_cloud`; Netflix, Adobe → `games_media` / `developer`
  as fits; Finnair, Turkish Airlines, Airbnb, Ryanair → `travel`. List the final mapping in the report.
- Add `how_email` / `how_phone` only where certain (section 2).
- Tests: each new service matches its domains and subdomains; a free-mail sender named "Slack" or "Canva" does **not**
  match; an SMS containing the word "zoom" or "slack" does not match; no domain in two entries; no catalog domain is a
  personal domain; golden fixtures unchanged; the email demo totals change only as expected (update the pinned values
  with an explanation).

### 3b. Merge unknown-domain breaches with the matching email account (Phase 4 proposal)

A breach for a site not in the catalog currently becomes a separate `b:` account even when an email account `u:<domain>`
exists for the same registrable domain. Merge them **only on an exact registrable-domain match** (never by name
similarity). Tests: merged when the domains match exactly; separate when they differ; `merged_duplicates` counts it;
golden fixtures unchanged.

## 4. Final security and privacy review

Produce `docs/security.md` and fix anything you find. Cover at least:

1. **Demo/live isolation:** list every rule and the test that enforces it; add any missing test.
2. **Verification wording:** grep the page, engine templates, reports, README and docs. Simulated verification must
   always say "simulated" and "does not prove ownership"; real verification says "Inbox access verified by email code"
   (it shows the person can read the inbox, nothing more). Fix any inconsistency.
3. **Repository hygiene:**
   - Extend `.gitignore` with report outputs: `MoveOut-report-*`, `SYNTHETIC-MoveOut-*`, `report.html`, `report.md`,
     `*.pdf` (except any intentional file under `docs/`), and keep demo files allowed.
   - Add `tools/check_repo_privacy.ps1`: the user passes their own address (and optionally phone number) **as a
     parameter at runtime**; the script searches the working tree **and the full Git history**
     (`git log -p --all`) for those values and for generic secrets (`.env` contents, 16-letter app-password patterns,
     `BEGIN PRIVATE KEY`, 32-hex API-key-like strings, `HIBP_API_KEY=` with a value, `SMTP_PASS=` with a value).
     It prints only file names and commit hashes, never the matching text. It writes nothing. Run it yourself with a
     dummy address to show it works; I will run it with my real address before pushing to GitHub.
   - Confirm with `git ls-files` that no `.env`, mailbox export, SMS backup, report, PDF or build output is tracked.
4. **Indirect identification risks** (document clearly, in `docs/security.md`, the README and the report's limitations
   section): reports and dashboards can reveal an institution through a domain (for example a university), and the list
   of services can reveal personal circumstances (banks, health, travel, dating). Report files are personal documents:
   store them safely and never commit or share them casually.
5. **Unverified integrations — state honestly** in a "Verification status" table in the README and `docs/security.md`:
   real OTP delivery over SMTP has **not** been tested end to end; the live HIBP integration has **not** been tested with
   a real API key (only mocked); Outlook IMAP with app passwords is unverified; the live iCloud scan **has** been tested
   manually; everything else is covered by automated tests (with counts).
6. **Known limitations** carried from earlier phases: personal names inside service text; display-name heuristic;
   unknown-sender subjects kept; random `MOVEOUT_SECRET` per start unless set; app passwords grant broad access; local
   single-user prototype on plain HTTP over loopback; heuristic, unvalidated risk model; discovery incomplete;
   Low level impossible while breach history is unknown (minimum 31); PowerShell 5.1 may garble non-ASCII Markdown when
   redirected.
7. Update the CSP quote in `CLAUDE.md` section 11 (Phase 4 proposal).

## 5. GitHub documentation (synthetic data only in every example and image)

### 5a. `README.md` (professional, scannable, accurate)

1. Title, tagline "Leave your identifier. Not your security.", one-paragraph summary.
2. **The problem:** when people change phone numbers, graduate, leave a job or close an email account, services still
   send login and reset codes to the old identifier; carriers can reassign numbers and some institutions reissue
   addresses, which enables account takeover. You may cite the Princeton study on number recycling (Lee and Narayanan,
   2021) by name; do not invent statistics.
3. **What MoveOut does** (5–7 bullets) and **what it does not do** (no lookups of addresses you don't control, no
   storage of mail, not a guarantee of completeness).
4. **Screenshots** (synthetic only), stored in `docs/screenshots/`: dashboard (email demo), expanded account card with
   six factor bars, phone demo, HTML report page, PDF page. Capture them with Edge headless from the demo server
   (`tools\start_demo.ps1`, `--screenshot`, `--window-size`, `--virtual-time-budget`) and from the demo report. Every
   image must show the DEMO/SYNTHETIC banner. **Never capture a live scan.** If headless capture of a state is not
   possible, leave a clearly marked placeholder and tell me which screenshot to take manually.
5. **Architecture** (Mermaid flowchart) and **data flow** (Mermaid sequence diagram: verify → scan → sanitise → engine
   → analysis store → dashboard → report), each with two lines of explanation; link to `docs/architecture.md`.
6. **C++ engine and OOP:** short overview, link to `docs/uml.md` (Mermaid class diagram matching the code) and a table
   of the nine OOP concepts with real `file:line` references (from `docs/oop-mapping.md`).
7. **Risk scoring:** the six factors with weights, value tables, level thresholds, the integer formula, the three golden
   examples (85 / 68 / 35) and the uncertainty principle ("unknown raises risk"); link to `docs/risk-model.md`;
   state "heuristic prototype, not a validated risk model".
8. **Security and privacy:** summary and link to `docs/security.md`, including the verification status table.
9. **Getting started on Windows:** prerequisites (Python 3.11+, MinGW-w64 g++ 13+ via MSYS2 or the standalone build,
   Git), clone, venv, `pip install -r requirements.txt -r requirements-dev.txt`, `engine\build.bat`, run the tests,
   run the demo (`tools\start_demo.ps1`), run live mode (dev mode and real SMTP via `.env`), Linux/macOS notes.
   Link to `docs/windows-setup.md`.
10. **Testing:** how to run C++ tests, pytest, the print check and the privacy check; a results table with the **real
    numbers from your final run in section 6** and the date.
11. **Project structure** (short tree with one-line purposes).
12. **Limitations** (from section 4.6) and **roadmap** (OAuth instead of app passwords, Android companion app,
    engine-exported signal vocabulary for stricter text minimisation, larger community-maintained catalog with
    verified domains, AI-assisted explanations from sanitised metadata, validation of the risk weights).
13. **Academic context:** course "System and Object-Oriented Programming", the title above, and a short note that the
    C++ engine demonstrates the OOP concepts listed.
14. **License:** do **not** add a LICENSE file or choose a licence; write "License: to be decided by the author." I will
    choose.

### 5b. Supporting documents (in `docs/`)

`architecture.md`, `uml.md`, `oop-mapping.md` (final line numbers), `risk-model.md`, `security.md`,
`windows-setup.md`, `roadmap.md`, `demo-script.md` (a 3–4 minute live-demo script with a fallback path: start in demo
mode offline → email demo → breaches → statuses → report → phone demo → optional live scan; plus five likely questions
with short answers, for example "Why are so many accounts high?", "Can MoveOut read my emails?", "What does
simulated verification mean?", "Why C++?", "What would make this production-ready?"), and `CHANGELOG.md` at the root
summarising v0.1 and the five v0.2 phases.

### 5c. Keep the docs honest (tests)

- `tests/test_docs.py`: every `file:line` reference in `docs/oop-mapping.md` exists and that line contains the named
  class or member; the README's test numbers match the format `N tests` / `N passed`; the title contains no "AI-Assisted";
  no doc claims SMTP or HIBP were tested live; every image in `docs/screenshots/` is referenced by the README.
- Mermaid diagrams use only class and file names that exist in the code (check names in a test where practical).

## 6. Final verification from a clean clone

1. Commit your work, then `git clone` the repository into a temporary folder **outside** the project.
2. In the clone: create a venv, install requirements, `engine\build.bat`, `build\moveout_tests.exe`,
   `python -m pytest -q`, `python tools\check_print.py`, and start `tools\start_demo.ps1` briefly (check `/api/config`
   returns `demo_default: true` and the email demo loads), then stop it and delete the clone.
3. Put the real summary lines into the README results table and commit that change.

## 7. Acceptance criteria (prove each by running it)

1. Build with zero warnings; C++ tests 0 failures; pytest passes with only the known warning (summary lines).
2. Golden fixtures 85 / 68 / 35 unchanged; weights, values and thresholds unchanged (`git diff fb5aa84 -- config/risk_weights.json` is empty).
3. `tools/check_print.py` passes for both demo reports; page counts before and after.
4. No phone wording in email-mode instructions and vice versa (tests).
5. New catalog services and the breach merge tested; final category mapping and any skipped services listed.
6. `tools/check_repo_privacy.ps1` run with a dummy address shows its output format; `git ls-files` shows no sensitive files.
7. README and every document in 5b exist; `tests/test_docs.py` passes; screenshots are synthetic only.
8. Clean-clone verification done (section 6) with real output.
9. Commits: `phase 5: print layout, identifier-specific guidance, catalog, security review, documentation` and the
   follow-up commit with the README results. **Do not tag.** After my approval you will tag `v0.2`.

## 8. My manual check — prepare it

A short checklist: open the PDF of the email demo report and check footer, distribution, appendix and colours; view the
README on GitHub-style Markdown preview (VS Code) including Mermaid diagrams and screenshots; run
`tools\check_repo_privacy.ps1 -Address <my address>` before pushing; do one final live iCloud scan and confirm guidance
text matches email mode.

## Rules

- Do not change risk weights, values or thresholds, IMAP behaviour, OTP rules, session lifetime or the sanitiser's
  guarantees.
- No new runtime dependencies (only `pypdf` in `requirements-dev.txt`), no CDN, no frameworks.
- Screenshots, examples and docs use synthetic data only. Never read, print or commit real mailbox content or the
  user's address.
- Budget about 90 minutes. Never skip tests.
- **Never claim a test passed or a command worked unless you ran it and saw the output.**

## When you finish — report, then STOP

Reply with:

1. What changed for sections 1–4 (with the catalog mapping, skipped services and before/after page counts).
2. Files created and changed, one line each; engine and contract changes listed separately.
3. Every acceptance command with its real output and exit code, including the clean-clone run.
4. The list of screenshots captured and any I must take manually.
5. My manual checklist (section 8).
6. Remaining limitations and anything you could not verify.
7. The commit hashes.

Then **stop and wait for my approval.** After approval: tag `v0.2`.
