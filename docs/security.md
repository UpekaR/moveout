# Security and privacy review (v0.2, Phase 5)

MoveOut handles the most sensitive data a person has: their mailbox, their phone number and the list of services
they use. This document records the rules, the tests that enforce them, what has **not** been verified, and the
limitations that remain. It was produced in the final review of Phase 5; findings were fixed or listed here.

## 1. Design principles

- **The engine decides, the engine sees little.** The C++ engine makes every security decision but receives only
  sanitised evidence: no address, no phone number, no codes, no runs of 4+ digits, no passwords, no tokens.
- **Nothing is written to disk.** Evidence lives in server memory for 30 minutes (sliding); the browser keeps only a
  random salt and migration statuses under a salted hash. Reports are produced on request and downloaded.
- **The browser calls no one but its own server.** CSP `default-src 'self'; script-src 'self'; style-src 'self';
  img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'`, plus
  `nosniff`, `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY` and `Cache-Control: no-store` on `/api/`.
- **Honest wording.** "Potential accounts", never "all accounts"; never "safe to abandon"; synthetic data always
  labelled; a verification code shows inbox access, not ownership.

## 2. Demo and live isolation

| Rule | Enforced by |
|---|---|
| Demo analyses are created only by demo endpoints; `/api/analyze` rejects `synthetic: true` | `tests/test_demo.py::test_analyze_rejects_synthetic`, `tests/test_isolation.py::test_import_is_not_synthetic_unless_requested` |
| Demo endpoints accept no client evidence | `tests/test_demo.py::test_demo_accepts_no_client_evidence` |
| Demo endpoints never use the session, IMAP or HIBP | `tests/test_demo.py::test_demo_never_touches_session_imap_or_hibp` |
| Demo data passes the same sanitiser as real data | `tests/test_demo.py::test_demo_evidence_goes_through_the_sanitiser` |
| Demo and live analyses cannot open each other (owners, ids, endpoints) | `tests/test_demo.py::test_demo_and_live_cannot_open_each_other`, `tests/test_isolation.py::test_synthetic_import_and_live_scan_stay_separate` |
| Synthetic breaches only for demo email analyses | `tests/test_demo.py::test_demo_breaches_only_for_demo_email_analyses` |
| Separate browser storage namespaces (`moveout:demo:` vs `moveout:v2:<hash>`) | `tests/test_persistence_rules.py::test_namespaces_and_salted_type_specific_hash` |
| Demo responses, reports and filenames carry the synthetic marking | `tests/test_demo.py::test_both_datasets_load_and_are_marked_synthetic`, `tests/test_reports_api.py::test_demo_report_filename_and_banner`, C++ `report_synthetic_banner_only_when_synthetic` |
| The demo banner stays on screen while scrolling (Phase 5 fix: it used to scroll away) | `tests/test_demo.py::test_demo_banner_can_stay_on_screen_while_scrolling` |
| The demo works with no network | `tests/test_demo_offline.py::test_demo_flow_offline`, `test_guard_really_blocks` |

## 3. Verification wording

Grep of the page, engine, reports, README and docs in Phase 5. Two outdated lines in `CLAUDE.md` were corrected (the
old green "Ownership verified" badge in 2a item 10, and a dev-mode banner text in section 11 that the page never
showed).

| State | Wording | Tested by |
|---|---|---|
| Real code sent by email | Page badge "Inbox access verified (email code)"; reports "Inbox access verified by email code" (it shows the person can read the inbox, nothing more) | `tests/test_reports_api.py::test_email_otp_wording_is_inbox_access`, `tests/test_wording.py::test_page_wording` |
| Simulated (no SMTP, localhost only) | Badge "Simulated verification — ownership not proven (development mode)"; hint "… This simulates verification and does not prove that you own the address."; reports "Simulated verification — ownership not proven"; terminal "[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK]" | `tests/test_isolation.py::test_simulated_verification_visible_everywhere`, `tests/test_wording.py::test_old_verification_sentence_gone_and_both_hints_present`, `test_report_verification_wordings` |
| Import (file) | "Imported file — ownership not verified" | `tests/test_reports_api.py::test_import_report_wording` |
| Demo | "Demo — no verification (synthetic data)" | `tests/test_wording.py::test_demo_mode_wording_in_page` |

The phrase "ownership verified" appears nowhere in the page or the reports (`tests/test_wording.py::test_page_wording`).

## 4. Repository hygiene

- `.gitignore` covers secrets (`.env*` except `.env.example`, keys, credentials), mailbox exports, SMS backups, build
  output and, since Phase 5, report outputs: `MoveOut-report-*`, `SYNTHETIC-MoveOut-*`, `report.html`, `report.md`,
  `*.pdf` (except files under `docs/`). Synthetic files in `demo/` stay allowed.
- `git ls-files` (Phase 5): 0 `.env` files (only `.env.example`), 0 mailbox exports, 0 SMS backups, 0 reports, 0
  PDFs, 0 build outputs. Files with "report" in their name are engine and test sources.
