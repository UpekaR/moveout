"""Offline demo mode: server-side synthetic datasets, the normal sanitiser and engine path, strict separation."""
import json
import re

import pytest
from conftest import server, verify

FIXED_TODAY = "2026-12-10"


@pytest.fixture
def fixed_today(monkeypatch):
    monkeypatch.setattr(server, "today_iso", lambda: FIXED_TODAY)


def start(client, dataset="email", **extra):
    r = client.post("/api/demo/start", json={"dataset": dataset, **extra})
    assert r.status_code == 200, r.text
    return r.json()


def sec(d):
    return {"X-Analysis-Secret": d["owner_secret"]}


@pytest.mark.parametrize("dataset,itype", [("email", "email"), ("phone", "phone")])
def test_both_datasets_load_and_are_marked_synthetic(client, dataset, itype):
    d = start(client, dataset)
    a = d["analysis"]
    assert a["synthetic"] is True and a["verification"] == "none" and a["source"] == "demo"
    assert a["identifier_type"] == itype and a["breach_check"] == "not_checked"
    assert a["summary"]["total"] > 20
    stored = server.STORE._items[d["analysis_id"]]
    assert (stored.kind, stored.synthetic, stored.verification) == ("demo", True, "none")
    assert "SYNTHETIC DEMO DATA" in a["report_markdown"]


def test_demo_evidence_goes_through_the_sanitiser(client, spy):
    start(client, "email")
    start(client, "phone")
    assert len(spy) == 2
    for payload in spy:
        raw = payload.decode("utf-8")
        req = json.loads(raw)
        assert req["synthetic"] is True and req["source"] == "demo" and req["verification"] == "none"
        for item in req["evidence"]:
            for field in ("sender", "text", "service_hint"):
                value = item.get(field) or ""
                assert "@" not in value, value
                assert not re.search(r"\d{4,}", value), value
        assert "alex.demo" not in raw.lower()


def test_self_sent_people_and_reply_threads_are_handled(client):
    a = start(client, "email")
    s = a["analysis"]["summary"]
    assert a["dropped_self_sent"] == 3
    assert s["ignored_personal"] >= 10 and s["ignored_unmatched"] >= 10 and s["merged_duplicates"] >= 5
    ids = {x["id"] for x in a["analysis"]["accounts"]}
    assert "apple" in ids and not any("appleid" in i for i in ids)  # aliases merged into one Apple account
    assert not any(i.startswith("u:") and ("gmail" in i or "icloud" in i) for i in ids)


def test_demo_breaches_only_for_demo_email_analyses(client, rec):
    d = start(client, "email")
    r = client.post(f"/api/demo/{d['analysis_id']}/breaches", headers=sec(d))
    assert r.status_code == 200
    body = r.json()
    assert body["breach_check"] == "checked" and len(body["breaches"]) == 3
    assert any("Passwords" in b["classes"] for b in body["breaches"])
    assert body["analysis"]["breach_check"] == "checked"
    # phone demo: no breach step
    p = start(client, "phone")
    assert client.post(f"/api/demo/{p['analysis_id']}/breaches", headers=sec(p)).status_code == 400
    # an import analysis is not a demo analysis
    imp = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": [
        {"source": "email", "sender": "Revolut <revolut.com>", "text": "code", "date": None, "has_code": True}]}).json()
    assert client.post(f"/api/demo/{imp['analysis_id']}/breaches", headers=sec(imp)).status_code == 404
    # a live analysis is never reachable through the demo endpoint, with or without its session
    auth = verify(client, rec)
    live = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert client.post(f"/api/demo/{live['analysis_id']}/breaches", headers=auth).status_code == 404
    assert client.post(f"/api/demo/{d['analysis_id']}/breaches", headers=auth).status_code == 404  # no secret


def test_demo_never_touches_session_imap_or_hibp(client, rec, monkeypatch):
    def boom(*_a, **_k):
        raise AssertionError("demo must not call this")
    monkeypatch.setattr(server, "fetch_headers", boom)
    monkeypatch.setattr(server, "hibp_lookup", boom)
    monkeypatch.setattr(server, "send_code", boom)
    d = start(client, "email")
    assert client.post(f"/api/demo/{d['analysis_id']}/breaches", headers=sec(d)).status_code == 200
    assert server.sessions == {}


def test_demo_accepts_no_client_evidence(client):
    r = client.post("/api/demo/start", json={"dataset": "email", "evidence": [
        {"source": "email", "sender": "Bank <x.example>", "text": "code", "date": None, "has_code": True}]})
    assert r.status_code == 422
    assert client.post("/api/demo/start", json={"dataset": "contacts"}).status_code == 422
    assert client.post("/api/demo/start", json={"dataset": "phone", "scenario": "graduation"}).status_code == 400


def test_analyze_rejects_synthetic(client):
    r = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": True, "evidence": [
        {"source": "sms", "sender": "SEB", "text": "code ••••", "date": None, "has_code": True}]})
    assert r.status_code == 400
    assert "demo" in r.json()["detail"].lower()


