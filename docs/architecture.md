# Architecture

MoveOut has three parts with one direction of trust: the **browser** shows results, the **Python server** handles
verification, scanning and the privacy boundary, and the **C++ engine** makes every security decision. The engine
receives only sanitised evidence on stdin and never touches the network.

## Components

```mermaid
flowchart LR
    subgraph Browser["Browser (static/)"]
        UI["index.html + app.js<br/>dashboard, statuses, downloads"]
        LOCAL["local SMS / MBOX parsing<br/>digits masked before upload"]
    end
    subgraph Server["Python server (backend/)"]
        API["server.py<br/>OTP, sessions, rate limits, IMAP, HIBP"]
        SAN["sanitize.py<br/>privacy boundary"]
        STORE["analysis_store.py<br/>in-memory, 30-min expiry"]
        DEMO["demo.py<br/>synthetic data from demo/"]
        CLIENT["engine_client.py<br/>subprocess, stdin/stdout"]
    end
    subgraph Engine["C++ engine (engine/)"]
        DISC["Discovery + ServiceCatalog"]
        RISK["RiskEngine (6 RiskFactor classes)"]
        PLAN["MigrationPlanner, ProgressAnalyzer,<br/>RecommendationEngine"]
        REP["ReportFactory: JsonReport,<br/>MarkdownReport, HtmlReport"]
    end
    CFG[("config/services.json<br/>config/risk_weights.json")]
    MAIL[("Mail provider IMAP<br/>(allowlisted hosts)")]
    HIBP[("Have I Been Pwned<br/>(optional key)")]

    UI -- "HTTP JSON (same origin)" --> API
    LOCAL --> API
    API --> SAN --> STORE
    DEMO --> SAN
    STORE --> CLIENT -- "stdin: sanitised JSON" --> DISC
    DISC --> RISK --> PLAN --> REP
    REP -- "stdout: analysis + reports" --> CLIENT
    CFG --> DISC
    CFG --> RISK
    API -. "headers only, once" .-> MAIL
    API -. "verified address only" .-> HIBP
```

The browser talks only to its own server (CSP `connect-src 'self'`). The server is the only part that reaches the
network, and only for SMTP (codes), allowlisted IMAP hosts and HIBP; the demo path needs none of them.

## Data flow of a live scan

```mermaid
sequenceDiagram
    actor U as User
    participant B as Browser (app.js)
    participant S as server.py
    participant Z as sanitize.py
    participant A as analysis_store.py
    participant E as moveout_engine (C++)
    U->>B: enter address
    B->>S: POST /api/start
    S-->>U: 6-digit code by email (or terminal, simulated, localhost only)
    B->>S: POST /api/verify (code)
    S-->>B: session token (memory only)
    B->>S: POST /api/inbox (app password)
    S->>S: IMAP login, read headers, discard password
    S->>Z: sanitise each header (drop self, mask digits, key people by HMAC)
    Z->>A: store sanitised evidence only
    A->>E: stdin JSON (no address, no codes, no subjects of people)
    E-->>A: accounts, scores, plan, reports
    A-->>B: analysis (no raw headers)
    U->>B: change status
    B->>S: PUT /api/analysis/{id}/states
    S->>E: re-run on stored evidence (no rescan)
    B->>S: GET /api/analysis/{id}/report?format=html
    S-->>B: attachment, no-store (engine-written HTML)
```

Every arrow into the engine passes `sanitize.assert_engine_safe` first; a violation stops the run before the
subprocess starts. Imports (SMS `.xml`, MBOX) take the same path from step "sanitise" onwards, after the browser has
parsed and masked the file locally. The demo endpoints feed `demo/*.json` through the same sanitiser functions.

## Responsibilities

| Layer | Owns | Never does |
|---|---|---|
| Browser | parsing local files, masking digits, showing results, status changes, downloads | classify, score or rank; call external services |
| Python | OTP, sessions, rate limits, IMAP header scan, HIBP, sanitising, storing evidence for 30 minutes, choosing the report format | re-implement any risk rule; log content; write files |
| C++ engine | discovery, deduplication, the six risk factors, levels, ranks, deadlines, progress, recommendations, guidance, every word of the reports | network, disk writes, reading anything but `config/` and stdin |

## Engine contract

One JSON request on stdin, one JSON response on stdout, exit codes 0 / 2 (validation) / 3 (configuration) / 1
(internal). The full schema is in `CLAUDE.md` section 7. The class structure is in [uml.md](uml.md).
