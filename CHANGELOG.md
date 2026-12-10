# Changelog

All dates 10 December 2026. Tags: `v0.1`; `v0.2` will be tagged after the final review.

## v0.2 (Phase 5): print layout, identifier-specific guidance, catalog, security review, documentation

- **Print layout.** The HTML report no longer uses a fixed footer that covered content. Page furniture moved to
  `@page` margin boxes (footer, "Page N of M", synthetic marking at the top of every page). Nothing is clipped:
  explicit column widths, wrapping everywhere, repeated table headers, rows and account blocks that do not split, the
  appendix on a new page, and colours that stay distinct in greyscale. A print check (`tools/check_print.py`, Edge
  headless + pypdf) confirms that every account, explanation, method line and the disclaimer reach the PDF.
- **Identifier-specific guidance.** `how` in the catalog became `how_email` / `how_phone`. Precise paths are kept only
  where known to be correct; otherwise the engine writes generic guidance, flagged as `how_is_generic` and labelled
  "General guidance" on the page and in reports. Email mode never mentions phones, and phone mode never mentions an
  email address (tested for every service).
- **Catalog.** 18 services added with verified domains only (Slack, Notion, Zoom, Canva, Credly, Udemy, Coursera,
  Duolingo, OpenAI, WordPress.com, WordPress.org, Adobe, Dropbox, Netflix, Finnair, Turkish Airlines, Airbnb,
  Ryanair). Common-word names match by domain only. Existing categories only; `developer` is shown as "work and
  productivity".
- **Breach merge.** A breach of a site not in the catalog joins the unknown email account of the same registrable
  domain, on an exact match only; uncertain domains (unlisted multi-part suffixes, shared hosting) stay separate.
- **Security review.** `docs/security.md`, `tools/check_repo_privacy.ps1` (prints names and hashes only), report
  files ignored by Git, a limitation line on indirect identification in every report, and the demo banner now stays on
  screen while scrolling.
- **Documentation.** New README, architecture, UML, OOP mapping with checked line numbers, risk model, Windows setup,
  roadmap, demo script and synthetic screenshots; `tests/test_docs.py` keeps them consistent with the code.
- Risk weights, values, thresholds and the golden scores 85 / 68 / 35 are unchanged.

## Phase 4: reports and offline demo

- Markdown and HTML reports with the same ten sections, written by the engine through `ReportFactory`; downloads
  with `SYNTHETIC-` filenames for demo data; the CLI gains `--format json|markdown|html`.
- Offline demo mode: 120 invented emails, 43 invented texts, 3 synthetic breaches, started with
  `tools\start_demo.ps1`; demo and live data never mix.
- Verification wording: "Inbox access verified by email code", never "ownership verified". CSP without
  `'unsafe-inline'` for styles.

## Phase 3: scenarios, deduplication, dashboard

- Five scenarios with fitting wording, deadlines and weekly pace; brand-family deduplication through catalog domains;
  engine-ordered "Needs action" and "Resolved" lists; six migration statuses and two confirmations; salted-hash
  progress in the browser; HTTPS-only links; the dashboard with summary cards and the risk bar.

## Phase 2: Python and engine integration

- The server calls the engine through stdin/stdout for imports and live scans; `sanitize.py` removes addresses and
  numbers and masks digits; an in-memory analysis store with a 30-minute sliding expiry; IMAP host allowlist;
  simulated verification limited to localhost and clearly labelled.

## Phase 1: C++ engine

- Engine with discovery, six risk factors, exact integer scoring, migration planner, progress analyser,
  recommendations and reports; configuration in `config/`; self-written unit-test runner; golden fixtures 85 / 68 / 35.

## Phase 0: safety net

- Verified `.gitignore`, `backend/` layout, pytest security suite for the v0.1 flows, environment check script,
  `CLAUDE.md` with the review clarifications.

## v0.1: working prototype

- Email verification with a 6-digit code, live IMAP header scan, SMS (`.xml`) and MBOX import, a checklist with copy
  and clear. Classification and scoring lived in JavaScript (replaced by the engine in v0.2).
