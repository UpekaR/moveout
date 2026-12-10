# MoveOut v0.2 — Phase 3 implementation prompt for Claude Code

Revision 2 — aligned with the Phase 2 implementation report (commit `b293202`, changes C1–C3 and V1–V9).
Paste everything below the line into Claude Code, started in the project root.

---

You are implementing **Phase 3 only** of MoveOut v0.2: fixes from manual testing, the remaining account-model
features, privacy and security hardening, and a polished dashboard for a university presentation with a live demo.
Read `CLAUDE.md` first (sections **2, 2a, 7, 9, 10, 11 and 12**). The C++ engine stays the only source of risk
scores, levels, priorities, deadlines, progress and recommendations. **No JavaScript or Python fallback.**

The deadline is tight. Prefer a stable, polished, well-tested result over extra features. **Risk weights and values
stay unchanged.** Never trade away security, privacy or tests for speed.

## Context

- Phase 2 is complete at `b293202` and verified on this Windows laptop: C++ 75 tests / 861 checks / 0 failures;
  pytest 183 passed, 1 known warning (Starlette/httpx deprecation; fixing it needs a new dependency, so leave it).
- Live iCloud scan works: **44 potential accounts (2 critical, 32 high, 10 medium)** versus 53 in v0.1.
  Migration tracking, progress and reversing a status work.
- Contract as built (keep it): `POST /api/inbox`, `GET /api/breaches`, `POST /api/analyze`,
  `PUT /api/analysis/{id}/states` (**replaces the whole `user_states` map**, V4), `GET /api/config`.
  Engine sender formats: `Name <domain>`, `<domain>`, `person-<8 letters> <domain>`, `number-<8 letters>`,
  alphanumeric SMS IDs (C3). The engine accepts `@` in `sender`; the Python guard forbids it (C2). Free-mail
  subjects, Re:/Fwd: subjects and number-sender SMS text without a code are discarded before the engine (V2);
  a year alone is never a code (V3). Phase 2 defaults: scenario `graduation` for email, `phone_change` for phone.
- Approved earlier decisions D1–D8 still apply (status never changes a score; strict engine input boundary;
  free-mail senders never matched; `exact_names`).

## Step 0 — Before writing code

1. `git status` clean; show `git log -3 --oneline` (expect `b293202` at or near the top). Run `engine\build.bat`,
   `build\moveout_tests.exe`, `python -m pytest -q` and show the summary lines.
2. Run the investigations in section 2 **before** changing behaviour and write down the root cause of each.
   Synthetic data only. **Never print, log or commit the user's real mailbox content.**
3. Write a short plan, then start. Do not wait for approval of the plan.

## Scope

1. Fixes from manual testing (sections 1–2), with engine changes and C++ tests where needed.
2. Remaining account-model features: scenario selector, provider-specific help, six statuses, confirmation toggles,
   per-identifier progress, badges, evidence-based wording (sections 3–6).
3. Privacy and security decisions from the Phase 2 limitations (section 7).
4. Dashboard redesign (section 8).
5. Tests (section 9) and `CLAUDE.md` updates (sections 7, 9, 10, 11, 12 only).

**Out of scope:** report download, offline demo mode and demo endpoints (Phase 4), documentation set (Phase 5),
AI (Phase 6), OAuth, risk weight or value changes, new dependencies, frontend frameworks or build tools.

## 1. Deadline and scenario changes (issue 1 and Phase 2 known issue)

Two small additions, approved here as additive contract changes:

1. **Before any scan — `POST /api/plan`** (no auth, 60 per 10 min per IP), body `{identifier_type, scenario,
   deadline}`. Runs the engine with **empty evidence** and returns `{days_remaining, identifier_note,
   next_action}`. If the engine rejects an empty evidence list, change it to accept one (zero accounts,
   `progress_pct` 0) with a C++ test. `/api/analyze` keeps rejecting empty imports.
2. **After a scan — `PUT /api/analysis/{id}/settings`** (same owner rules as `…/states`), body
   `{scenario, deadline}`. Updates the stored analysis and re-runs the engine on stored evidence. Never rescans.
