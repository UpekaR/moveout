"""XSS: markup in senders stays inert data; the page uses text nodes only and has no inline code."""
import re

from conftest import ROOT

JS = (ROOT / "static" / "app.js").read_text(encoding="utf-8")
HTML = (ROOT / "static" / "index.html").read_text(encoding="utf-8")
PAYLOAD = "<img src=x onerror=alert(1)>"


def test_markup_sender_is_returned_as_plain_data(client):
    r = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": PAYLOAD, "text": "Your code ••••", "date": None, "has_code": True},
        {"source": "sms", "sender": "Nova<script>alert(1)</script>", "text": "code ••••", "date": None,
         "has_code": True}]})
    assert r.status_code == 200
    assert r.headers["content-type"].startswith("application/json")
    for acc in r.json()["analysis"]["accounts"]:
        assert acc["url"] == "" or acc["url"].startswith("https://")


def test_no_html_string_apis_in_app_js():
    for api in ("innerHTML", "outerHTML", "insertAdjacentHTML", "document.write", "eval(", "new Function",
                "setTimeout('", 'setTimeout("'):
        assert api not in JS, api


def test_links_only_through_safe_href():
    assert "function safeHref" in JS
    for m in re.finditer(r"href\s*:", JS):
        line = JS[m.start():m.start() + 80]
        assert "safeHref" in line or "href: ''" in line or "href: '#" in line, line
    assert "rel: 'noopener noreferrer'" in JS


def test_no_inline_script_or_handlers_in_html():
    assert not re.search(r"<script(?![^>]*\bsrc=)[^>]*>", HTML)
    assert not re.search(r"\son[a-z]+\s*=", HTML, re.IGNORECASE)
    assert "javascript:" not in HTML.lower()
    assert "style=" not in HTML and "<style" not in HTML  # required by CSP style-src 'self'
    assert "setAttribute('style'" not in JS and "cssText" not in JS  # dynamic widths only through the CSSOM


def test_events_wired_with_addEventListener():
    assert "addEventListener" in JS
    assert not re.search(r"\.on(click|change|input|submit|load)\s*=", JS)
