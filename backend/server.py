"""Move Out - verification server.

Flow:
  1. POST /api/start   {email}         -> emails a 6-digit code (or prints it in dev mode)
  2. POST /api/verify  {email, code}   -> returns a short-lived session token
  3. With the token (Authorization: Bearer <token>):
       GET  /api/breaches               -> sites where the verified email appeared in data breaches (HIBP)
       POST /api/inbox  {app_password}  -> sign-up / security email headers from the verified inbox (IMAP)

The scan endpoints always use the email stored in the session, never one sent by the client,
so a person can only ever scan an address they proved they own.
Nothing is written to disk: codes, sessions and rate limits live in memory.

Run:  uvicorn backend.server:app --reload    then open http://localhost:8000
"""
import email
import hashlib
import hmac
import imaplib
import json
import os
import re
import secrets
import smtplib
import time
import urllib.error
import urllib.parse
import urllib.request
from email.header import decode_header, make_header
from email.message import EmailMessage
from email.utils import parsedate_to_datetime
from pathlib import Path

from fastapi import FastAPI, Header, HTTPException, Request
from fastapi.responses import FileResponse
from pydantic import BaseModel

BASE = Path(__file__).resolve().parent.parent  # project root (server lives in backend/)


def load_env(path: Path) -> None:
    """Tiny .env reader so no extra package is needed."""
    if not path.exists():
        return
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, val = line.split("=", 1)
        os.environ.setdefault(key.strip(), val.strip().strip('"').strip("'"))


load_env(BASE / ".env")

SECRET = (os.environ.get("MOVEOUT_SECRET") or secrets.token_hex(32)).encode()
SMTP_HOST = os.environ.get("SMTP_HOST", "")
SMTP_PORT = int(os.environ.get("SMTP_PORT", "587"))
SMTP_USER = os.environ.get("SMTP_USER", "")
SMTP_PASS = os.environ.get("SMTP_PASS", "")
SMTP_FROM = os.environ.get("SMTP_FROM", SMTP_USER)
HIBP_KEY = os.environ.get("HIBP_API_KEY", "")
DEV = not SMTP_HOST  # no mail server configured -> print codes in the terminal

CODE_TTL = 10 * 60        # code valid for 10 minutes
SESSION_TTL = 30 * 60     # access valid for 30 minutes after verifying
MAX_TRIES = 5             # wrong guesses before the code is burned
INBOX_LIMIT = int(os.environ.get("INBOX_LIMIT", "5000"))  # newest messages to read
EMAIL_RE = re.compile(r"^[^@\s]{1,64}@[^@\s]+\.[A-Za-z]{2,}$")

codes: dict = {}     # email -> {"h": hash, "exp": t, "tries": n}
sessions: dict = {}  # token -> {"email": e, "exp": t}
buckets: dict = {}   # rate-limit key -> [timestamps]

app = FastAPI(title="Move Out", docs_url=None, redoc_url=None)


# ---------- helpers ----------
def now() -> float:
    return time.time()


def norm(addr: str) -> str:
    return (addr or "").strip().lower()


def code_hash(addr: str, code: str) -> str:
    return hmac.new(SECRET, f"{addr}:{code}".encode(), hashlib.sha256).hexdigest()


def allow(key: str, limit: int, window: int) -> bool:
    t = now()
    hits = [x for x in buckets.get(key, []) if t - x < window]
    if len(hits) >= limit:
        buckets[key] = hits
        return False
    hits.append(t)
    buckets[key] = hits
    return True


def sweep() -> None:
    t = now()
    for d in (codes, sessions):
        for k in [k for k, v in d.items() if v["exp"] < t]:
            d.pop(k, None)


def client_ip(req: Request) -> str:
    return req.client.host if req.client else "?"


def session_email(authorization: str | None) -> str:
    sweep()
    token = (authorization or "").removeprefix("Bearer ").strip()
    s = sessions.get(token)
    if not s:
        raise HTTPException(401, "Your session has expired. Verify your email again.")
    return s["email"]