- The page calls `/api/plan` (or `…/settings` once an analysis exists) when the date, scenario or identifier type
  changes, debounced 300 ms. It shows "Deadline passed N days ago" for negative values and nothing for `null`.
  No date arithmetic in JavaScript beyond formatting the engine's numbers.

## 2. Investigations — root cause first, then fix with tests

### 2a. Duplicate accounts (issue 2: "Apple ID" and "appleid.com")

- Reproduce with synthetic senders, for example `Apple <no_reply@email.apple.com>`, `Apple ID <appleid@id.apple.com>`,
  a sender on `appleid.com`, and an iCloud notice. Record which account ids appear and why.
- Fix with **curated catalog aliases** in `config/services.json`: add the missing service domains to the right entry
  (Apple: `apple.com`, `icloud.com`, `appleid.com`, `id.apple.com`, `email.apple.com`). Check Google, Microsoft,
  Meta/Facebook/Instagram, Amazon, PayPal and Revolut the same way, adding only domains you can justify as
  official sending domains.
- **No fuzzy merging** of unknown domains by name similarity.
- Tests: each alias family produces exactly one account; no domain appears in two catalog entries.

### 2b. High-risk accounts shown before critical ones (issue 3)

- Find whether the order comes from the engine (`priority_rank`) or the page, and whether the critical accounts
  had been resolved during testing (resolved accounts move to the end by design).
- Required: **unresolved accounts first, in `priority_rank` order** (score descending, so critical before high),
  then a separate **Resolved** section. The page never re-sorts unless the user picks a sort explicitly.
- Tests: engine ordering by score across level boundaries; API returns accounts in rank order.

### 2c. Scenario wording (issue 4)

- Confirmed root cause from Phase 2: email defaults to `graduation`, whose wording says "university address".
- Fix:
  - The scenario is an explicit choice shown before scanning. Defaults: email → `closing_email`, phone → `phone_change`.
    Update the server defaults accordingly.
  - Engine wording per scenario and identifier type:

    | Scenario | Phrase used for the identifier |
    |---|---|
    | `graduation` | "your university address" |
    | `leaving_job` | "your work address" |
    | `closing_email` | "this email address" |
    | `moving_country` | "this address" / "this number" by identifier type |
    | `phone_change` | "your old number" |

  - The engine rejects impossible combinations with exit 2: `phone_change` with email; `graduation`,
    `leaving_job` or `closing_email` with phone. `moving_country` accepts both. The API returns a clear 400; the
    UI offers only valid scenarios for the chosen identifier type.
- Tests: every scenario × identifier type; no output for a non-graduation scenario contains "university".

### 2d. 53 (v0.1) versus 44 (v0.2) — synthetic regression (issue 5)

- `tests/regression/v01_classifier.py`: a faithful Python port of the v0.1 email classifier from
  `git show v0.1:static/index.html` (catalog regexes, sender-only matching for email, the `MAILCODE` rule for unknown
  senders, **display-name-based ids** for unknown senders).
- `tests/regression/corpus_v01_v02.json`: invented senders only (`example.org`, `example.com`, real company names as
  senders), with labelled cases for each expected difference:
  1. one unknown domain with several display names (v0.1 counts each; v0.2 merges by domain);
  2. free-mail people with account words in the subject (v0.1 counts; v0.2 ignores as personal);
  3. self-sent mail (v0.2 drops);
  4. brand alias domains (merged after 2a);
  5. ambiguous names now matched strictly (D5);
  6. Re:/Fwd: subjects and other text discarded by the sanitiser (V2);
  7. a year on its own in a subject (V3);
  8. unknown senders without account signals (both ignore).
- `tests/regression/test_v01_v02.py`: runs the corpus through the v0.1 port and the v0.2 pipeline (sanitiser + real
  engine), asserts each labelled outcome, and prints a table: difference category → v0.1 count → v0.2 count.
  Put the table in your report.
- Privacy-safe counts for the live scan, shown as one line under the dashboard: `ignored_personal`,
  `ignored_unmatched` (engine, existing), `dropped_self_sent` (server, live scans only) and `merged_duplicates`
  (engine, additive field: items that joined an account through a catalog alias or the same registrable domain).

### 2e. Why many accounts are high (brief analysis only — no weight changes)

