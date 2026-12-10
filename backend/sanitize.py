"""The privacy boundary between MoveOut's server and the C++ engine (CLAUDE.md sections 2a.6, 7 and 11).

Nothing personal crosses this line. Pure functions, no I/O.

Pipeline:
  raw header / import item / HIBP record
      -> sanitize_email_header / sanitize_import_item / sanitize_breach   (once, when the data arrives)
      -> stored in the analysis store as engine-ready items
      -> build_engine_request (assembles; never re-sanitises stored items)
      -> assert_engine_safe (engine_client runs it on every request)

What the engine receives:
  email/sms: {"source", "sender", "text", "date", "has_code"}
  breach:    {"source", "service_hint", "date", "classes"}
Senders never contain '@' or digits: "Revolut <revolut.com>", "person-kxqzvbtm <gmail.com>",
"number-abcdefgh", "SEB".
"""
import hashlib
import hmac
import json
import re
from datetime import date, datetime
from email.utils import parseaddr, parsedate_to_datetime

from backend import settings

MAX_TEXT = settings.MAX_TEXT
MAX_SENDER_NAME = 64

ALLOWED_TOP = {"schema_version", "today", "identifier", "scenario", "deadline", "breach_check",
               "verification", "synthetic", "evidence", "user_states", "source", "reports"}
SOURCES = {"live", "import", "demo"}
REPORT_FORMATS = ("markdown", "html")
ALLOWED_ITEM = {"source", "sender", "text", "date", "has_code"}
ALLOWED_BREACH = {"source", "service_hint", "date", "classes"}
ALLOWED_STATE = {"status", "confirmed_active", "confirmed_dependency"}
STATUSES = {"pending", "in_progress", "migrated", "closed", "unrelated", "needs_check"}
SCENARIOS = {"phone_change", "graduation", "leaving_job", "closing_email", "moving_country"}
BREACH_STATES = {"not_checked", "checked", "unavailable"}
VERIFICATIONS = {"email_otp", "simulated", "none"}
PROVIDERS = {"gmail", "icloud", "outlook", "yahoo", "inboxlv", "other", "none"}

ISO_DATE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
DIGIT_RUN4 = re.compile(r"\d{4,}")


class PrivacyViolation(Exception):
    """A request about to reach the engine still contains something personal."""


# ---------------------------------------------------------------- code detection (before masking)
# A candidate code: 4-8 digits, or 3+3 digits with a dash or space ("774-201", "559 102").
_CODE_CANDIDATE = re.compile(r"(?<!\w)(\d{3}[- ]\d{3}|\d{4,8})(?!\w)")
_SMS_KEYWORD = re.compile(r"\b(code|kods|kodu|код|verif|otp|pin|parol|password|log ?in|sign ?in|apstiprin)",
                          re.IGNORECASE)
# Words that say "this number is a code" outright, so even a year-shaped number counts.
_EXPLICIT_CODE = re.compile(r"\b(code|kods|kodu|код|otp|pin|passcode)\b", re.IGNORECASE)
_EMAIL_KEYWORD = re.compile(r"(\bcode\b|verification code|one-time|\botp\b|password|\breset|security code|"
                            r"sign-in code|sign in code)", re.IGNORECASE)


def _is_year(candidate: str) -> bool:
    return len(candidate) == 4 and candidate.isdigit() and 1900 <= int(candidate) <= 2099


def _code_candidates(text: str) -> tuple:
    """(non-year candidates, year-shaped candidates). A bare year such as 2026 is never a code by itself."""
    found = _CODE_CANDIDATE.findall(text or "")
    return [c for c in found if not _is_year(c)], [c for c in found if _is_year(c)]


def has_code_sms(text: str) -> bool:
    """v0.1 rule: a code keyword AND a 4-8 digit code. A year-shaped number counts only next to an explicit
    code word ("Your code is 2024"), so "Wrapped 2026: log in to see it" is not a code."""
    text = text or ""
    if not _SMS_KEYWORD.search(text):
        return False
    codes, years = _code_candidates(text)
    return bool(codes) or (bool(years) and bool(_EXPLICIT_CODE.search(text)))


def has_code_email(subject: str) -> bool:
    """A code keyword in the subject, or a 4-8 digit run that is not a bare year."""
    subject = subject or ""
    if _EMAIL_KEYWORD.search(subject):
        return True
    codes, _years = _code_candidates(subject)
    return bool(codes)


