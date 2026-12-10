"""MoveOut - verification server and bridge to the C++ engine.

Flow:
  1. POST /api/start   {email}         -> emails a 6-digit code (or prints it in simulated mode, localhost only)
  2. POST /api/verify  {email, code}   -> returns a short-lived session token and the verification mode
  3. With the token (Authorization: Bearer <token>):
       GET  /api/breaches               -> HIBP lookup for the verified address; engine re-runs
       POST /api/inbox  {app_password}  -> IMAP header scan; headers are sanitised at once and analysed
  4. POST /api/analyze                  -> browser imports (SMS .xml, MBOX), re-sanitised, analysed
     PUT  /api/analysis/{id}/states     -> new migration statuses, engine re-runs on the stored evidence
     GET  /api/analysis/{id}/report     -> Markdown or HTML report produced by the engine, as a download
  5. POST /api/demo/start               -> synthetic dataset from demo/, same sanitiser and engine path
     POST /api/demo/{id}/breaches       -> synthetic breach records for a demo analysis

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
import sys
import time
import urllib.error
from contextlib import asynccontextmanager
import urllib.parse
import urllib.request
from datetime import date
from email.header import decode_header, make_header
from email.message import EmailMessage
from email.utils import parseaddr, parsedate_to_datetime
from typing import Literal

from fastapi import FastAPI, Header, HTTPException, Query, Request
from fastapi.exceptions import RequestValidationError
from fastapi.responses import FileResponse, JSONResponse, Response
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, ConfigDict, Field, field_validator

from backend import demo, sanitize, settings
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

@asynccontextmanager
async def lifespan(_app):
    for w in startup_warnings():
        log.warning(w)  # once, through logging only (Phase 4: no second print)
    yield


app = FastAPI(title="Move Out", docs_url=None, redoc_url=None, lifespan=lifespan)

# Phase 4: no 'unsafe-inline' for styles. Served pages have no style attributes or <style> blocks; dynamic widths
# are set through the CSSOM (element.style.width), which style-src does not restrict.
CSP = ("default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; "
       "connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'")


@app.middleware("http")
async def security_headers(request: Request, call_next):
    response = await call_next(request)
    response.headers["Content-Security-Policy"] = CSP
    response.headers["X-Content-Type-Options"] = "nosniff"
    response.headers["Referrer-Policy"] = "no-referrer"
    response.headers["X-Frame-Options"] = "DENY"
    if request.url.path.startswith("/api/"):
        response.headers["Cache-Control"] = "no-store"
    return response


@app.exception_handler(RequestValidationError)
async def validation_error(request: Request, exc: RequestValidationError):
    """Pydantic's default 422 body echoes the submitted value (it could be an address or a password).
    Return the field and the rule only."""
    parts = []
    for err in exc.errors()[:3]:
        loc = ".".join(str(x) for x in err.get("loc", ()) if x != "body")
        parts.append(f"{loc or 'request'}: {err.get('msg', 'invalid')}")
    return JSONResponse(status_code=422, content={"detail": "Invalid request. " + "; ".join(parts)})


def startup_warnings(argv: list | None = None) -> list:
    """Privacy-relevant configuration warnings (never prints the secret itself)."""
    warnings = []
    if not settings.SECRET_FROM_ENV:
        warnings.append("MOVEOUT_SECRET not set: anonymous sender keys reset on restart. Set it in .env.")
    args = list(sys.argv if argv is None else argv)
    host = args[args.index("--host") + 1] if "--host" in args and args.index("--host") + 1 < len(args) else "127.0.0.1"
    if DEV and host not in ("127.0.0.1", "localhost", "::1"):
        warnings.append("Development mode (no SMTP) on a non-loopback host: simulated verification is refused "
                        "for remote clients; use 127.0.0.1.")
    return warnings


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


def limit_ip(req: Request, name: str, message: str) -> None:
    count, window = settings.RATE_LIMITS[name]
    if not allow(name + "-ip:" + client_ip(req), count, window):
        raise HTTPException(429, message)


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
    return "phone_change" if identifier_type == "phone" else "closing_email"


SCENARIOS_FOR = {"email": ("graduation", "leaving_job", "closing_email", "moving_country"),
                 "phone": ("phone_change", "moving_country")}


def check_scenario(identifier_type: str, scenario: str | None) -> None:
    """Input check with a clear 400 (the engine enforces the same rule with exit 2)."""
    if scenario and scenario not in SCENARIOS_FOR[identifier_type]:
        noun = "an email address" if identifier_type == "email" else "a phone number"
        raise HTTPException(400, f"The scenario {scenario} does not apply to {noun}.")


def safe_url(url) -> str:
    """Only plain https links without credentials leave the server."""
    try:
        p = urllib.parse.urlsplit(str(url or ""))
    except ValueError:
        return ""
    if p.scheme != "https" or not p.hostname or p.username or p.password or any(c in str(url) for c in '"<> \\'):
        return ""
    return str(url)


def finish(analysis: dict) -> dict:
    for acc in analysis.get("accounts", []):
        acc["url"] = safe_url(acc.get("url"))
    return analysis


def today_iso() -> str:
    """The server's local date, the engine's "today" (one place, so tests can fix it)."""
    return date.today().isoformat()


def run_engine(a, identifier: str | None, live: bool, reports: list | None = None) -> dict:
    """Runs the engine on a stored analysis. Stored items are already sanitised; they are not touched again.
    `source` follows the analysis kind, so reports always say where the data came from."""
    req = sanitize.build_engine_request(
        today=today_iso(), identifier_type=a.identifier_type, provider=a.provider,
        scenario=a.scenario, deadline=a.deadline, breach_check=a.breach_check, verification=a.verification,
        synthetic=a.synthetic, evidence=a.email_evidence, breach_evidence=a.breach_evidence,
        user_states=a.user_states, source=a.kind, reports=reports)
    try:
        return finish(ENGINE.analyse(req, identifier))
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
    model_config = STRICT
    email: str = Field(max_length=254)


class VerifyBody(BaseModel):
    model_config = STRICT
    email: str = Field(max_length=254)
    code: str = Field(max_length=20)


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


class SettingsBody(BaseModel):
    model_config = STRICT
    scenario: Scenario
    deadline: str | None = Field(default=None, pattern=ISO)

    @field_validator("deadline")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


class DemoBody(BaseModel):
    model_config = STRICT
    dataset: Literal["email", "phone"]
    scenario: Scenario | None = None
    deadline: str | None = Field(default=None, pattern=ISO)

    @field_validator("deadline")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


class PlanBody(BaseModel):
    model_config = STRICT
    identifier_type: Literal["email", "phone"]
    scenario: Scenario | None = None
    deadline: str | None = Field(default=None, pattern=ISO)

    @field_validator("deadline")
    @classmethod
    def _iso(cls, v):
        return _valid_iso(v)


# ---------- API ----------
@app.get("/api/config")
def config():
    version = ENGINE.version()
    return {"dev": DEV, "breaches": bool(HIBP_KEY), "inbox_limit": INBOX_LIMIT,
            "verification": "simulated" if DEV else "email_otp", "demo_default": settings.DEMO_DEFAULT,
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
                         scenario=scenario or default_scenario("email"), deadline=deadline,
                         breach_check="not_checked")
    else:
        if scenario:
            a.scenario = scenario
        if deadline:
            a.deadline = deadline
    return a


def wrap(a, analysis: dict, **extra) -> dict:
    """Common response: the analysis plus privacy-safe counts the server knows (live scans only)."""
    known = a.kind in ("live", "demo")  # imports: the browser already dropped them, the server cannot count them
    return {"analysis_id": a.id, **extra, "dropped_self_sent": a.dropped_self_sent if known else None,
            "analysis": analysis}


def find_analysis(analysis_id: str, authorization: str | None, x_analysis_secret: str | None):
    """Same owner rules for every analysis endpoint: a live analysis opens only with its session token,
    an import or demo analysis only with its secret. Anything else is 404."""
    sweep()
    a = None
    token = bearer(authorization)
    if token and token in sessions:
        a = STORE.get(analysis_id, owner_for_session(token))
    if a is None and x_analysis_secret:
        a = STORE.get(analysis_id, owner_for_secret(x_analysis_secret))
    if a is None:
        raise HTTPException(404, "This analysis has expired or does not exist. Scan again.")
    identifier = sessions[token]["email"] if a.kind == "live" else None
    return a, identifier


@app.get("/api/breaches")
def breaches(request: Request, authorization: str | None = Header(default=None)):
    token, s = session_for(authorization)
    addr = s["email"]
    limit_ip(request, "breaches", "Too many breach checks from this device. Wait a few minutes.")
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
    return {"email": addr, "breaches": found, "breach_check": a.breach_check,
            **wrap(a, analysis)}


@app.post("/api/inbox")
def inbox(body: InboxBody, request: Request, authorization: str | None = Header(default=None)):
    token, s = session_for(authorization)
    addr = s["email"]
    limit_ip(request, "inbox", "Too many scans from this device. Wait a few minutes.")
    if not allow("imap:" + addr, 3, 300):
        raise HTTPException(429, "Please wait a few minutes before scanning again.")
    check_scenario("email", body.scenario)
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
    self_sent = sum(1 for m in messages if sanitize.same_email(parseaddr(str(m.get("from") or ""))[1], addr))
    items = [sanitize.sanitize_email_header(m, addr, SECRET) for m in messages]
    messages = None  # raw headers are discarded here; only sanitised items are kept
    items = [x for x in items if x is not None][:settings.MAX_EVIDENCE_ITEMS]
    a = live_analysis(token, s, body.scenario, body.deadline)
    a.email_evidence = items
    a.dropped_self_sent = self_sent
    analysis = run_engine(a, addr, live=True)
    return wrap(a, analysis, scanned=scanned, kept=len(items), verification=a.verification,
                breach_check=a.breach_check)


@app.post("/api/analyze")
def analyze(body: AnalyzeBody, request: Request):
    limit_ip(request, "analyze", "Too many analyses from this device. Wait a few minutes.")
    if body.synthetic:  # Phase 4: synthetic analyses come only from /api/demo/*, never from client evidence
        raise HTTPException(400, "Synthetic data is available only through the demo. Use \"Try the demo\".")
    check_scenario(body.identifier_type, body.scenario)
    identifier = (body.identifier or "").strip() or None  # used only to scrub and drop self-sent items
    items = [sanitize.sanitize_import_item(it.model_dump(), identifier, SECRET) for it in body.evidence]
    items = [x for x in items if x is not None][:settings.MAX_EVIDENCE_ITEMS]
    owner_secret = secrets.token_urlsafe(24)
    a = STORE.create(owner=owner_for_secret(owner_secret), kind="import", synthetic=False,
                     verification="none", identifier_type=body.identifier_type,
                     provider=sanitize.provider_for(body.identifier_type, identifier),
                     scenario=body.scenario or default_scenario(body.identifier_type), deadline=body.deadline,
                     breach_check="not_checked", email_evidence=items)
    analysis = run_engine(a, identifier, live=False)
    identifier = None
    return wrap(a, analysis, owner_secret=owner_secret)


@app.put("/api/analysis/{analysis_id}/states")
def update_states(analysis_id: str, body: StatesBody, request: Request,
                  authorization: str | None = Header(default=None),
                  x_analysis_secret: str | None = Header(default=None)):
    limit_ip(request, "states", "Too many updates from this device. Wait a few minutes.")
    a, identifier = find_analysis(analysis_id, authorization, x_analysis_secret)
    a.user_states = {k: v.model_dump() for k, v in body.user_states.items()}
    return wrap(a, run_engine(a, identifier, live=a.kind == "live"))


@app.put("/api/analysis/{analysis_id}/settings")
def update_settings(analysis_id: str, body: SettingsBody, request: Request,
                    authorization: str | None = Header(default=None),
                    x_analysis_secret: str | None = Header(default=None)):
    """New scenario or deadline: re-runs the engine on the stored evidence. Never rescans."""
    limit_ip(request, "settings", "Too many updates from this device. Wait a few minutes.")
    a, identifier = find_analysis(analysis_id, authorization, x_analysis_secret)
    check_scenario(a.identifier_type, body.scenario)
    a.scenario = body.scenario
    a.deadline = body.deadline
    return wrap(a, run_engine(a, identifier, live=a.kind == "live"))


@app.post("/api/plan")
def plan(body: PlanBody, request: Request):
    """Countdown and wording before any scan: the engine runs with no evidence."""
    limit_ip(request, "plan", "Too many requests from this device. Wait a few minutes.")
    scenario = body.scenario or default_scenario(body.identifier_type)
    check_scenario(body.identifier_type, scenario)
    req = sanitize.build_engine_request(
        today=today_iso(), identifier_type=body.identifier_type, provider="none", scenario=scenario,
        deadline=body.deadline, breach_check="not_checked", verification="none", synthetic=False, evidence=[])
    try:
        out = ENGINE.analyse(req)
    except EngineUnavailable as e:
        raise HTTPException(503, str(e))
    except EngineInputError as e:
        raise HTTPException(400, str(e))
    except (EngineFailure, sanitize.PrivacyViolation):
        raise HTTPException(500, "Analysis failed.")
    return {"scenario": scenario, "deadline": body.deadline, "days_remaining": out["summary"]["days_remaining"],
            "identifier_note": out["identifier_note"], "next_action": out["next_action"]}


REPORT_FORMATS = ("markdown", "html")


@app.get("/api/analysis/{analysis_id}/report")
def report(analysis_id: str, request: Request, fmt: str = Query("markdown", alias="format", max_length=20),
           authorization: str | None = Header(default=None),
           x_analysis_secret: str | None = Header(default=None)):
    """The engine's report for a stored analysis, as a file download. Same owner rules as .../states.
    Re-runs the engine on the stored evidence; never rescans. Python only picks the format."""
    limit_ip(request, "report", "Too many report downloads from this device. Wait a few minutes.")
    if fmt not in REPORT_FORMATS:
        raise HTTPException(400, "Unknown report format. Use markdown or html.")
    a, identifier = find_analysis(analysis_id, authorization, x_analysis_secret)
    out = run_engine(a, identifier, live=a.kind == "live", reports=[fmt])
    meta = out.get("report_files", {}).get(fmt) or {}
    mime, ext = meta.get("mime_type"), meta.get("extension")
    if not isinstance(mime, str) or not isinstance(ext, str) or not ext.startswith("."):
        raise HTTPException(500, "Analysis failed.")
    day = out["today"]  # validated ISO date from the engine
    name = (f"SYNTHETIC-MoveOut-demo-report-{day}" if a.synthetic else f"MoveOut-report-{day}") + ext
    return Response(content=out["report_" + fmt].encode("utf-8"), media_type=mime,
                    headers={"Content-Disposition": f'attachment; filename="{name}"'})


@app.post("/api/demo/start")
def demo_start(body: DemoBody, request: Request):
    """Synthetic analysis from demo/ only. No client evidence, no session, no IMAP, no HIBP."""
    limit_ip(request, "demo", "Too many demo runs from this device. Wait a few minutes.")
    itype = "email" if body.dataset == "email" else "phone"
    check_scenario(itype, body.scenario)
    require_engine()
    today = today_iso()
    try:
        if itype == "email":
            items, self_sent = demo.email_items(today, SECRET)
        else:
            items, self_sent = demo.sms_items(today, SECRET), 0
    except (OSError, ValueError, KeyError):
        log.error("demo dataset could not be read")
        raise HTTPException(500, "The demo data could not be loaded. Check the demo/ folder.")
    owner_secret = secrets.token_urlsafe(24)
    a = STORE.create(owner=owner_for_secret(owner_secret), kind="demo", synthetic=True, verification="none",
                     identifier_type=itype, provider="other" if itype == "email" else "none",
                     scenario=body.scenario or default_scenario(itype), deadline=body.deadline,
                     breach_check="not_checked", email_evidence=items[:settings.MAX_EVIDENCE_ITEMS])
    a.dropped_self_sent = self_sent
    analysis = run_engine(a, demo.DEMO_EMAIL if itype == "email" else None, live=False)
    return wrap(a, analysis, owner_secret=owner_secret, dataset=body.dataset)


@app.post("/api/demo/{analysis_id}/breaches")
def demo_breaches(analysis_id: str, request: Request, x_analysis_secret: str | None = Header(default=None)):
    """Synthetic breach records for a demo analysis (owner secret only). Any other kind -> 404."""
    limit_ip(request, "demo_breaches", "Too many breach checks from this device. Wait a few minutes.")
    sweep()
    a = STORE.get(analysis_id, owner_for_secret(x_analysis_secret)) if x_analysis_secret else None
    if a is None or a.kind != "demo":
        raise HTTPException(404, "This analysis has expired or does not exist. Scan again.")
    if a.identifier_type != "email":
        raise HTTPException(400, "The synthetic breach check is part of the email demo.")
    try:
        records = demo.breach_records()
        a.breach_evidence = demo.breach_items()
    except (OSError, ValueError, KeyError):
        log.error("demo breach data could not be read")
        raise HTTPException(500, "The demo data could not be loaded. Check the demo/ folder.")
    a.breach_check = "checked"
    analysis = run_engine(a, demo.DEMO_EMAIL, live=False)
    return {"breaches": records, "breach_check": a.breach_check, **wrap(a, analysis)}


app.mount("/static", StaticFiles(directory=str(BASE / "static")), name="static")


@app.get("/")
def index():
    return FileResponse(BASE / "static" / "index.html")