Using synthetic data, show the factor breakdown that puts typical unknown services in the high band (for example an
unknown sender with a welcome email in the last 90 days: 50·30 + 50·25 + 50·20 + 30·10 + 100·10 + 100·5 = 5,550
hundredths → 56, high). Put one short paragraph in the report that I can use in the presentation Q&A. **Do not
change weights or values, and do not propose new ones in code.** Do this last, only if time remains.

## 3. Scenarios, identifier and provider help

- Identifier type → identifier → scenario (valid options only) → retirement date are the first controls. Changes
  update the countdown (section 1) and are sent with every analysis.
- **Provider-specific app-password help**, only for the verified address's provider:
  - Gmail: Google Account → Security → 2-Step Verification → App passwords.
  - iCloud: account.apple.com → Sign-In and Security → App-Specific Passwords.
  - Yahoo: Account security → Generate app password.
  - Outlook/Hotmail/Live: Microsoft may no longer allow app passwords for IMAP on personal accounts, so scanning may
    fail. Do not promise it works.
  - inbox.lv: enable IMAP in settings; use an app password if offered.
- Phone identifiers: explain that numbers cannot be scanned directly and offer the SMS backup import.

## 4. Account model in the UI

- **Status dropdown** with six statuses (Pending, In progress, Migrated, Account closed, Unrelated, Needs manual
  check). Because `PUT …/states` replaces the whole map, the page always sends the **complete** current map.
- **Two toggles** per account: "I use this account" (`confirmed_active`) and "It uses this address/number for login
  or recovery" (`confirmed_dependency`). These are the only way an account becomes "confirmed".
- **Per-identifier persistence:** statuses and toggles are mirrored in `localStorage` under
  `moveout:v2:<SHA-256 hex of the normalised identifier>` (Web Crypto), keyed by account id. Sample data uses
  `moveout:demo:` and never mixes with real data. When an analysis arrives for the same identifier, stored states are
  sent as `user_states`, so progress survives a reload and a rescan. Imports without an identifier are not
  persisted (say so in the UI). Store **only** statuses and toggles.
- A "Forget saved progress for this identifier" button clears that key.
- **Update the V8 pill**, which now becomes inaccurate: "Analysed on this computer · only your migration progress is
  saved, in this browser".

## 5. Verification and access badges

- Exactly one verification badge after verification: green **"Ownership verified (email code)"** for `email_otp`;
  amber **"Simulated verification — ownership not proven (development mode)"** for `simulated`.
- After a successful inbox scan, a separate neutral badge: **"Mailbox access: used once for this scan, not stored"**.
- The verification state stays visible in the dashboard header for the whole session.

## 6. Evidence-based wording (issue 8)

- "Confirmed" appears only when the user set the matching toggle.

  | Engine value | Label | One-line meaning |
  |---|---|---|
  | `potential` | Possible account | "Emails or texts suggest an account here." |
  | `breach_history` | Seen in a data breach | "This address appeared in a breach of this service." |
  | `confirmed_active` | You confirmed you use it | "You marked this account as yours." |
  | `confirmed_dependency` | You confirmed it relies on this address | "You marked this address as used for login or recovery." |

