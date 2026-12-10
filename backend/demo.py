"""Offline synthetic datasets (CLAUDE.md section 13).

Reads only files in demo/. Never touches the network, a session, IMAP or HIBP, and accepts nothing from the
client except the dataset name. Records go through the same sanitiser functions as real data:
  email headers -> sanitize.sanitize_email_header   (as /api/inbox)
  SMS messages  -> sanitize.sanitize_import_item    (as /api/analyze, has_code computed before masking)
  breaches      -> sanitize.sanitize_breach         (as /api/breaches)
Dates are computed at load time as today - days_ago, so the demo stays current.
"""
import json
from datetime import date, timedelta
from email.utils import parseaddr

from backend import sanitize, settings

DEMO_DIR = settings.PROJECT_ROOT / "demo"
DEMO_EMAIL = "alex.demo@example.org"  # the invented person's address: used only server-side, for the self-sent rule
DATASETS = ("email", "phone")


def _load(name: str):
    with open(DEMO_DIR / name, encoding="utf-8") as f:
        return json.load(f)


def _when(today: str, days_ago) -> str | None:
    if not isinstance(days_ago, int) or days_ago < 0:
        return None
    return (date.fromisoformat(today) - timedelta(days=days_ago)).isoformat()


def email_items(today: str, key: bytes) -> tuple[list, int]:
    """Sanitised email items for the inbox dataset, and how many self-sent messages were dropped."""
    records = _load("demo_inbox.json")["messages"]
    self_sent = sum(1 for m in records if sanitize.same_email(parseaddr(m["from"])[1], DEMO_EMAIL))
    items = [sanitize.sanitize_email_header({"from": m["from"], "subject": m["subject"],
                                             "date": _when(today, m.get("days_ago"))}, DEMO_EMAIL, key)
             for m in records]
    return [x for x in items if x is not None], self_sent


def sms_items(today: str, key: bytes) -> list:
    """Sanitised SMS items for the phone dataset."""
    out = []
    for m in _load("demo_sms.json")["messages"]:
        body = m["body"]
        item = {"source": "sms", "sender": m["sender"], "text": body, "date": _when(today, m.get("days_ago")),
                "has_code": sanitize.has_code_sms(body)}  # computed before masking, as the browser does
        clean = sanitize.sanitize_import_item(item, None, key)
        if clean is not None:
            out.append(clean)
    return out


def breach_records() -> list:
    """The synthetic breach list in the shape hibp_lookup returns (lower-case keys)."""
    return [{"name": b.get("Name", ""), "title": b.get("Title", ""), "domain": b.get("Domain", ""),
             "date": b.get("BreachDate", ""), "classes": b.get("DataClasses", [])}
            for b in _load("demo_breaches.json")]


def breach_items() -> list:
    items = [sanitize.sanitize_breach(b, DEMO_EMAIL) for b in breach_records()]
    return [x for x in items if x is not None]