def send_code(to: str, code: str) -> None:
    if DEV:
        print(f"\n  [DEV MODE] Move Out code for {to}: {code}\n", flush=True)
        return
    msg = EmailMessage()
    msg["Subject"] = f"{code} is your Move Out code"
    msg["From"] = SMTP_FROM
    msg["To"] = to
    msg.set_content(
        f"Your Move Out verification code is {code}.\n\n"
        "It expires in 10 minutes. If you did not ask for this, you can ignore this email."
    )
    if SMTP_PORT == 465:
        with smtplib.SMTP_SSL(SMTP_HOST, SMTP_PORT, timeout=15) as s:
            s.login(SMTP_USER, SMTP_PASS)
            s.send_message(msg)
    else:
        with smtplib.SMTP(SMTP_HOST, SMTP_PORT, timeout=15) as s:
            s.starttls()
            s.login(SMTP_USER, SMTP_PASS)
            s.send_message(msg)


def hibp_lookup(addr: str) -> list:
    url = ("https://haveibeenpwned.com/api/v3/breachedaccount/"
           + urllib.parse.quote(addr) + "?truncateResponse=false")
    req = urllib.request.Request(url, headers={"hibp-api-key": HIBP_KEY, "user-agent": "MoveOut-student-project"})
    try:
        with urllib.request.urlopen(req, timeout=15) as r:
            data = json.loads(r.read().decode())
    except urllib.error.HTTPError as e:
        if e.code == 404:
            return []
        if e.code == 429:
            raise HTTPException(429, "The breach service is busy. Try again in a minute.")
        if e.code == 401:
            raise HTTPException(502, "The breach API key is not valid.")
        raise HTTPException(502, f"Breach service error ({e.code}).")
    except urllib.error.URLError:
        raise HTTPException(502, "Could not reach the breach service.")
    return [{"name": b.get("Name", ""), "title": b.get("Title", ""), "domain": b.get("Domain", ""),
             "date": b.get("BreachDate", ""), "classes": b.get("DataClasses", [])} for b in data]


IMAP_HOSTS = {
    "gmail.com": "imap.gmail.com", "googlemail.com": "imap.gmail.com",
    "outlook.com": "outlook.office365.com", "hotmail.com": "outlook.office365.com",
    "live.com": "outlook.office365.com", "yahoo.com": "imap.mail.yahoo.com",
    "icloud.com": "imap.mail.me.com", "me.com": "imap.mail.me.com",
    "inbox.lv": "mail.inbox.lv",
}


def dec(value: str | None) -> str:
    try:
        return str(make_header(decode_header(value or "")))
    except Exception:
        return value or ""


def fetch_headers(host: str, user: str, password: str, limit: int) -> list:
    """Read only From/Subject/Date headers of the newest messages. Bodies are never downloaded."""
    box = imaplib.IMAP4_SSL(host, timeout=30)
    try:
        box.login(user, password)
        for folder in ('"[Gmail]/All Mail"', "INBOX"):
            typ, _ = box.select(folder, readonly=True)
            if typ == "OK":
                break
        typ, data = box.search(None, "ALL")
        ids = data[0].split()[-limit:] if typ == "OK" and data and data[0] else []
        out = []
        for i in range(0, len(ids), 400):
            typ, resp = box.fetch(b",".join(ids[i:i + 400]), "(BODY.PEEK[HEADER.FIELDS (FROM SUBJECT DATE)])")
            for part in resp or []:
                if not isinstance(part, tuple):
                    continue
                msg = email.message_from_bytes(part[1])
                try:
                    when = parsedate_to_datetime(msg.get("Date")).isoformat()
                except Exception:
                    when = None
                out.append({"from": dec(msg.get("From")), "subject": dec(msg.get("Subject")), "date": when})
        return out
    finally:
        try:
            box.logout()
        except Exception:
            pass


# ---------- API ----------
class StartBody(BaseModel):
    email: str


class VerifyBody(BaseModel):
    email: str
    code: str