- Dashboard total: "**N potential accounts found** — based on the messages scanned; some accounts may be missing."
- Engine explanations describe evidence ("Login or reset codes were sent to this address: 3 messages, last on
  2 Nov 2026"), not conclusions. Update engine templates where needed, with C++ tests.
- A test scans engine output and UI strings: "confirmed"/"confirms" appear only in user-confirmed labels and in
  explanations produced because a toggle is set.

## 7. Privacy and security — decisions on the Phase 2 limitations, plus hardening

| # | Item (source) | Decision for Phase 3 |
|---|---|---|
| 1 | Per-IP rate limits missing on `/api/inbox` and `/api/breaches` (Phase 2 §6) | **Fix.** 10 per 10 min per IP for inbox, 20 per 10 min for breaches; also limit `/api/plan` and `…/settings`; test each. |
| 2 | Page loads Google Fonts (Phase 2 §6) | **Fix.** Remove it; system font stack with "Hanken Grotesk" first. The page must work offline. |
| 3 | Browser tokens use a non-cryptographic hash; collisions possible (Phase 2 §6) | **Fix.** Use Web Crypto SHA-256 over `salt + value`, letters-only encoding, with a random salt stored in `localStorage` (`moveout:v2:salt`) so tokens stay stable across reloads. If `crypto.subtle` is unavailable, refuse the import with a clear message (no weak fallback). |
| 4 | Personal names inside service subjects or SMS bodies can reach the engine (Phase 2 §6) | **Document** as a limitation for v0.2. Data stays on this computer and the engine never stores it. Roadmap: engine-exported signal vocabulary so Python can keep only signal words. |
| 5 | Person's display name at a non-free domain kept unless it repeats the mailbox name (Phase 2 §6) | **Document.** No new heuristic now (risk of breaking service matching before the demo). |
| 6 | Unknown-sender subjects kept because the engine needs them (Phase 2 §6) | **Accepted by design.** Document. |
| 7 | `MOVEOUT_SECRET` random per start, so stream keys change after a restart (Phase 2 §6) | **Document and warn:** one startup log line "MOVEOUT_SECRET not set: anonymous sender keys reset on restart" (no secret printed); recommend setting it in `.env`. |
| 8 | App password grants broad access; plain HTTP on localhost; single user (Phase 2 §6) | **Document.** Startup warning if the host is not loopback while dev mode is on. |
| 9 | Outlook app-password support uncertain (Phase 2 §6) | **Document** in the UI help text (section 3). |
| 10 | Built-in free-mail fallback list in `settings.py` (Phase 2 §1) | **Test** that it equals `config/services.json → personal_domains`, so the two cannot drift. |
| 11 | XSS: account names come from sender names and domains an attacker controls | **Fix.** Render API values only with `textContent` or one escaping helper; no `innerHTML` with unescaped data. Test with a sender named `<img src=x onerror=alert(1)>`. |
| 12 | No security headers | **Fix.** On every response: `Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY`, and `Cache-Control: no-store` on `/api/`. Move inline scripts to `static/app.js` with **no inline event handlers**; styles may stay inline or move to `static/app.css`; serve with `StaticFiles`. |
| 13 | Session token storage | **Keep in JavaScript memory only**; static test that it is never written to `localStorage`/`sessionStorage`. |
| 14 | Error messages | Never echo user input (addresses, subjects, sender names); test. |

## 8. Dashboard redesign (issue 6)

Keep the yellow / black / white identity and the existing tone. Single page, responsive (375 px phone to a 1920 px
projector), keyboard accessible, visible focus, no layout jumps, readable from the back of a room.

**Top to bottom:**

1. **Header:** "MoveOut" and "Leave your identifier. Not your security."; verification badge; synthetic-data banner
   when applicable.
2. **Setup bar:** identifier type → identifier → scenario → retirement date, with the live countdown in a large yellow
   block.
3. **Action panel:** email verification steps or SMS import; provider help; scan buttons; breach-check badge
   (Not run / No breaches found / N breaches found / Unavailable); mailbox-access badge after a scan.
4. **Summary cards** (wrap on small screens): Potential accounts · Critical unresolved · High unresolved ·
   Progress % · Days left · Pace per week (hidden when `null`).
5. **Risk distribution bar:** one stacked horizontal bar (critical, high, medium, low) with counts and a legend;
   text labels as well as colour.
6. **Next action** callout from `next_action`.
7. **Account list:** filter chips (All, Critical, High, Medium, Low, Unresolved, Resolved), a search box, and two
   sections: **Needs action** (unresolved, `priority_rank` order) and **Resolved**.
   Collapsed card: name, level badge, score `/100`, confidence label, evidence chips ("Email ×3 · last 2 Nov",
   "SMS code", "Breach 2019"), status dropdown.
   Expanded card: six small bars (factor points out of its weight) with explanations; recommendation; `how`;
   "Open site" link when `url` exists; the two toggles.
8. **Footer:** disclaimer, the counts line from 2d, "Heuristic prototype — not a validated risk model."

States: loading (with a clear message during the scan), empty, error (server message, no fallback), success.
Buttons are disabled while a request runs.

## 9. Tests

| Area | Must cover |
|---|---|
| C++ | empty evidence accepted; scenario × identifier wording and invalid combinations; alias dedup and `merged_duplicates`; ordering by score across levels; evidence-based templates; forbidden-word check on templates |
| `tests/test_plan_settings.py` | `/api/plan` for future, past and `null` deadlines; `…/settings` re-runs on stored evidence (`fetch_headers` still called once); owner rules (wrong owner → 404); rate limits; invalid combinations → 400 |
| `tests/test_dedup_aliases.py` | each alias family → one account; no domain in two catalog entries |
| `tests/test_ordering.py` | API accounts in rank order; unresolved before resolved; critical before high |
| `tests/test_scenarios.py` | wording per scenario; no "university" outside `graduation`; new defaults; invalid combos rejected |
| `tests/regression/test_v01_v02.py` | labelled corpus outcomes and the printed table |
| `tests/test_wording.py` | "confirmed" only in user-confirmed contexts; total uses "potential"; updated pill text |
| `tests/test_security_headers.py` | headers on `/`, static files and `/api/*`; `no-store` on API |
| `tests/test_xss.py` | malicious display names stay text in API output; static check of `app.js` for unescaped `innerHTML` with API data |
| `tests/test_rate_limits.py` | per-IP limits on inbox, breaches, plan, settings |
| `tests/test_persistence_rules.py` | static checks: session token never stored; storage keys use the SHA-256 namespace; demo namespace separate; Web Crypto used for tokens with no weak fallback |
| `tests/test_settings_lists.py` | built-in free-mail list equals `personal_domains` |
| Existing | all Phase 2 tests still pass (update only where shapes or defaults changed, keeping every security property) |

## 10. Acceptance criteria (prove each by running it)

1. `engine\build.bat` with zero warnings from our code; `build\moveout_tests.exe` 0 failures (summary line).
2. `python -m pytest -q` passes (summary line); each test-table row exists; the known warning is the only one.
3. Root causes for 2a–2c in the report; the 2d table; the 2e paragraph if done.
4. Server starts; tell me what to check in the browser console (no CSP violations or errors on load, sample import
   and dev-mode verification).
5. With the network off (dev mode, sample data), the page renders correctly with system fonts.
6. The countdown appears immediately after picking a date, and changes after a scan without rescanning.
7. Critical before high in **Needs action**; resolved accounts in their own section.
8. A non-graduation email scenario never mentions a university.
9. Statuses survive a reload and a rescan of the same identifier; "Forget saved progress" clears them.
10. `CLAUDE.md` sections 7, 9, 10, 11 and 12 updated (new endpoints, defaults, scenario rules, `merged_duplicates`,
    limitations decisions). No other `CLAUDE.md` changes.
11. One commit: `phase 3: scenarios, dedup, ordering, wording, hardening, dashboard`. Do not tag.

## 11. My manual check — prepare it

A numbered click-through (about 10 steps) for: choose identifier type, scenario and date (countdown appears) →
dev-mode verification (amber badge) → live iCloud scan → reading the dashboard → changing statuses and toggles →
reload → progress persisted. Say what I should see at each step, and how to compare the new totals with 44 and 53
using the counts line.

## Rules

- The engine decides scores, levels, ranks, days, progress and recommendations; the page only displays them.
- Do not change IMAP behaviour, OTP rules, session lifetime, the sanitiser's guarantees or risk weights and values.
- No new Python or JavaScript dependencies, no CDN, no frameworks.
- Budget about 75 minutes. If time runs short, finish in this order: 2c, 2b, 1, 6, section 7 items 11–12 and 1–3,
  2a, 4, 5, 8, 2d, 2e. Keep the dashboard clean and working rather than complete; never skip tests.
- **Never claim a test passed or a command worked unless you ran it and saw the output.**

## When you finish — report, then STOP

Reply with:

1. Root causes and fixes for issues 1–4, the 2d table and the 2e paragraph (if done).
2. Status of every row in the section 7 table.
3. Files created and changed, one line each; engine and contract changes listed separately.
4. Every acceptance command with its real output (summary lines verbatim) and exit code.
5. My manual click-through (section 11).
6. Deviations, open questions and proposals for Phase 4.
7. The commit hash.

Then **stop and wait for my approval before starting Phase 4.**
