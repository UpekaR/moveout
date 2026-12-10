# Demo data

All data in this folder is invented for demonstrations. People use example.org/example.com addresses
(or clearly invented `.demo` names on free-mail domains, to show that personal mail is never counted as an account).
Real company names appear only as message senders. The three breach records describe real, publicly listed
breaches of catalog services (LinkedIn 2012, Facebook 2019, Twitter 2021); they are not linked to any real person.

| File | Content |
|---|---|
| `demo_inbox.json` | about 120 email headers (`from`, `subject`, `days_ago`) for the invented person Alex Demo (`alex.demo@example.org`) |
| `demo_sms.json` | about 40 text messages (`sender`, `body`, `days_ago`); the former page sample moved here |
| `demo_breaches.json` | 3 breach records in the HIBP shape (`Name`, `Title`, `Domain`, `BreachDate`, `DataClasses`) |
| `demo_request.json` | a valid engine request with a fixed `today`, for the CLI: `Get-Content demo\demo_request.json \| build\moveout_engine.exe --config-dir config --format html > report.html` |

Dates are computed when the demo loads (`today − days_ago`), so the demo stays current. Codes in the messages are
realistic digits; the normal sanitiser masks them exactly as it masks real data. The server reads this folder only
through `POST /api/demo/start` and `POST /api/demo/{id}/breaches`; synthetic data is never accepted from a client.
