"""In-memory analysis store (CLAUDE.md section 2a item 7).

Holds only sanitised engine items, never raw headers, identifiers, passwords or codes. Nothing is written
to disk. Thread-safe. Expiry: 30 minutes, sliding on every successful get. A live analysis belongs to the
verified session token; import and demo analyses to a random owner secret (only its hash is kept).
"""
import hashlib
import hmac
import secrets
import threading
import time
from dataclasses import dataclass, field

from backend import settings

KINDS = ("live", "import", "demo")


def owner_for_secret(owner_secret: str) -> str:
    return "secret:" + hashlib.sha256(owner_secret.encode("utf-8")).hexdigest()


def owner_for_session(token: str) -> str:
    return "session:" + hashlib.sha256(token.encode("utf-8")).hexdigest()


@dataclass
class Analysis:
    id: str
    owner: str
    kind: str                      # "live" | "import" | "demo"
    synthetic: bool
    verification: str              # "email_otp" | "simulated" | "none"
    identifier_type: str
    provider: str
    scenario: str
    deadline: str | None
    breach_check: str              # "not_checked" | "checked" | "unavailable"
    email_evidence: list = field(default_factory=list)   # sanitised email/sms items only
    breach_evidence: list = field(default_factory=list)  # sanitised breach items only
    user_states: dict = field(default_factory=dict)
    dropped_self_sent: int | None = None  # live scans only: items dropped because you sent them yourself
    expires: float = 0.0
    created: float = 0.0

    def __setattr__(self, name, value):
        # kind and synthetic never change after creation (clarification 9).
        if name in ("kind", "synthetic", "id", "owner") and name in self.__dict__:
            raise AttributeError(f"{name} cannot change")
        super().__setattr__(name, value)


class AnalysisStore:
    def __init__(self, ttl: float = settings.ANALYSIS_TTL, per_owner: int = settings.ANALYSES_PER_OWNER,
                 total: int = settings.ANALYSES_TOTAL, clock=time.time):
        self.ttl, self.per_owner, self.total, self.clock = ttl, per_owner, total, clock
        self._items: dict = {}
        self._lock = threading.Lock()

    def _purge(self) -> None:
        t = self.clock()
        for aid in [a for a, x in self._items.items() if x.expires < t]:
            self._items.pop(aid, None)

    def create(self, *, owner: str, kind: str, synthetic: bool, verification: str, identifier_type: str,
               provider: str, scenario: str, deadline: str | None, breach_check: str,
               email_evidence: list | None = None, breach_evidence: list | None = None,
               user_states: dict | None = None) -> Analysis:
        if kind not in KINDS:
            raise ValueError("unknown analysis kind")
        if (kind == "demo") != bool(synthetic):
            raise ValueError("demo analyses are synthetic and only demo analyses are")
        with self._lock:
            self._purge()
            t = self.clock()
            mine = sorted((x for x in self._items.values() if x.owner == owner), key=lambda x: x.created)
            while len(mine) >= self.per_owner:
                self._items.pop(mine.pop(0).id, None)
            while len(self._items) >= self.total:
                oldest = min(self._items.values(), key=lambda x: x.created)
                self._items.pop(oldest.id, None)
            a = Analysis(id=secrets.token_urlsafe(16), owner=owner, kind=kind, synthetic=bool(synthetic),
                         verification=verification, identifier_type=identifier_type, provider=provider,
                         scenario=scenario, deadline=deadline, breach_check=breach_check,
                         email_evidence=list(email_evidence or []), breach_evidence=list(breach_evidence or []),
                         user_states=dict(user_states or {}), expires=t + self.ttl, created=t)
            self._items[a.id] = a
            return a

    def get(self, analysis_id: str, owner: str) -> Analysis | None:
        """None for unknown, expired or wrong-owner ids (the API answers 404 for all three)."""
        with self._lock:
            self._purge()
            a = self._items.get(analysis_id or "")
            if a is None or not hmac.compare_digest(a.owner, owner or ""):
                return None
            a.expires = self.clock() + self.ttl
            return a

    def live_for(self, owner: str) -> Analysis | None:
        """The one live analysis of a session, if any."""
        with self._lock:
            self._purge()
            for a in self._items.values():
                if a.kind == "live" and hmac.compare_digest(a.owner, owner):
                    a.expires = self.clock() + self.ttl
                    return a
            return None

    def end_owner(self, owner: str) -> None:
        """Called when a session ends: its live analysis goes with it."""
        with self._lock:
            for aid in [a for a, x in self._items.items() if x.owner == owner and x.kind == "live"]:
                self._items.pop(aid, None)

    def clear(self) -> None:
        with self._lock:
            self._items.clear()

    def __len__(self) -> int:
        with self._lock:
            self._purge()
            return len(self._items)
