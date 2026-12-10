"""Faithful Python port of the v0.1 EMAIL classifier, for the synthetic regression only.

Source: `git show v0.1:static/index.html`, the catalog `C`, `MAILCODE`, `nameFrom()` and `add()` (email branch).
v0.1 ran this in the browser on the raw From header and subject of each message:

    const hay = m.kind==='email' ? m.from : ...;            // the whole From header, address included
    const isCode = MAILCODE.test(m.text);                    // m.text is the subject
    let svc = C.find(s => s.re.test(hay));                   // first catalog regex that matches wins
    if (!svc) { if (!isCode) return;                         // unknown sender counts only with an account word
                svc = {id: 'u:' + nameFrom(m.from).toLowerCase(), ...}; }

There was no self-sent check, no personal-mail filter and no Re:/Fwd: handling. JavaScript regexes without the
`u` flag treat `\\b`, `\\w` and `\\d` as ASCII, hence `re.ASCII` here. Nothing in this module is used by the app.
"""
import re

_FLAGS = re.IGNORECASE | re.ASCII

# (id, name, category, regex): the 34 rows of v0.1's catalog, in v0.1's order (order decides ties).
CATALOG = [
    ('google', 'Google', 'core', r"google|\bG-\d{6}"),
    ('microsoft', 'Microsoft', 'core', r"microsoft|outlook|hotmail"),
    ('apple', 'Apple ID', 'core', r"\bapple\b|icloud"),
    ('swedbank', 'Swedbank', 'bank', r"swedbank"),
    ('seb', 'SEB', 'bank', r"\bSEB\b"),
    ('citadele', 'Citadele', 'bank', r"citadele"),
    ('luminor', 'Luminor', 'bank', r"luminor"),
    ('revolut', 'Revolut', 'bank', r"revolut"),
    ('paypal', 'PayPal', 'pay', r"paypal"),
    ('wise', 'Wise', 'pay', r"\bwise\b"),
    ('binance', 'Binance', 'pay', r"binance"),
    ('smartid', 'Smart-ID', 'id', r"smart-?id"),
    ('latvija', 'Latvija.lv / eParaksts', 'id', r"latvija\.lv|e-?paraksts"),
    ('whatsapp', 'WhatsApp', 'msg', r"whatsapp"),
    ('telegram', 'Telegram', 'msg', r"telegram"),
    ('signal', 'Signal', 'msg', r"\bsignal\b"),
    ('facebook', 'Facebook', 'social', r"facebook|\bFB-\d"),
    ('instagram', 'Instagram', 'social', r"instagram"),
    ('tiktok', 'TikTok', 'social', r"tiktok"),
    ('x', 'X (Twitter)', 'social', r"twitter|\bx\.com"),
    ('linkedin', 'LinkedIn', 'social', r"linkedin"),
    ('github', 'GitHub', 'dev', r"github"),
    ('ss', 'ss.lv', 'shop', r"ss\.lv|ss\.com"),
    ('omniva', 'Omniva', 'shop', r"omniva"),
    ('dpd', 'DPD', 'shop', r"\bDPD\b"),
    ('wolt', 'Wolt', 'shop', r"wolt"),
    ('amazon', 'Amazon', 'shop', r"amazon"),
    ('bolt', 'Bolt', 'move', r"\bbolt\b"),
    ('uber', 'Uber', 'move', r"\buber\b"),
    ('airbaltic', 'airBaltic', 'move', r"airbaltic"),
    ('booking', 'Booking.com', 'move', r"booking\.com|\bbooking\b"),
    ('steam', 'Steam', 'fun', r"steam"),
    ('discord', 'Discord', 'fun', r"discord"),
    ('spotify', 'Spotify', 'fun', r"spotify"),
]
_COMPILED = [(i, re.compile(p, _FLAGS)) for i, _n, _c, p in CATALOG]

MAILCODE = re.compile(r"(code|verif|password|reset|security|sign.?in|log.?in|confirm|welcome|account)", _FLAGS)
_NAME = re.compile(r'^\s*"?([^"<]+?)"?\s*<([^>]+)>', _FLAGS)
_AT = re.compile(r"@([\w.-]+)", _FLAGS)


def name_from(from_header: str) -> str:
    """v0.1 nameFrom(): the display name, else the domain after @, else the trimmed header."""
    m = _NAME.search(from_header)
    if m:
        return m.group(1).strip()
    at = _AT.search(from_header)
    return at.group(1) if at else from_header.strip()


def account_id(from_header: str, subject: str) -> str | None:
    """The account id v0.1 would file this message under, or None when it was skipped."""
    for sid, rx in _COMPILED:
        if rx.search(from_header):
            return sid
    if not MAILCODE.search(subject):
        return None
    return "u:" + (name_from(from_header) or "Unknown sender").lower()


def classify(messages: list) -> set:
    """The set of account ids v0.1 would show for these {from, subject} messages (its account count = len)."""
    ids = (account_id(m.get("from") or "", m.get("subject") or "") for m in messages)
    return {i for i in ids if i is not None}
