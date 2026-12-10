"""Per-IP rate limits (Phase 3 security table, row 1): inbox 10, breaches 20, plan 60, settings 60 per 10 minutes."""
from backend import settings
from conftest import verify

PLAN = {"identifier_type": "email", "scenario": "closing_email", "deadline": None}


def test_configured_limits():
    assert settings.RATE_LIMITS["inbox"] == (10, 600)
    assert settings.RATE_LIMITS["breaches"] == (20, 600)
    assert settings.RATE_LIMITS["plan"] == (60, 600)
    assert settings.RATE_LIMITS["settings"] == (60, 600)


def test_inbox_ip_limit(client, rec):
    # the per-address limit (3 / 5 min) stays in force, so spread the scans over four verified addresses
    codes = []
    for i in range(4):
        auth = verify(client, rec, f"user{chr(97 + i)}@gmail.com")
        for _ in range(3):
            codes.append(client.post("/api/inbox", json={"app_password": "x"}, headers=auth).status_code)
    assert codes[:10] == [200] * 10
    assert codes[10:] == [429, 429]
    assert rec.fetch_calls == 10  # the refused requests never touched the mailbox


def test_breaches_ip_limit(client, rec):
    # the per-address limit (5 / 5 min) stays in force, so spread the checks over five verified addresses
    codes = []
    for i in range(5):
        auth = verify(client, rec, f"user{chr(97 + i)}@gmail.com")
        codes += [client.get("/api/breaches", headers=auth).status_code for _ in range(5)]
    assert codes[:20] == [200] * 20 and codes[20:] == [429] * 5


def test_plan_ip_limit(client):
    codes = [client.post("/api/plan", json=PLAN).status_code for _ in range(61)]
    assert codes[:60] == [200] * 60 and codes[60] == 429


def test_settings_ip_limit(client):
    imp = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": [
        {"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "code", "date": None,
         "has_code": True}]}).json()
    hdr = {"X-Analysis-Secret": imp["owner_secret"]}
    url = f"/api/analysis/{imp['analysis_id']}/settings"
    codes = [client.put(url, json={"scenario": "closing_email", "deadline": None}, headers=hdr).status_code
             for _ in range(61)]
    assert codes[:60] == [200] * 60 and codes[60] == 429


def test_limits_are_per_ip(client):
    from fastapi.testclient import TestClient
    from backend import server
    for _ in range(60):
        client.post("/api/plan", json=PLAN)
    assert client.post("/api/plan", json=PLAN).status_code == 429
    other = TestClient(server.app, client=("127.0.0.2", 50001))
    assert other.post("/api/plan", json=PLAN).status_code == 200