- **`tools/check_repo_privacy.ps1`** searches the working tree (tracked and untracked, not ignored) and the full Git
  history (`git log -p --all`, every added or removed line and every commit message) for your own address and phone
  number, passed **at runtime as parameters**, and for generic secrets: PEM private keys, 16-letter app passwords,
  32-character hex strings, `.env`-style HIBP and SMTP password lines, tracked `.env` files and sensitive file names.
  It also reports commits whose author or committer email is your address (that metadata becomes public on push).
  It prints only categories, file names and commit hashes, **never the matching text or the values you passed**;
  error messages carry only the exception type. It writes nothing. Exit 0 clean, 1 findings, 2 could not run.

  ```powershell
  powershell -ExecutionPolicy Bypass -File tools\check_repo_privacy.ps1 -Address you@example.com -Phone "+371 2000 0000"
  ```

  **Possible false positives:** 32-hex hashes or test vectors; a quoted phrase of four four-letter words; documentation
  lines in `.env` style with a made-up value (obvious placeholders and code such as `settings.X` are skipped); a
  last-8-digit phone match inside an unrelated number.
  **Possible false negatives:** binary files and files over 5 MB; an app password without quotes or assignment, or in
  upper case; an identifier written in another form (obfuscated, URL-encoded, split across lines); secrets in other
  formats (cloud keys of other lengths, OAuth tokens); ignored files; other clones and forks.

- **Phase 5 review of the repository** (run with a dummy address, so only generic patterns could match). The first,
  broader pattern set produced 29 findings. Classified without displaying any value:
  - 19 were ordinary English prose (four four-letter words in a row in comments and docs, for example "one line per
    …") and code that reads configuration (`SMTP_PASS = settings.SMTP_PASS`), plus the script's own documentation.
  - 10 were the three synthetic test credentials (in `tests/test_logging.py`, `tests/test_privacy_boundary.py`,
    `tests/test_security.py`, and the same lines in history). Each is the alphabet placeholder (consecutive letters
    starting with "a"), checked programmatically without printing it. They exist to prove app passwords never reach
    logs or the engine.
  - **0 genuine secrets or personal identifiers.**
  The patterns were then tightened (app passwords only as quoted values or password assignments; key lines only in
  `.env` style; alphabet placeholders listed separately as information). The final run reports nothing, plus the 6
  placeholder locations as information. A positive control in a throwaway repository with planted fake values
  detected every category in both the working tree and history. **Run it yourself with your real address before
  publishing**; the author's address was not used during development.

## 5. Indirect identification

Reports and the dashboard never contain the address or number being retired, the codes or message bodies (tested:
`tests/test_reports_api.py::test_live_report_contains_no_identifier_subject_or_code`). They can still identify a person
**indirectly**:

- an unknown sender appears under its domain, which can reveal an institution (a university, an employer);
- the list of services can reveal personal circumstances: banks, health providers, travel, dating, religion or
  politics, depending on what the person uses.

Report files are personal documents. They carry a warning at the top ("This report contains potentially sensitive
account information. Store it securely and delete it when you no longer need it.") and, since Phase 5, a limitation
line about indirect identification. Store them safely; never commit or share them casually. `.gitignore` ignores the
default report filenames.

## 6. Verification status

| Integration | Status | Evidence |
|---|---|---|
| Real OTP delivery over SMTP | Not tested end to end | Tests replace the send function; only the simulated mode and the code rules (expiry, tries, reuse, rate limits) are exercised. |
| Live HIBP breach lookup with a real API key | Not tested (mocked only) | Tests replace the lookup function (breaches found, none found, lookup error, key missing → 503); the real HTTP request and its 404 handling never run in tests. |
| Outlook.com IMAP with an app password | Unverified | Microsoft may no longer accept app passwords over IMAP; the UI says so. |
| Gmail, Yahoo and inbox.lv IMAP | Not tested live | Allowlisted hosts; behaviour covered with a fake IMAP server. |
| Live iCloud IMAP scan | Tested manually | Run by the author before Phase 5: 911 messages scanned, 904 analysed, 42 potential accounts. |
| Offline demo, engine, sanitiser, API, reports, wording, isolation | Automated tests | 108 C++ tests (2,069 checks) and 347 pytest tests, all passing on 10 Dec 2026, confirmed from a clean clone; see the README. |
| HTML report printed to PDF | Automated print check + visual check | `tools/check_print.py` (Edge headless + pypdf) and page images inspected; see README. |

## 7. Known limitations

- Masking reduces but does not remove personal text: names inside service subjects ("Anna, your order…") can remain.
- The display-name heuristic that drops people's names can keep a person's name or drop a brand.
- Subjects of unknown non-free-mail senders are kept, because they carry the account signal.
- Without `MOVEOUT_SECRET` in the environment, anonymous sender keys change at every start (a warning is printed).
- App passwords grant broad mailbox access; MoveOut uses one for a single IMAP login and discards it. OAuth is planned.
- Local single-user prototype served over plain HTTP on loopback; not hardened for a network or multiple users.
- Heuristic, unvalidated risk model; discovery is incomplete (headers only, inbox only on iCloud).
- Low level is impossible while breach history is unknown (minimum 31).
- Windows PowerShell 5.1 may garble non-ASCII characters in Markdown output redirected from the CLI (the HTML report
  is pure ASCII and unaffected).
- The breach merge (Phase 5) joins an unknown-site breach to the email account of the same registrable domain only
  when the domain is certain; unlisted multi-part suffixes (for example `com.cn`) and shared-hosting domains are kept
  separate, so some real matches stay as two accounts.
