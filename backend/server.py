"""MoveOut - verification server and bridge to the C++ engine.

Flow:
  1. POST /api/start   {email}         -> emails a 6-digit code (or prints it in simulated mode, localhost only)
  2. POST /api/verify  {email, code}   -> returns a short-lived session token and the verification mode
  3. With the token (Authorization: Bearer <token>):
       GET  /api/breaches               -> HIBP lookup for the verified address; engine re-runs
       POST /api/inbox  {app_password}  -> IMAP header scan; headers are sanitised at once and analysed
  4. POST /api/analyze                  -> browser imports (SMS .xml, MBOX), re-sanitised, analysed
     PUT  /api/analysis/{id}/states     -> new migration statuses, engine re-runs on the stored evidence

The scan endpoints always use the email stored in the session, never one sent by the client,
so a person can only ever scan an address they proved they own.
The C++ engine makes every security decision; there is no fallback. Nothing is written to disk.

Run:  uvicorn backend.server:app --reload    then open http://localhost:8000
"""
import email
import hashlib
import hmac
import imaplib
import json
import logging
import re
import secrets
import smtplib
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import date
from email.header import decode_header, make_header
from email.message import EmailMessage
from email.utils import parsedate_to_datetime
from typing import Literal

from fastapi import FastAPI, Header, HTTPException, Request
from fastapi.responses import FileResponse, JSONResponse
from pydantic import BaseModel, ConfigDict, Field, field_validator

from backend import sanitize, settings
from backend.analysis_store import AnalysisStore, owner_for_secret, owner_for_session
from backend.engine_client import BUILD_HINT, EngineClient, EngineFailure, EngineInputError, EngineUnavailable

BASE = settings.PROJECT_ROOT
SECRET = settings.SECRET
SMTP_HOST = settings.SMTP_HOST
SMTP_PORT = settings.SMTP_PORT
SMTP_USER = settings.SMTP_USER
SMTP_PASS = settings.SMTP_PASS
SMTP_FROM = settings.SMTP_FROM
HIBP_KEY = settings.HIBP_KEY
DEV = settings.DEV  # no mail server configured -> simulated verification (localhost only)

CODE_TTL = settings.CODE_TTL
SESSION_TTL = settings.SESSION_TTL
MAX_TRIES = settings.MAX_TRIES
INBOX_LIMIT = settings.INBOX_LIMIT
EMAIL_RE = re.compile(r"^[^@\s]{1,64}@[^@\s]+\.[A-Za-z]{2,}$")

codes: dict = {}     # email -> {"h": hash, "exp": t, "tries": n}
sessions: dict = {}  # token -> {"email": e, "exp": t, "verification": "email_otp" | "simulated"}
buckets: dict = {}   # rate-limit key -> [timestamps]

ENGINE = EngineClient()
STORE = AnalysisStore()
log = logging.getLogger("moveout.server")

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
    for k in [k for k, v in codes.items() if v["exp"] < t]:
        codes.pop(k, None)
    for k in [k for k, v in sessions.items() if v["exp"] < t]:
        sessions.pop(k, None)
        STORE.end_owner(owner_for_session(k))  # a live analysis ends with its session


def client_ip(req: Request) -> str:
    return req.client.host if req.client else "?"


def is_local_client(req: Request) -> bool:
    return client_ip(req) in ("127.0.0.1", "::1", "localhost")


def mask_address(addr: str) -> str:
    """s***@icloud.com: first character of the local part, then ***."""
    local, _, domain = (addr or "").partition("@")
    return (local[:1] or "?") + "***@" + domain


def bearer(authorization: str | None) -> str:
    return (authorization or "").removeprefix("Bearer ").strip()


def session_for(authorization: str | None) -> tuple:
    sweep()
    token = bearer(authorization)
    s = sessions.get(token)
    if not s:
        raise HTTPException(401, "Your session has expired. Verify your email again.")
    return token, s


def session_email(authorization: str | None) -> str:
    return session_for(authorization)[1]["email"]


def send_code(to: str, code: str) -> None:
    if DEV:
        print(f"\n  [SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for {mask_address(to)}: {code}\n",
              flush=True)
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