# ---------------------------------------------------------------- free text
_EMAIL_ADDR = re.compile(r"[\w.+'%-]+@[\w-]+(?:\.[\w-]+)+", re.UNICODE)
_PHONE_LIKE = re.compile(r"(?<!\w)\+?\(?\d[\d\s().\-]{5,}\d(?!\w)")
_WS = re.compile(r"\s+")
# Replies and forwards are conversations with people, not service notifications.
_CONVERSATION = re.compile(r"^\s*(re|fw|fwd|aw|sv|vs|wg|tr|ats)\s*(\[\d+\])?\s*:", re.IGNORECASE)


def _identifier_patterns(identifier: str | None) -> list:
    """Regexes that find the user's identifier in text, longest form first."""
    if not identifier:
        return []
    ident = identifier.strip()
    pats = []
    if "@" in ident:
        local = ident.split("@", 1)[0]
        pats.append(re.compile(re.escape(ident), re.IGNORECASE))
        if local:
            pats.append(re.compile(r"(?<![\w.+-])" + re.escape(local) + r"(?![\w])", re.IGNORECASE))
        return pats
    digits = re.sub(r"\D", "", ident)
    if len(digits) < 4:
        return []
    variants = {digits}
    for cut in (1, 2, 3):  # national number without a country code of 1-3 digits
        if len(digits) - cut >= 7:
            variants.add(digits[cut:])
    for v in sorted(variants, key=len, reverse=True):
        sep = r"[\s().\-]*"
        pats.append(re.compile(r"\+?" + sep.join(re.escape(d) for d in v)))
    return pats


def _replace_phone_like(text: str) -> str:
    def repl(m: re.Match) -> str:
        return "[number]" if len(re.sub(r"\D", "", m.group(0))) >= 7 else m.group(0)
    return _PHONE_LIKE.sub(repl, text)


def mask_digits(text: str) -> str:
    return re.sub(r"\d", "•", text or "")


def scrub_text(text: str | None, identifier: str | None = None, limit: int = MAX_TEXT) -> str:
    """The user's identifier -> [you]; other addresses -> [address]; phone numbers -> [number];
    stray '@' -> ' at '; every digit -> '•'; whitespace collapsed; truncated to `limit` characters."""
    s = text or ""
    for pat in _identifier_patterns(identifier):
        s = pat.sub("[you]", s)
    s = _EMAIL_ADDR.sub("[address]", s)
    s = _replace_phone_like(s)
    s = s.replace("@", " at ")
    s = mask_digits(s)
    s = _WS.sub(" ", s).strip()
    return s[:limit].rstrip()


# ---------------------------------------------------------------- senders
def stream_key(prefix: str, value: str, key_secret: bytes) -> str:
    """prefix + 8 lower-case letters from HMAC-SHA256: stable for one value, different for different values,
    contains no digits and cannot be turned back into the value."""
    digest = hmac.new(key_secret, value.strip().lower().encode("utf-8"), hashlib.sha256).digest()
    return prefix + "".join(chr(97 + b % 26) for b in digest[:8])


def is_personal_domain(domain: str, personal_domains: tuple | None = None) -> bool:
    """Same rule as ServiceCatalog::isPersonalDomain: exact or parent domain, and "gmx.*" for any TLD."""
    d = (domain or "").strip().lower().rstrip(".")
    if not d:
        return False
    labels = d.split(".")
    for p in (settings.PERSONAL_DOMAINS if personal_domains is None else personal_domains):
        if p.endswith(".*"):
            label = p[:-2]
            if label in labels[-3:-1]:  # gmx.de, gmx.net, gmx.co.uk
                return True
        elif d == p or d.endswith("." + p):
            return True
    return False


_DOMAIN_OK = re.compile(r"^[a-z0-9•](?:[a-z0-9•.-]*[a-z0-9•])?$")


def _clean_domain(raw: str) -> str:
    d = mask_digits((raw or "").strip().strip(".>").lower())
    if not d:
        return ""
    if not d.replace("•", "0").isascii():  # masked digits (from the browser) are not an IDN
        try:
            d = d.encode("idna").decode("ascii")
        except UnicodeError:
            return ""
    if "." not in d or not _DOMAIN_OK.match(d):
        return ""
    return d


def _clean_display_name(name: str, identifier: str | None) -> str:
    s = scrub_text(name, identifier, limit=MAX_SENDER_NAME)
    s = re.sub(r"[<>\"]", "", s).strip()
    # Anything that held an address, a number or the user's identifier carries no safe value.
    if not re.search(r"[^\W\d_]", s) or any(t in s for t in ("[you]", "[address]", "[number]")):
        return ""
    return s


