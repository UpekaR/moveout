# Live demo script (3–4 minutes)

Everything below uses synthetic data for the invented person Alex Demo. Prepare before the talk:

- `engine\build.bat` done; `tools\start_demo.ps1` started; browser open at http://127.0.0.1:8000.
- Optional: network unplugged, to show it works offline.
- Fallback files ready: `docs/screenshots/*.png` and a PDF printed from the demo report.

## Script

| Time | Do | Say |
|---|---|---|
| 0:00 | Show the page (it opened the email demo by itself). Point at the striped banner. | "When you graduate or change your number, services keep sending login codes to the old one. MoveOut finds those dependencies before you lose it. This is synthetic data: the banner stays on every screen." |
| 0:30 | Point at the summary: 37 potential accounts, Critical 4, High 18, Medium 15. | "120 invented emails, 37 potential accounts. 'Potential': it reads headers, not mail bodies, and it never claims to find everything." |
| 0:50 | Click "Check breaches (synthetic)". Low now shows 2. | "Breach history changes the score. Before a breach check the model cannot rule out exposure, so nothing goes below Medium; after it, two old newsletter accounts drop to Low." |
| 1:15 | Expand Revolut. Show the six bars and the explanations. | "Every score is explainable: six weighted factors, integer arithmetic in C++. Codes were sent to this address, it's a bank, so it is critical. The guidance is marked 'General guidance' when we do not have a verified path." |
| 1:45 | Set Revolut to "In progress", Spotify to "Migrated". Progress updates. | "Status never changes the score; it changes progress and what to do next. The engine re-runs on stored evidence, no rescan." |
| 2:10 | Click "HTML (print to PDF)", open it, show page 1 and the appendix. | "The report is written entirely by the engine. It never contains the address being retired, and it warns that it is a sensitive document." |
| 2:40 | Exit demo, choose "Phone SMS", start. 32 accounts. | "Phone numbers are recycled by carriers. The same engine, different wording: 'your old number'." |
| 3:10 | (Optional) Switch to live mode and show the verification hint. | "Live mode verifies inbox access with an emailed code. In development mode the code is simulated and the page says it does not prove ownership." |
| 3:30 | Close. | "Leave your identifier. Not your security." |

## Fallback path

- **Engine missing or server error** → show `docs/screenshots/dashboard-email-demo.png`,
  `account-card-factors.png`, `phone-demo.png`, then the printed PDF.
- **Browser blocks the download** → open a report generated earlier: in PowerShell,
  `Get-Content demo\demo_request.json | build\moveout_engine.exe --config-dir config --format html > $env:TEMP\report.html`.
- **Live scan fails (network, provider)** → skip it; the demo covers every feature with synthetic data.

## Likely questions

**Why are so many accounts High?**
Unknown is scored as "could matter". A service MoveOut cannot classify, with a recent welcome mail, scores 56: the
model would rather ask you to look than stay quiet. The weights are a heuristic prototype, not a validated model.

**Can MoveOut read my emails?**
It reads message headers (sender, subject, date) once, through an app password you create, and discards the password.
Subjects from people are discarded and digits in the rest are masked before analysis; message bodies are never read; nothing is stored on disk.

**What does simulated verification mean?**
Without a mail server, development mode prints the code in the terminal of the same computer. It only works from
localhost and is labelled everywhere as simulated; it does not prove ownership. Even a real emailed code only shows
that you can read the inbox, not that you legally own the address.

**Why C++?**
The course is about object-oriented programming in C++, and it fits the job: a small, deterministic engine with no
network access that receives sanitised JSON and makes every decision, with exact integer scoring and clear class
boundaries (abstract evidence and risk factors, a report factory, RAII timing).

**What would make this production-ready?**
OAuth with read-only header scopes instead of app passwords, live-tested SMTP and breach integrations, a validated
risk model, HTTPS and a multi-user threat model, and a larger catalog with verified domains and instructions.