# Allowlist only (CLAUDE.md section 11). No other hosts, and never one sent by the client.
IMAP_HOSTS = {
    "gmail.com": "imap.gmail.com", "googlemail.com": "imap.gmail.com",
    "outlook.com": "outlook.office365.com", "hotmail.com": "outlook.office365.com",
    "live.com": "outlook.office365.com", "msn.com": "outlook.office365.com",
    "yahoo.com": "imap.mail.yahoo.com",
    "icloud.com": "imap.mail.me.com", "me.com": "imap.mail.me.com", "mac.com": "imap.mail.me.com",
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


# ---------- engine ----------
def default_scenario(identifier_type: str) -> str:
    return "phone_change" if identifier_type == "phone" else "graduation"


def run_engine(a, identifier: str | None, live: bool) -> dict:
    """Runs the engine on a stored analysis. Stored items are already sanitised; they are not touched again."""
    req = sanitize.build_engine_request(
        today=date.today().isoformat(), identifier_type=a.identifier_type, provider=a.provider,
        scenario=a.scenario, deadline=a.deadline, breach_check=a.breach_check, verification=a.verification,
        synthetic=a.synthetic, evidence=a.email_evidence, breach_evidence=a.breach_evidence,
        user_states=a.user_states)
    try:
        return ENGINE.analyse(req, identifier)
    except sanitize.PrivacyViolation:
        log.error("privacy check blocked an engine request (PrivacyViolation)")
        raise HTTPException(500, "Analysis blocked by privacy check.")
    except EngineUnavailable as e:
        raise HTTPException(503, str(e))
    except EngineInputError as e:
        if live:
            # The sanitiser and the engine disagree; the engine's message may describe the user's data.
            log.error("engine rejected sanitised request")
            raise HTTPException(500, "Analysis failed (input check).")
        raise HTTPException(400, str(e))
    except EngineFailure as e:
        raise HTTPException(500, str(e))


def require_engine() -> None:
    if not ENGINE.available():
        raise HTTPException(503, BUILD_HINT)


# ---------- API models ----------
STRICT = ConfigDict(extra="forbid")
Scenario = Literal["phone_change", "graduation", "leaving_job", "closing_email", "moving_country"]
Status = Literal["pending", "in_progress", "migrated", "closed", "unrelated", "needs_check"]
ISO = r"^\d{4}-\d{2}-\d{2}$"


def _valid_iso(v: str | None) -> str | None:
    if v is not None and sanitize.normalise_date(v) != v:
        raise ValueError("must be a valid date (YYYY-MM-DD)")
    return v


class StartBody(BaseModel):
    email: str


class VerifyBody(BaseModel):
    email: str
    code: str


class InboxBody(BaseModel):
    model_config = STRICT
    app_password: str = Field(min_length=1, max_length=200)
    scenario: Scenario | None = None
    deadline: str | None = Field(default=None, pattern=ISO)

    @field_validator("deadline")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


class ImportItem(BaseModel):
    model_config = STRICT
    source: Literal["email", "sms"]
    sender: str = Field(max_length=300)
    text: str | None = Field(default=None, max_length=300)
    date: str | None = Field(default=None, pattern=ISO)
    has_code: bool = False

    @field_validator("date")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


class AnalyzeBody(BaseModel):
    model_config = STRICT
    identifier_type: Literal["email", "phone"]
    identifier: str | None = Field(default=None, max_length=254)
    scenario: Scenario | None = None
    deadline: str | None = Field(default=None, pattern=ISO)
    synthetic: bool = False
    evidence: list[ImportItem] = Field(min_length=1, max_length=settings.MAX_EVIDENCE_ITEMS)

    @field_validator("deadline")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


class StateBody(BaseModel):
    model_config = STRICT
    status: Status
    confirmed_active: bool = False
    confirmed_dependency: bool = False


class StatesBody(BaseModel):
    model_config = STRICT
    user_states: dict[str, StateBody] = Field(max_length=settings.MAX_USER_STATES)

    @field_validator("user_states")
    @classmethod
    def _keys(cls, v):
        for k in v:
            if not 1 <= len(k) <= settings.MAX_STATE_KEY:
                raise ValueError("account ids must be 1 to 100 characters")
        return v


# ---------- API ----------
@app.get("/api/config")
def config():
    version = ENGINE.version()
    return {"dev": DEV, "breaches": bool(HIBP_KEY), "inbox_limit": INBOX_LIMIT,
            "verification": "simulated" if DEV else "email_otp",
            "engine": {"available": version is not None, "version": version}}


@app.post("/api/start")
def start(body: StartBody, request: Request):
    sweep()
    addr = norm(body.email)
    if not EMAIL_RE.match(addr):
        raise HTTPException(400, "That does not look like an email address.")
    if DEV and not is_local_client(request):
        raise HTTPException(403, "Simulated verification only works from this computer (localhost). "
                                 "Configure SMTP to verify from other devices.")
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
    except Exception as e:  # mail server problems should not leak details (type name only)
        codes.pop(addr, None)
        print("Mail error:", type(e).__name__, flush=True)
        raise HTTPException(502, "Could not send the email. Check the server's mail settings.")
    return {"ok": True, "dev": DEV, "verification": "simulated" if DEV else "email_otp", "expires_in": CODE_TTL}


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
    verification = "simulated" if DEV else "email_otp"
    sessions[token] = {"email": addr, "exp": now() + SESSION_TTL, "verification": verification}
    return {"token": token, "email": addr, "expires_in": SESSION_TTL, "verification": verification}


def live_analysis(token: str, s: dict, scenario: str | None = None, deadline: str | None = None):
    """The session's one live analysis, created on first use (shared by inbox scan and breach check)."""
    owner = owner_for_session(token)
    a = STORE.live_for(owner)
    if a is None:
        a = STORE.create(owner=owner, kind="live", synthetic=False, verification=s["verification"],
                         identifier_type="email", provider=sanitize.provider_for("email", s["email"]),
                         scenario=scenario or "graduation", deadline=deadline, breach_check="not_checked")
    else:
        if scenario:
            a.scenario = scenario
        if deadline:
            a.deadline = deadline
    return a


@app.get("/api/breaches")
def breaches(authorization: str | None = Header(default=None)):
    token, s = session_for(authorization)
    addr = s["email"]
    if not HIBP_KEY:
        a = STORE.live_for(owner_for_session(token))
        if a is not None:
            a.breach_check, a.breach_evidence = "unavailable", []
        return JSONResponse(status_code=503, content={
            "detail": "Breach check is off: add HIBP_API_KEY to the .env file.", "email": addr, "breaches": [],
            "breach_check": "unavailable", "analysis_id": a.id if a else None, "analysis": None})
    if not allow("hibp:" + addr, 5, 300):
        raise HTTPException(429, "Please wait a moment before checking again.")
    require_engine()
    try:
        found = hibp_lookup(addr)
    except HTTPException:
        a = STORE.live_for(owner_for_session(token))
        if a is not None:
            a.breach_check, a.breach_evidence = "unavailable", []
        raise
    a = live_analysis(token, s)
    items = [sanitize.sanitize_breach(b, addr) for b in found]
    a.breach_evidence = [x for x in items if x is not None]
    a.breach_check = "checked"  # HIBP answered: 404 means checked, none found
    analysis = run_engine(a, addr, live=True)
    return {"email": addr, "breaches": found, "breach_check": a.breach_check, "analysis_id": a.id,
            "analysis": analysis}


@app.post("/api/inbox")
def inbox(body: InboxBody, authorization: str | None = Header(default=None)):
    token, s = session_for(authorization)
    addr = s["email"]
    if not allow("imap:" + addr, 3, 300):
        raise HTTPException(429, "Please wait a few minutes before scanning again.")
    host = IMAP_HOSTS.get(addr.split("@")[-1], "")
    if not host:
        raise HTTPException(400, "This email provider is not supported yet.")
    require_engine()  # do not use the app password if the result cannot be analysed
    password = body.app_password.replace(" ", "")
    try:
        messages = fetch_headers(host, addr, password, INBOX_LIMIT)
    except imaplib.IMAP4.error:
        raise HTTPException(401, "The mailbox refused the login. Use an app password, not your normal password.")
    except OSError:
        raise HTTPException(502, f"Could not connect to {host}.")
    finally:
        password = body.app_password = ""  # not kept anywhere
    scanned = len(messages)
    items = [sanitize.sanitize_email_header(m, addr, SECRET) for m in messages]
    messages = None  # raw headers are discarded here; only sanitised items are kept
    items = [x for x in items if x is not None][:settings.MAX_EVIDENCE_ITEMS]
    a = live_analysis(token, s, body.scenario, body.deadline)
    a.email_evidence = items
    analysis = run_engine(a, addr, live=True)
    return {"analysis_id": a.id, "scanned": scanned, "kept": len(items), "verification": a.verification,
            "breach_check": a.breach_check, "analysis": analysis}


@app.post("/api/analyze")
def analyze(body: AnalyzeBody, request: Request):
    if not allow("analyze:" + client_ip(request), 20, 600):
        raise HTTPException(429, "Too many analyses from this device. Wait a few minutes.")
    identifier = (body.identifier or "").strip() or None  # used only to scrub and drop self-sent items
    items = [sanitize.sanitize_import_item(it.model_dump(), identifier, SECRET) for it in body.evidence]
    items = [x for x in items if x is not None][:settings.MAX_EVIDENCE_ITEMS]
    owner_secret = secrets.token_urlsafe(24)
    kind = "demo" if body.synthetic else "import"
    a = STORE.create(owner=owner_for_secret(owner_secret), kind=kind, synthetic=body.synthetic,
                     verification="none", identifier_type=body.identifier_type,
                     provider=sanitize.provider_for(body.identifier_type, identifier),
                     scenario=body.scenario or default_scenario(body.identifier_type), deadline=body.deadline,
                     breach_check="not_checked", email_evidence=items)
    analysis = run_engine(a, identifier, live=False)
    identifier = None
    return {"analysis_id": a.id, "owner_secret": owner_secret, "analysis": analysis}


@app.put("/api/analysis/{analysis_id}/states")
def update_states(analysis_id: str, body: StatesBody, authorization: str | None = Header(default=None),
                  x_analysis_secret: str | None = Header(default=None)):
    sweep()
    a = None
    token = bearer(authorization)
    if token and token in sessions:
        a = STORE.get(analysis_id, owner_for_session(token))
    if a is None and x_analysis_secret:
        a = STORE.get(analysis_id, owner_for_secret(x_analysis_secret))
    if a is None:
        raise HTTPException(404, "This analysis has expired or does not exist. Scan again.")
    a.user_states = {k: v.model_dump() for k, v in body.user_states.items()}
    identifier = sessions[token]["email"] if a.kind == "live" else None
    analysis = run_engine(a, identifier, live=a.kind == "live")
    return {"analysis_id": a.id, "analysis": analysis}


@app.get("/")
def index():
    return FileResponse(BASE / "static" / "index.html")