def _looks_like_person(display: str, local: str, domain: str) -> bool:
    """"John Smith <john.smith@uni.edu>": a word of the display name is in the mailbox name but not in the
    domain. Service senders ("Spotify <no-reply@spotify.com>") are not affected."""
    local = local.lower()
    domain = domain.lower()
    for word in re.split(r"[^\w]+", display.lower()):
        # A brand name inside the domain ("Apple <appleid@appleid.com>") is a service, not a person.
        if len(word) >= 3 and word.isalpha() and word in local and word not in domain:
            return True
    return False


def same_email(a: str, b: str | None) -> bool:
    return bool(b) and (a or "").strip().lower() == b.strip().lower()


def sanitize_email_sender(raw_from: str, identifier: str | None, key_secret: bytes) -> str | None:
    """Returns the engine form of an email sender, or None for mail the user sent themselves."""
    name, addr = parseaddr(raw_from or "")
    addr = addr.strip()
    if "@" not in addr:
        # No address at all (rare): keep only a safe display name; the engine cannot match a domain.
        shown = _clean_display_name(name or raw_from or "", identifier)
        return shown or None
    if same_email(addr, identifier):
        return None  # mail you sent yourself is not a service
    local, _, raw_domain = addr.rpartition("@")
    domain = _clean_domain(raw_domain)
    if not domain:
        shown = _clean_display_name(name, identifier)
        return shown or None
    if is_personal_domain(domain):
        # A person: the display name is discarded; an opaque key keeps different people apart.
        return f"{stream_key('person-', addr, key_secret)} <{domain}>"
    shown = _clean_display_name(name, identifier)
    if shown and _looks_like_person(shown, local, domain):
        shown = ""
    return f"{shown} <{domain}>" if shown else f"<{domain}>"


_NUMERIC_SENDER = re.compile(r"^[\d+\s\-().•]+$")


def _same_phone(raw: str, identifier: str | None) -> bool:
    if not identifier or "@" in identifier:
        return False
    a, b = re.sub(r"\D", "", raw), re.sub(r"\D", "", identifier)
    if len(a) < 6 or len(b) < 6:
        return False
    return a == b or a.endswith(b[-8:]) or b.endswith(a[-8:])


def sanitize_sms_sender(raw: str, identifier: str | None, key_secret: bytes) -> str | None:
    """Alphanumeric sender IDs ("SEB", "NovaPay") are kept for exact-name matching, digits masked.
    Phone numbers and short codes become number-<letters>. The user's own number returns None."""
    s = (raw or "").strip()
    if not s:
        return "Unknown sender"
    if _NUMERIC_SENDER.match(s) and re.search(r"[\d•]", s):
        if _same_phone(s, identifier):
            return None
        return stream_key("number-", re.sub(r"[\s\-().]", "", s), key_secret)
    s = scrub_text(s, identifier, limit=MAX_SENDER_NAME)
    return s or "Unknown sender"


# ---------------------------------------------------------------- dates
def normalise_date(value) -> str | None:
    """ISO YYYY-MM-DD or None. Accepts dates, ISO datetimes and RFC 2822 dates; years 1900-2199 only."""
    if value is None:
        return None
    if isinstance(value, datetime):
        d = value.date()
    elif isinstance(value, date):
        d = value
    else:
        s = str(value).strip()
        if not s:
            return None
        d = None
        try:
            d = datetime.fromisoformat(s.replace("Z", "+00:00")).date()
        except ValueError:
            try:
                d = parsedate_to_datetime(s).date()
            except (TypeError, ValueError, IndexError):
                d = None
        if d is None:
            return None
    if not 1900 <= d.year <= 2199:
        return None
    return d.isoformat()


# ---------------------------------------------------------------- items
def sanitize_email_header(header: dict, identifier: str | None, key_secret: bytes) -> dict | None:
    """One IMAP header {"from", "subject", "date"} -> engine item, or None if it must be dropped."""
    raw_from = str(header.get("from") or "")
    subject = str(header.get("subject") or "")
    sender = sanitize_email_sender(raw_from, identifier, key_secret)
    if sender is None:
        return None
    personal = sender.startswith("person-")
    # A reply or forward (Re:/Fwd: ...) is a conversation: its subject is discarded and carries no code signal,
    # otherwise "Fwd: Password for the office" would turn the forwarding person into an account with codes.
    discard = personal or bool(_CONVERSATION.match(subject))
    has_code = has_code_email(subject) and not discard  # computed before masking
    text = "" if discard else scrub_text(subject, identifier)
    return {"source": "email", "sender": sender, "text": text,
            "date": normalise_date(header.get("date")), "has_code": has_code}


