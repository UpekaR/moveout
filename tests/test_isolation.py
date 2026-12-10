"""Synthetic vs real data and simulated vs real verification stay distinguishable (CLAUDE.md 2a items 9-10)."""
from fastapi.testclient import TestClient

from conftest import server, verify

SAMPLE = [{"source": "sms", "sender": "NovaPay", "text": "Your code ••••••", "date": None, "has_code": True}]


def test_synthetic_import_and_live_scan_stay_separate(client, rec):
    # Phase 4: synthetic data comes only from the demo endpoint; a client cannot label its own evidence synthetic
    assert client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": True,
                                             "evidence": SAMPLE}).status_code == 400
    demo = client.post("/api/demo/start", json={"dataset": "phone"}).json()
    assert demo["analysis"]["synthetic"] is True
    auth = verify(client, rec)
    live = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert live["analysis_id"] != demo["analysis_id"]
    assert live["analysis"]["synthetic"] is False
    assert "u:sms:novapay" not in {a["id"] for a in live["analysis"]["accounts"]}
    assert "u:sms:novapay" in {a["id"] for a in demo["analysis"]["accounts"]}
    assert "spotify" in {a["id"] for a in live["analysis"]["accounts"]}
    a = next(x for x in server.STORE._items.values() if x.id == demo["analysis_id"])
    assert (a.kind, a.synthetic) == ("demo", True)
    b = next(x for x in server.STORE._items.values() if x.id == live["analysis_id"])
    assert (b.kind, b.synthetic) == ("live", False)
    assert a.owner != b.owner
    assert not any(item in b.email_evidence for item in a.email_evidence)


def test_import_is_not_synthetic_unless_requested(client):
    r = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": SAMPLE}).json()
    assert r["analysis"]["synthetic"] is False
    assert r["analysis"]["verification"] == "none"


def test_simulated_verification_visible_everywhere(client, rec):
    r = client.post("/api/start", json={"email": "me@gmail.com"})
    assert r.json()["verification"] == "simulated"
    r = client.post("/api/verify", json={"email": "me@gmail.com", "code": rec.codes["me@gmail.com"]})
    assert r.json()["verification"] == "simulated"
    auth = {"Authorization": "Bearer " + r.json()["token"]}
    body = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert body["verification"] == "simulated"
    assert body["analysis"]["verification"] == "simulated"
    assert client.get("/api/config").json()["verification"] == "simulated"


def test_email_otp_verification_when_smtp_configured(client, rec, monkeypatch):
    monkeypatch.setattr(server, "DEV", False)
    r = client.post("/api/start", json={"email": "me@gmail.com"})
    assert r.json()["verification"] == "email_otp"
    r = client.post("/api/verify", json={"email": "me@gmail.com", "code": rec.codes["me@gmail.com"]})
    assert r.json()["verification"] == "email_otp"
    auth = {"Authorization": "Bearer " + r.json()["token"]}
    body = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert body["analysis"]["verification"] == "email_otp"


def test_simulated_mode_refused_for_non_local_client(client, rec):
    remote = TestClient(server.app, client=("203.0.113.9", 50000))
    r = remote.post("/api/start", json={"email": "me@gmail.com"})
    assert r.status_code == 403
    assert "me@gmail.com" not in rec.codes


def test_non_local_client_allowed_when_smtp_configured(client, rec, monkeypatch):
    monkeypatch.setattr(server, "DEV", False)
    remote = TestClient(server.app, client=("203.0.113.9", 50000))
    assert remote.post("/api/start", json={"email": "me@gmail.com"}).status_code == 200
