# Risk model

**Heuristic prototype, not a validated risk model.** The weights express a judgement about which dependencies matter
most when an identifier is retired; they have not been calibrated against incident data. The C++ engine applies them
exactly; every value lives in `config/risk_weights.json` and can be changed without recompiling.

## Question the score answers

"If someone else controlled this email address or phone number tomorrow, how much damage could they do through this
account?" A high score means: move this account first.

## Factors

All values are integer hundredths (0–100). Weights are integers that sum to 100.

| Factor | Weight | Values | Unknown |
|---|---:|---|---:|
| Recovery dependency | 30 | user confirmed it relies on the identifier 100 · login or reset codes seen 90 · only newsletters 20 | 50 |
| Sensitivity | 25 | email and cloud, bank, identity 100 · payments 90 · messaging, work and productivity (`developer`) 70 · social 60 · shopping, travel, games and media 40 | 50 |
| Financial impact | 20 | bank, payments 100 · shopping 50 · travel 40 · others 20 | 50 |
| Breach exposure | 10 | checked: breach with passwords 100 · without passwords 60 · no breach 0 | 30 (not checked or unavailable) |
| Recency | 10 | last non-breach evidence ≤ 90 days 100 · ≤ 365 days 60 · older 30 | 50 (undated) |
| Uncertainty | 5 | 100 if the service is not in the catalog or all its evidence is weak · otherwise 0 | — |

Levels: **Critical ≥ 70**, **High 50–69**, **Medium 30–49**, **Low < 30**.

## Exact integer arithmetic

```
points_hundredths = weight × value_hundredths
score             = (Σ points_hundredths + 50) / 100      (integer division = round half up)
```

No floating point is used for scores or levels. Displayed points are `points_hundredths / 100`; they add up to the
score within ±1 (tested).

## Golden examples (tested in C++ and through the API)

| Case | Values (rec, sens, fin, breach, recency, unc) | Calculation | Score |
|---|---|---|---|
| Revolut, a code email last week, no breach check | 90, 100, 100, 30, 100, 0 | 2700 + 2500 + 2000 + 300 + 1000 + 0 = 8500 | **85 critical** |
| Unknown "NovaPay", one code SMS | 90, 50, 50, 30, 100, 100 | 2700 + 1250 + 1000 + 300 + 1000 + 500 = 6750 | **68 high** |
| Spotify, one welcome email two years ago | 50, 40, 20, 30, 30, 0 | 1500 + 1000 + 400 + 300 + 300 + 0 = 3500 | **35 medium** |

## The uncertainty principle: unknown raises risk

When MoveOut cannot tell, it scores the account as "could matter" rather than "probably fine". An unknown sender
with one recent welcome mail gets recovery 50, sensitivity 50, financial 50, breach 30, recency 100, uncertainty 100
→ 5550 → **56, high**. That is why many unknown services land in *High*: the model would rather ask you to look than
stay silent about something it cannot classify.

Two consequences, both intended:

- **Low is impossible while breach history is unknown.** The lowest possible score without a breach check is 31
  (newsletter-only catalog service in a 40/20 category, older than a year: recovery 20, sensitivity 40, financial 20,
  breach 30, recency 30, and uncertainty 100 because newsletter evidence is weak → 600 + 1000 + 400 + 300 + 300 + 500
  = 3100 → 31). Only a breach check that finds nothing (breach 0) can bring such an account below 30 (2800 → 28, as
  for Steam and Discord in the email demo). The email demo therefore shows all four levels only after
  "Check breaches (synthetic)".
- **Confirming an account raises its score** (recovery 100), because a confirmed dependency is the most important
  thing to move.

## What the score never depends on

- **Migration status.** Marking an account migrated or closed changes only status, ranks, progress and pace, never the
  score (decision D1). An old account that still exists keeps its risk until it is really dealt with.
- **Message content beyond signals.** The engine sees masked subjects only to detect signal words (code, reset,
  verify, welcome, receipt, newsletter); it never reads message bodies.

## Evidence strength (confidence, not score)

Items are grouped into streams by `(source, sender)`. A stream's strength is its strongest item plus 0.05 per
additional item (at most +0.10, capped at 0.95). Independent streams combine by noisy-OR, capped at 0.95. Item
strengths: code or reset 0.90 · verify or welcome 0.70 · receipt or order 0.60 · catalog sender with no signal 0.40
· newsletter 0.30 · breach record 0.80. Bands: ≥ 0.80 high, ≥ 0.50 medium, otherwise low. Repeated mail from one
sender cannot push confidence above the stream cap.

## Changing the model

Edit `config/risk_weights.json`. The engine refuses to start (`ConfigError`, exit 3) if the weights do not sum to 100,
a value is outside 0–100 or the level thresholds are not strictly descending. Reports print the weights and
thresholds that were actually loaded. Validating the weights against real incidents is on the
[roadmap](roadmap.md).