def sanitize_import_item(item: dict, identifier: str | None, key_secret: bytes) -> dict | None:
    """One browser import item {"source", "sender", "text", "date", "has_code"} -> engine item.

    The browser is not trusted: everything is sanitised again. `has_code` is taken from the browser because
    it masks digits before upload, so the code can no longer be detected here."""
    source = item.get("source")
    raw_sender = str(item.get("sender") or "")
    raw_text = str(item.get("text") or "")
    has_code = bool(item.get("has_code"))
    if source == "email":
        sender = sanitize_email_sender(raw_sender, identifier, key_secret)
        if sender is None:
            return None
        personal = sender.startswith("person-")
        discard = personal or bool(_CONVERSATION.match(raw_text))  # same rule as sanitize_email_header
        text = "" if discard else scrub_text(raw_text, identifier)
        has_code = has_code and not discard
    elif source == "sms":
        sender = sanitize_sms_sender(raw_sender, identifier, key_secret)
        if sender is None:
            return None
        # A message from a phone number without a code is a conversation: its text is not needed.
        text = "" if sender.startswith("number-") and not has_code else scrub_text(raw_text, identifier)
    else:
        return None
    return {"source": source, "sender": sender, "text": text,
            "date": normalise_date(item.get("date")), "has_code": has_code}


def sanitize_breach(record: dict, identifier: str | None = None) -> dict | None:
    """An HIBP record (API keys Domain/Name/DataClasses/BreachDate, or the server's lower-case copy)."""
    domain = record.get("Domain", record.get("domain")) or ""
    name = record.get("Name", record.get("name")) or ""
    hint = scrub_text(str(domain or name), identifier)
    if not hint:
        return None
    classes = record.get("DataClasses", record.get("classes")) or []
    if not isinstance(classes, list):
        classes = []
    clean = [scrub_text(str(c), identifier) for c in classes if isinstance(c, str)]
    clean = [c for c in clean if c][:settings.MAX_CLASSES]
    return {"source": "breach", "service_hint": hint,
            "date": normalise_date(record.get("BreachDate", record.get("date"))), "classes": clean}


# ---------------------------------------------------------------- request
def provider_for(identifier_type: str, address: str | None) -> str:
    if identifier_type != "email" or not address or "@" not in address:
        return "none"
    domain = address.rsplit("@", 1)[1].strip().lower()
    table = {"gmail.com": "gmail", "googlemail.com": "gmail", "icloud.com": "icloud", "me.com": "icloud",
             "mac.com": "icloud", "outlook.com": "outlook", "hotmail.com": "outlook", "live.com": "outlook",
             "msn.com": "outlook", "yahoo.com": "yahoo", "inbox.lv": "inboxlv"}
    return table.get(domain, "other")


def _clean_states(user_states: dict | None) -> dict:
    out = {}
    for key, st in (user_states or {}).items():
        if not isinstance(st, dict) or st.get("status") not in STATUSES:
            continue
        out[str(key)] = {"status": st["status"],
                         "confirmed_active": bool(st.get("confirmed_active", False)),
                         "confirmed_dependency": bool(st.get("confirmed_dependency", False))}
    return out


def build_engine_request(*, today: str, identifier_type: str, provider: str, scenario: str,
                         deadline: str | None, breach_check: str, verification: str, synthetic: bool,
                         evidence: list, breach_evidence: list | None = None,
                         user_states: dict | None = None, source: str | None = None,
                         reports: list | None = None) -> dict:
    """Assembles an engine request from items that are ALREADY sanitised (they come from the
    sanitize_* functions above, usually via the analysis store). Items are copied with exactly the allowed
    keys; nothing is sanitised a second time, so stream keys and account ids stay stable across status
    updates. Breach items are included only when the check ran."""
    items = []
    for ev in evidence or []:
        if ev.get("source") in ("email", "sms"):
            items.append({k: ev.get(k) for k in ("source", "sender", "text", "date", "has_code")})
    if breach_check == "checked":
        for ev in breach_evidence or []:
            if ev.get("source") == "breach":
                items.append({k: ev.get(k) for k in ("source", "service_hint", "date", "classes")})
    req = {
        "schema_version": 1,
        "today": today,
        "identifier": {"type": identifier_type, "provider": provider},
        "scenario": scenario,
        "deadline": deadline,
        "breach_check": breach_check,
        "verification": verification,
        "synthetic": bool(synthetic),
        "evidence": items[:settings.MAX_EVIDENCE_ITEMS],
        "user_states": _clean_states(user_states),
    }
    if source is not None:
        req["source"] = source
    if reports is not None:
        req["reports"] = list(reports)
    return req


