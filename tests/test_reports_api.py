"""GET /api/analysis/{id}/report: owner rules, formats, headers, filenames, and no identifier leakage."""
import re

import pytest
from conftest import server, verify

ME = "zqtester.alpha@gmail.com"  # distinctive, so any leak (address or local part) is easy to find
MARKER = "Velvetmoon"            # appears only inside a subject: reports must never contain subjects

LEAKY_HEADERS = [
    {"from": "Revolut <no-reply@revolut.com>", "subject": f"Code for {ME}: 123456", "date": "2026-12-01"},
    {"from": "zqtester.alpha Newsletter <news@quartzshop.example>",
     "subject": "Welcome zqtester.alpha, confirm your account", "date": "2026-11-20"},
    {"from": "<zqtester.alpha@quartzmail.example>", "subject": "Verify your account", "date": "2026-11-10"},
    {"from": "Zq Tester <ZQTESTER.ALPHA@gmail.com>", "subject": "note to self: bank login", "date": "2026-11-05"},
    {"from": "Friend Demo <friend.demo@gmail.com>", "subject": "hi zqtester, your account of the trip", "date": None},
    {"from": "Amazon.de <bestellbestaetigung@amazon.de>", "subject": f"Your {MARKER} lamp order", "date": "2026-10-01"},
    {"from": "Spotify <no-reply@spotify.com>", "subject": f"{MARKER} playlist for zqtester.alpha", "date": None},
]
IMPORT = {"identifier_type": "email", "synthetic": False, "evidence": [
    {"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "Your code", "date": None, "has_code": True}]}


def live(client, rec, address=ME):
    rec.headers = list(LEAKY_HEADERS)
    auth = verify(client, rec, address)
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    assert r.status_code == 200, r.text
    return r.json()["analysis_id"], auth


def get_report(client, aid, fmt, headers):
    return client.get(f"/api/analysis/{aid}/report", params={"format": fmt}, headers=headers)


@pytest.mark.parametrize("fmt", ["markdown", "html"])
def test_live_report_contains_no_identifier_subject_or_code(client, rec, fmt):
    aid, auth = live(client, rec)
    r = get_report(client, aid, fmt, auth)
    assert r.status_code == 200
    text = r.text.lower()
    for leak in (ME, "zqtester", "@gmail.com", MARKER.lower(), "123456", "person-", "note to self", "lamp order"):
        assert leak not in text, leak
    assert "inbox access verified" not in text  # dev mode in tests: simulated, and the report says so
    assert "simulated verification" in text.replace("&#8212;", "—")
    assert "this report does not include the address or number being retired." in text
    assert "store it securely" in text


def test_report_reuses_stored_evidence(client, rec):
    aid, auth = live(client, rec)
    for fmt in ("markdown", "html", "markdown"):
        assert get_report(client, aid, fmt, auth).status_code == 200
    assert rec.fetch_calls == 1


def test_report_headers_and_filenames(client, rec):
    aid, auth = live(client, rec)
    r = get_report(client, aid, "html", auth)
    assert r.headers["content-type"] == "text/html; charset=utf-8"
    assert re.fullmatch(r'attachment; filename="MoveOut-report-\d{4}-\d{2}-\d{2}\.html"', r.headers["content-disposition"])
    assert r.headers["cache-control"] == "no-store"
    assert "default-src 'self'" in r.headers["content-security-policy"]
    assert r.headers["x-content-type-options"] == "nosniff"
    assert r.text.startswith("<!DOCTYPE html>") and "<script" not in r.text
    r = get_report(client, aid, "markdown", auth)
    assert r.headers["content-type"] == "text/markdown; charset=utf-8"
    assert re.fullmatch(r'attachment; filename="MoveOut-report-\d{4}-\d{2}-\d{2}\.md"', r.headers["content-disposition"])
    assert r.text.startswith("# MoveOut migration report")
    assert "| Data source | Live mailbox scan |" in r.text


def test_email_otp_wording_is_inbox_access(client, rec, monkeypatch):
    monkeypatch.setattr(server, "DEV", False)
    aid, auth = live(client, rec)
    md = get_report(client, aid, "markdown", auth).text
    assert "| Verification | Inbox access verified by email code |" in md
    assert "Ownership verified" not in md and "ownership verified" not in md


def test_import_report_wording(client):
    imp = client.post("/api/analyze", json=IMPORT).json()
    r = get_report(client, imp["analysis_id"], "markdown", {"X-Analysis-Secret": imp["owner_secret"]})
    assert r.status_code == 200
    assert "| Data source | Imported file |" in r.text
    assert "| Verification | Imported file — ownership not verified |" in r.text
    assert "SYNTHETIC" not in r.text and "SYNTHETIC" not in r.headers["content-disposition"]


@pytest.mark.parametrize("fmt,ext", [("markdown", "md"), ("html", "html")])
def test_demo_report_filename_and_banner(client, fmt, ext):
    d = client.post("/api/demo/start", json={"dataset": "email"}).json()
    r = get_report(client, d["analysis_id"], fmt, {"X-Analysis-Secret": d["owner_secret"]})
    assert r.status_code == 200
    assert re.fullmatch(rf'attachment; filename="SYNTHETIC-MoveOut-demo-report-\d{{4}}-\d{{2}}-\d{{2}}\.{ext}"',
                        r.headers["content-disposition"])
    assert "SYNTHETIC DEMO DATA" in r.text
    assert "alex.demo" not in r.text.lower() and "example.org" not in r.text.lower()


def test_owner_rules(client, rec):
    aid, auth = live(client, rec)
    imp = client.post("/api/analyze", json=IMPORT).json()
    sec = {"X-Analysis-Secret": imp["owner_secret"]}
    other_auth = verify(client, rec, "someone.else@gmail.com")
    assert get_report(client, aid, "html", {}).status_code == 404
    assert get_report(client, aid, "html", other_auth).status_code == 404       # another session
    assert get_report(client, aid, "html", sec).status_code == 404              # an import secret cannot open live
    assert get_report(client, imp["analysis_id"], "html", auth).status_code == 404  # a session cannot open an import
    assert get_report(client, imp["analysis_id"], "html", {"X-Analysis-Secret": "guess"}).status_code == 404
    assert get_report(client, "no-such-id", "html", sec).status_code == 404
    assert get_report(client, imp["analysis_id"], "html", sec).status_code == 200


@pytest.mark.parametrize("fmt", ["pdf", "json", "HTML", "", "markdown;html"])
def test_invalid_format_400(client, fmt):
    imp = client.post("/api/analyze", json=IMPORT).json()
    r = get_report(client, imp["analysis_id"], fmt, {"X-Analysis-Secret": imp["owner_secret"]})
    assert r.status_code == 400
    assert fmt not in r.json()["detail"] or fmt == ""


def test_report_rate_limit(client):
    imp = client.post("/api/analyze", json=IMPORT).json()
    sec = {"X-Analysis-Secret": imp["owner_secret"]}
    codes = [get_report(client, imp["analysis_id"], "markdown", sec).status_code for _ in range(31)]
    assert codes[:30] == [200] * 30 and codes[30] == 429


def test_expired_analysis_404(client):
    imp = client.post("/api/analyze", json=IMPORT).json()
    server.STORE.clear()
    assert get_report(client, imp["analysis_id"], "html", {"X-Analysis-Secret": imp["owner_secret"]}).status_code == 404


def test_hostile_sender_is_escaped_in_report(client):
    body = {"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": "<img src=x onerror=alert(1)>", "text": "Your code ••••", "date": None,
         "has_code": True}]}
    imp = client.post("/api/analyze", json=body).json()
    html = get_report(client, imp["analysis_id"], "html", {"X-Analysis-Secret": imp["owner_secret"]}).text
    assert "<img" not in html and "<script" not in html and "href" not in html
