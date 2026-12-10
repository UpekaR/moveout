# Move Out

Find every place your email address (or phone number) is used **before** you lose it, so nobody who inherits it can take over your accounts.

## How it works

1. **Email:** you enter your address and Move Out emails you a 6-digit code. Only after you enter the code are the scans unlocked, so nobody can look up someone else's address.
   - **Check data breaches:** lists the sites where the address appears in leaked databases (Have I Been Pwned API).
   - **Scan inbox:** reads only the *sender, subject and date* of your newest emails over IMAP, and finds sign-up, verification and security emails from services.
2. **Phone number:** no service can list the accounts behind a number, so Move Out reads the login codes in an SMS backup file (from "SMS Backup & Restore" on Android). This runs entirely in the browser.
3. Every account is ranked **Critical / High / Medium** by how easily someone could take it over, with steps for moving it and a progress tracker.

## Security design

- Code: 6 digits, stored only as an HMAC hash, valid for 10 minutes, burned after 5 wrong tries, single use.
- Rate limits: 1 code per 30 s and 3 per 10 min per address; per-device limits on sending and verifying.
- After verifying, a random session token is valid for 30 minutes.
- **Scans always use the address stored in the session, never one sent by the browser**, so you can only scan an address whose inbox you showed you can read. The emailed code shows inbox access, not legal ownership; in development mode (no SMTP) verification is only simulated and proves nothing.
- The inbox scan logs in as that same verified address, downloads headers only (no message bodies) and does not keep the app password.
- Nothing is written to disk. Codes, sessions and limits live in memory and disappear when the server stops.

## Run it (Windows, macOS or Linux)

You need Python 3.10 or newer.

```bash
cd move-out
python -m venv .venv
# Windows:      .venv\Scripts\activate
# macOS/Linux:  source .venv/bin/activate
pip install -r requirements.txt
uvicorn backend.server:app --reload
```

Open **http://localhost:8000**.

### Dev mode (no setup)

Without a `.env` file the server runs in **dev mode**: the verification code is printed in the terminal instead of emailed. Good for testing alone.

### Real emails (for the class demo)

1. Make a Gmail account for the project, turn on 2-step verification, then create an **app password** at https://myaccount.google.com/apppasswords.
2. Copy `.env.example` to `.env` and fill in `SMTP_USER`, `SMTP_PASS` (the app password) and `SMTP_FROM`.
3. Restart the server. Codes now arrive by email.

### Breach check (optional)

Get a key at https://haveibeenpwned.com/API/Key (paid, about $4 a month) and put it in `HIBP_API_KEY`. Without it the button explains that the check is off.

### Inbox scan

For Gmail, the person scanning their inbox needs their **own** app password (2-step verification must be on). Outlook, Yahoo, iCloud and inbox.lv addresses are detected automatically.

## Demo script

1. Switch to **Email address**, type your address and click **Send code**.
2. Show the email arriving, enter the code. The badge turns green: *Inbox access verified (email code)*.
3. Click **Check data breaches**, then **Scan inbox**. The dashboard fills with the places your address is used, ranked by risk.
4. Tick a few accounts as moved and watch the progress bars.
5. Switch to **Phone number** and click **Load sample data** to show the SMS side.

## Known limits

- Detection matches known sender names and wording, so some services can be missed or misread.
- The breach check only finds sites that were breached.
- iPhone does not allow exporting SMS easily, so the phone scan is Android-only.
- Next version: "Sign in with Google" (OAuth) instead of app passwords, and an Android companion app for one-tap SMS scanning.
