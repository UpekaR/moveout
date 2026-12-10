"""Spy on the exact bytes sent to the engine during every flow (CLAUDE.md section 11, 2a item 6)."""
import json
import re

import pytest
from conftest import server, verify

from backend import sanitize
from backend.engine_client import EngineClient

ADDRESS = "kim.student@icloud.com"
APP_PASSWORD = "abcd efgh ijkl mnop"

HEADERS = [
    {"from": "Revolut <no-reply@revolut.com>", "subject": "Your code 482913 for kim.student@icloud.com",
     "date": "2026-11-02T10:00:00+00:00"},
    {"from": "Kim <kim.student@icloud.com>", "subject": "note to self 55512345", "date": None},
    {"from": "Anna Berzina <anna.berzina@gmail.com>", "subject": "Kim, call me on +371 2000 0000", "date": None},
    {"from": "Shop <orders@shop.example>", "subject": "Order 1234567 for kim.student", "date": None},
]
BREACHES = [{"name": "Canva", "title": "Canva", "domain": "canva.com", "date": "2019-05-24",
             "classes": ["Email addresses", "Passwords"]}]


def free_text_fields(payload: dict):
    for ev in payload["evidence"]:
        for key in ("sender", "text", "service_hint"):
            if key in ev and ev[key] is not None:
                yield key, ev[key]
        for c in ev.get("classes") or []:
            yield "classes", c


def assert_clean(raw: bytes, token: str, otp: str):
    text = raw.decode("utf-8")
    payload = json.loads(text)
    low = text.lower()
    assert ADDRESS not in low
    assert "kim.student" not in low
    assert APP_PASSWORD not in text and APP_PASSWORD.replace(" ", "") not in text
    assert token not in text
    assert otp not in text
    assert "value" not in payload["identifier"]
    for key, value in free_text_fields(payload):
        assert not re.search(r"\d{4,}", value), (key, value)
        if key in ("sender", "service_hint"):
            assert "@" not in value, (key, value)
    for ev in payload["evidence"]:  # ISO dates are present and allowed
        assert ev.get("date") is None or re.fullmatch(r"\d{4}-\d{2}-\d{2}", ev["date"])
    assert re.fullmatch(r"\d{4}-\d{2}-\d{2}", payload["today"])


def test_live_scan_breach_check_import_and_status_update_send_nothing_personal(client, rec, spy):
    rec.headers = HEADERS
    rec.breaches = BREACHES
    client.post("/api/start", json={"email": ADDRESS})
    otp = rec.codes[ADDRESS]
    token = client.post("/api/verify", json={"email": ADDRESS, "code": otp}).json()["token"]
    auth = {"Authorization": "Bearer " + token}

    r = client.post("/api/inbox", json={"app_password": APP_PASSWORD}, headers=auth)
    assert r.status_code == 200, r.text
    assert r.json()["scanned"] == 4 and r.json()["kept"] == 3  # self-sent mail dropped
    aid = r.json()["analysis_id"]
    assert client.get("/api/breaches", headers=auth).status_code == 200
    assert client.put(f"/api/analysis/{aid}/states", json={"user_states": {"revolut": {"status": "migrated"}}},
                      headers=auth).status_code == 200
    r = client.post("/api/analyze", json={
        "identifier_type": "email", "identifier": ADDRESS, "synthetic": False, "evidence": [
            {"source": "email", "sender": f"Kim <{ADDRESS}>", "text": "self", "date": None, "has_code": False},
            {"source": "email", "sender": "Bank <hello@bank.example>", "text": f"Hi {ADDRESS}, code ••••",
             "date": None, "has_code": True},
            {"source": "sms", "sender": "+37120000000", "text": "Hi Kim, see you 18:00", "date": None,
             "has_code": False}]})
    assert r.status_code == 200, r.text

    assert len(spy) == 4  # scan, breach check, status update, import
    for raw in spy:
        assert_clean(raw, token, otp)
    scan = json.loads(spy[0])
    assert all(e["sender"] != "" for e in scan["evidence"])
    assert any(e["sender"].startswith("person-") and e["text"] == "" for e in scan["evidence"])


def test_status_update_sends_identical_evidence(client, rec, spy):
    auth = verify(client, rec)
    aid = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis_id"]
    client.put(f"/api/analysis/{aid}/states", json={"user_states": {"revolut": {"status": "migrated"}}},
               headers=auth)
    first, second = json.loads(spy[0]), json.loads(spy[1])
    assert first["evidence"] == second["evidence"]  # stored once, never sanitised again
    assert second["user_states"]["revolut"]["status"] == "migrated"


def base_request(**over):
    req = {"schema_version": 1, "today": "2026-12-10", "identifier": {"type": "email", "provider": "icloud"},
           "scenario": "graduation", "deadline": None, "breach_check": "not_checked", "verification": "none",
           "synthetic": False, "evidence": [], "user_states": {}}
    req.update(over)
    return req


@pytest.mark.parametrize("req", [
    base_request(evidence=[{"source": "email", "sender": "x@y.com", "text": "", "date": None, "has_code": False}]),
    base_request(evidence=[{"source": "sms", "sender": "SEB", "text": "code 482913", "date": None, "has_code": True}]),
    base_request(evidence=[{"source": "sms", "sender": "SEB", "text": "for kim.student", "date": None,
                            "has_code": False}]),
    base_request(evidence=[{"source": "breach", "service_hint": "a@b.c", "date": None, "classes": []}]),
    base_request(evidence=[{"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False,
                            "body": "x"}]),
    base_request(identifier={"type": "email", "provider": "icloud", "value": ADDRESS}),
    base_request(token="x"),
])
def test_guard_blocks_before_subprocess_starts(monkeypatch, req):
    calls = []
    from backend import engine_client
    monkeypatch.setattr(engine_client.subprocess, "run", lambda *a, **k: calls.append(1))
    with pytest.raises(sanitize.PrivacyViolation):
        EngineClient().analyse(req, ADDRESS)
    assert calls == []


def test_privacy_violation_maps_to_500_without_details(client, rec, monkeypatch):
    auth = verify(client, rec)

    def leaky(header, identifier, key):
        return {"source": "email", "sender": "leak@example.com", "text": "", "date": None, "has_code": False}
    monkeypatch.setattr(server.sanitize, "sanitize_email_header", leaky)
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    assert r.status_code == 500
    assert r.json()["detail"] == "Analysis blocked by privacy check."