class InboxBody(BaseModel):
    app_password: str
    imap_host: str | None = None


@app.get("/api/config")
def config():
    return {"dev": DEV, "breaches": bool(HIBP_KEY), "inbox_limit": INBOX_LIMIT}


@app.post("/api/start")
def start(body: StartBody, request: Request):
    sweep()
    addr = norm(body.email)
    if not EMAIL_RE.match(addr):
        raise HTTPException(400, "That does not look like an email address.")
    if not allow("ip:" + client_ip(request), 10, 600):
        raise HTTPException(429, "Too many requests from this device. Wait a few minutes.")
    if not allow("gap:" + addr, 1, 30):
        raise HTTPException(429, "Please wait 30 seconds before asking for another code.")
    if not allow("mail:" + addr, 3, 600):
        raise HTTPException(429, "Too many codes for this address. Try again in 10 minutes.")
    code = f"{secrets.randbelow(10**6):06d}"
    codes[addr] = {"h": code_hash(addr, code), "exp": now() + CODE_TTL, "tries": 0}
    try:
        send_code(addr, code)
    except Exception as e:  # mail server problems should not leak details
        codes.pop(addr, None)
        print("Mail error:", repr(e), flush=True)
        raise HTTPException(502, "Could not send the email. Check the server's mail settings.")
    return {"ok": True, "dev": DEV, "expires_in": CODE_TTL}


@app.post("/api/verify")
def verify(body: VerifyBody, request: Request):
    sweep()
    addr = norm(body.email)
    if not allow("vip:" + client_ip(request), 30, 600):
        raise HTTPException(429, "Too many attempts from this device. Wait a few minutes.")
    entry = codes.get(addr)
    if not entry:
        raise HTTPException(400, "No active code for this address. Ask for a new one.")
    entry["tries"] += 1
    if entry["tries"] > MAX_TRIES:
        codes.pop(addr, None)
        raise HTTPException(400, "Too many wrong codes. Ask for a new one.")
    if not hmac.compare_digest(entry["h"], code_hash(addr, re.sub(r"\D", "", body.code))):
        left = MAX_TRIES - entry["tries"]
        raise HTTPException(400, f"Wrong code. {left} attempt{'s' if left != 1 else ''} left.")
    codes.pop(addr, None)
    token = secrets.token_urlsafe(32)
    sessions[token] = {"email": addr, "exp": now() + SESSION_TTL}
    return {"token": token, "email": addr, "expires_in": SESSION_TTL}


@app.get("/api/breaches")
def breaches(authorization: str | None = Header(default=None)):
    addr = session_email(authorization)
    if not HIBP_KEY:
        raise HTTPException(503, "Breach check is off: add HIBP_API_KEY to the .env file.")
    if not allow("hibp:" + addr, 5, 300):
        raise HTTPException(429, "Please wait a moment before checking again.")
    return {"email": addr, "breaches": hibp_lookup(addr)}


@app.post("/api/inbox")
def inbox(body: InboxBody, authorization: str | None = Header(default=None)):
    addr = session_email(authorization)
    if not allow("imap:" + addr, 3, 300):
        raise HTTPException(429, "Please wait a few minutes before scanning again.")
    host = (body.imap_host or IMAP_HOSTS.get(addr.split("@")[-1], "")).strip()
    if not host:
        raise HTTPException(400, "Unknown mail provider. Enter its IMAP server, for example imap.example.com.")
    password = body.app_password.replace(" ", "")
    try:
        messages = fetch_headers(host, addr, password, INBOX_LIMIT)
    except imaplib.IMAP4.error:
        raise HTTPException(401, "The mailbox refused the login. Use an app password, not your normal password.")
    except OSError:
        raise HTTPException(502, f"Could not connect to {host}.")
    finally:
        password = body.app_password = ""  # not kept anywhere
    return {"email": addr, "count": len(messages), "messages": messages}


@app.get("/")
def index():
    return FileResponse(BASE / "static" / "index.html")