# ---------------------------------------------------------------- guard
def _check_date(value, field: str, nullable: bool) -> None:
    if value is None and nullable:
        return
    if not isinstance(value, str) or not ISO_DATE.match(value) or normalise_date(value) != value:
        raise PrivacyViolation(f"{field} is not an ISO date")


def _check_free_text(value, field: str, ident_pats: list, allow_at: bool = False) -> None:
    if not isinstance(value, str):
        raise PrivacyViolation(f"{field} is not a string")
    if DIGIT_RUN4.search(value):
        raise PrivacyViolation(f"{field} contains a run of 4+ digits")
    if not allow_at and "@" in value:
        raise PrivacyViolation(f"{field} contains '@'")
    if any(p.search(value) for p in ident_pats):
        raise PrivacyViolation(f"{field} contains the identifier")


def assert_engine_safe(request: dict, identifier: str | None = None) -> None:
    """Last check before the engine. Raises PrivacyViolation; never returns content in the message."""
    if not isinstance(request, dict):
        raise PrivacyViolation("request is not an object")
    extra = set(request) - ALLOWED_TOP
    if extra:
        raise PrivacyViolation("unexpected top-level key")
    ident = request.get("identifier")
    if not isinstance(ident, dict) or set(ident) - {"type", "provider"}:
        raise PrivacyViolation("identifier may hold only type and provider")
    if ident.get("type") not in ("email", "phone") or ident.get("provider") not in PROVIDERS:
        raise PrivacyViolation("identifier type or provider is not allowed")
    if request.get("scenario") not in SCENARIOS or request.get("breach_check") not in BREACH_STATES \
            or request.get("verification") not in VERIFICATIONS:
        raise PrivacyViolation("enum value not allowed")
    if "source" in request and request["source"] not in SOURCES:
        raise PrivacyViolation("source value not allowed")
    reports = request.get("reports", [])
    if not isinstance(reports, list) or any(r not in REPORT_FORMATS for r in reports):
        raise PrivacyViolation("reports value not allowed")
    _check_date(request.get("today"), "today", nullable=False)
    _check_date(request.get("deadline"), "deadline", nullable=True)
    pats = _identifier_patterns(identifier)
    evidence = request.get("evidence")
    if not isinstance(evidence, list):
        raise PrivacyViolation("evidence is not a list")
    for i, ev in enumerate(evidence):
        where = f"evidence[{i}]"
        if not isinstance(ev, dict):
            raise PrivacyViolation(f"{where} is not an object")
        src = ev.get("source")
        if src == "breach":
            if set(ev) - ALLOWED_BREACH:
                raise PrivacyViolation(f"{where} has an unexpected key")
            _check_free_text(ev.get("service_hint"), where + ".service_hint", pats)
            for c in ev.get("classes") or []:
                _check_free_text(c, where + ".classes[]", pats)
        elif src in ("email", "sms"):
            if set(ev) - ALLOWED_ITEM:
                raise PrivacyViolation(f"{where} has an unexpected key")
            _check_free_text(ev.get("sender"), where + ".sender", pats)
            _check_free_text(ev.get("text") or "", where + ".text", pats)
            if not isinstance(ev.get("has_code", False), bool):
                raise PrivacyViolation(f"{where}.has_code is not a boolean")
        else:
            raise PrivacyViolation(f"{where} has an unknown source")
        _check_date(ev.get("date"), where + ".date", nullable=True)
    states = request.get("user_states") or {}
    if not isinstance(states, dict):
        raise PrivacyViolation("user_states is not an object")
    for key, st in states.items():
        _check_free_text(key, "user_states key", pats)
        if not isinstance(st, dict) or set(st) - ALLOWED_STATE:
            raise PrivacyViolation("user_states entry has an unexpected key")
    # Whole-request search: the identifier must not appear anywhere, in any field.
    if identifier:
        blob = json.dumps(request, ensure_ascii=False)
        if identifier.strip().lower() in blob.lower():
            raise PrivacyViolation("request contains the identifier")