def test_demo_and_live_cannot_open_each_other(client, rec):
    d = start(client, "email")
    auth = verify(client, rec)
    live = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    states = {"user_states": {"revolut": {"status": "migrated"}}}
    # demo secret cannot touch the live analysis; the session cannot touch the demo analysis
    assert client.put(f"/api/analysis/{live['analysis_id']}/states", json=states, headers=sec(d)).status_code == 404
    assert client.put(f"/api/analysis/{d['analysis_id']}/states", json=states, headers=auth).status_code == 404
    assert client.get(f"/api/analysis/{live['analysis_id']}/report", headers=sec(d)).status_code == 404
    assert client.get(f"/api/analysis/{d['analysis_id']}/report", headers=auth).status_code == 404
    a, b = server.STORE._items[d["analysis_id"]], server.STORE._items[live["analysis_id"]]
    assert a.owner != b.owner and (a.kind, b.kind) == ("demo", "live")
    assert not any(item in b.email_evidence for item in a.email_evidence)


def test_states_settings_and_reports_work_for_demo(client):
    d = start(client, "email")
    aid = d["analysis_id"]
    first = d["analysis"]["accounts"][0]
    r = client.put(f"/api/analysis/{aid}/states", headers=sec(d),
                   json={"user_states": {first["id"]: {"status": "migrated"}}})
    assert r.status_code == 200
    after = next(x for x in r.json()["analysis"]["accounts"] if x["id"] == first["id"])
    assert after["resolved"] is True and after["score"] == first["score"]  # status never changes the score
    r = client.put(f"/api/analysis/{aid}/settings", headers=sec(d), json={"scenario": "leaving_job", "deadline": None})
    assert r.status_code == 200 and r.json()["analysis"]["synthetic"] is True
    for fmt in ("markdown", "html"):
        assert client.get(f"/api/analysis/{aid}/report", params={"format": fmt}, headers=sec(d)).status_code == 200


def test_fixed_today_expected_totals(client, fixed_today):
    """Presentation numbers. Dates are relative (today - days_ago), so these hold for any date; a fixed
    today keeps the engine run identical. Any change to data, catalog or rules shows up here."""
    e = start(client, "email")
    s = e["analysis"]["summary"]
    assert e["analysis"]["today"] == FIXED_TODAY
    assert (s["total"], s["by_level"]) == (37, {"critical": 4, "high": 18, "medium": 15, "low": 0})
    assert (s["ignored_personal"], s["ignored_unmatched"], s["merged_duplicates"], e["dropped_self_sent"]) == (13, 16, 8, 3)
    b = client.post(f"/api/demo/{e['analysis_id']}/breaches", headers=sec(e)).json()["analysis"]["summary"]
    assert (b["total"], b["by_level"]) == (37, {"critical": 4, "high": 15, "medium": 16, "low": 2})  # all four levels
    p = start(client, "phone")["analysis"]["summary"]
    assert (p["total"], p["by_level"]) == (32, {"critical": 5, "high": 26, "medium": 1, "low": 0})
    assert (p["ignored_personal"], p["ignored_unmatched"], p["merged_duplicates"]) == (0, 6, 0)


def test_demo_rate_limit(client):
    codes = [client.post("/api/demo/start", json={"dataset": "phone"}).status_code for _ in range(31)]
    assert codes[:30] == [200] * 30 and codes[30] == 429


def test_config_demo_default(client, monkeypatch):
    from backend import settings
    assert client.get("/api/config").json()["demo_default"] is settings.DEMO_DEFAULT
    monkeypatch.setattr(settings, "DEMO_DEFAULT", True)
    assert client.get("/api/config").json()["demo_default"] is True


def test_demo_data_missing_is_a_clear_500(client, monkeypatch, tmp_path):
    from backend import demo
    monkeypatch.setattr(demo, "DEMO_DIR", tmp_path)
    r = client.post("/api/demo/start", json={"dataset": "email"})
    assert r.status_code == 500 and "demo" in r.json()["detail"]


def test_demo_banner_can_stay_on_screen_while_scrolling():
    """Phase 5 fix: the banner used to sit inside <header>, so position: sticky could never move it and it scrolled
    away. It now lives in a wrapper directly under <body> that sticks while the banner is shown (CLAUDE.md 2a item 9:
    the banner shows on every screen)."""
    root = __import__("pathlib").Path(__file__).resolve().parent.parent
    html = (root / "static" / "index.html").read_text(encoding="utf-8")
    css = (root / "static" / "app.css").read_text(encoding="utf-8")
    header = html[html.index("<header"):html.index("</header>")]
    assert 'id="demoBanner"' not in header
    between = html[html.index("</header>"):html.index("<main")]
    assert '<div class="wrap sticky-top">' in between and 'id="demoBanner"' in between
    assert ".sticky-top:has(> .demo-banner:not([hidden])){position:sticky;top:0" in css
