"""POST /api/plan (countdown before a scan) and PUT /api/analysis/{id}/settings (after a scan)."""
from datetime import date, timedelta

import pytest
from conftest import server, verify


def iso(days: int) -> str:
    return (date.today() + timedelta(days=days)).isoformat()


@pytest.mark.parametrize("days", [30, 0, -5])
def test_plan_future_today_and_past(client, days):
    r = client.post("/api/plan", json={"identifier_type": "email", "scenario": "closing_email", "deadline": iso(days)})
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["days_remaining"] == days
    assert set(body) == {"scenario", "deadline", "days_remaining", "identifier_note", "next_action"}
    assert "this email address" in body["next_action"]


def test_plan_without_deadline(client):
    r = client.post("/api/plan", json={"identifier_type": "phone", "scenario": "phone_change", "deadline": None})
    assert r.status_code == 200
    assert r.json()["days_remaining"] is None


def test_plan_defaults_scenario_per_type(client):
    assert client.post("/api/plan", json={"identifier_type": "email"}).json()["scenario"] == "closing_email"
    assert client.post("/api/plan", json={"identifier_type": "phone"}).json()["scenario"] == "phone_change"


@pytest.mark.parametrize("ident,scenario", [("email", "phone_change"), ("phone", "graduation"),
                                            ("phone", "leaving_job"), ("phone", "closing_email")])
def test_plan_invalid_combination_400(client, ident, scenario):
    r = client.post("/api/plan", json={"identifier_type": ident, "scenario": scenario})
    assert r.status_code == 400
    assert "does not apply" in r.json()["detail"]


def test_settings_reruns_on_stored_evidence_without_rescan(client, rec):
    auth = verify(client, rec)
    first = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    aid = first["analysis_id"]
    assert first["analysis"]["scenario"] == "closing_email" and first["analysis"]["deadline"] is None
    r = client.put(f"/api/analysis/{aid}/settings", json={"scenario": "leaving_job", "deadline": iso(14)}, headers=auth)
    assert r.status_code == 200, r.text
    a = r.json()["analysis"]
    assert a["scenario"] == "leaving_job" and a["summary"]["days_remaining"] == 14
    assert "your work address" in a["next_action"]
    assert [x["score"] for x in a["accounts"]] == [x["score"] for x in first["analysis"]["accounts"]]
    assert rec.fetch_calls == 1


def test_settings_on_import_uses_secret(client):
    imp = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": "NovaPay", "text": "code ••••", "date": None, "has_code": True}]}).json()
    r = client.put(f"/api/analysis/{imp['analysis_id']}/settings", json={"scenario": "moving_country", "deadline": iso(7)},
                   headers={"X-Analysis-Secret": imp["owner_secret"]})
    assert r.status_code == 200
    assert "this number" in r.json()["analysis"]["next_action"]


def test_settings_owner_rules_and_invalid_combo(client, rec):
    auth = verify(client, rec)
    aid = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis_id"]
    body = {"scenario": "closing_email", "deadline": None}
    assert client.put(f"/api/analysis/{aid}/settings", json=body, headers={"Authorization": "Bearer nope"}).status_code == 404
    assert client.put(f"/api/analysis/{aid}/settings", json=body, headers={"X-Analysis-Secret": "guess"}).status_code == 404
    r = client.put(f"/api/analysis/{aid}/settings", json={"scenario": "phone_change", "deadline": None}, headers=auth)
    assert r.status_code == 400


def test_new_server_defaults(client, rec):
    imp = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": [
        {"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "code", "date": None,
         "has_code": True}]}).json()
    assert imp["analysis"]["scenario"] == "closing_email"
    imp = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}]}).json()
    assert imp["analysis"]["scenario"] == "phone_change"


def test_analyze_invalid_combination_400(client):
    r = client.post("/api/analyze", json={"identifier_type": "phone", "scenario": "graduation", "synthetic": False,
                                          "evidence": [{"source": "sms", "sender": "SEB", "text": "", "date": None,
                                                        "has_code": False}]})
    assert r.status_code == 400


def test_plan_engine_missing_is_503(client, monkeypatch, tmp_path):
    from backend.engine_client import EngineClient
    monkeypatch.setattr(server, "ENGINE", EngineClient(command=[str(tmp_path / "none.exe")]))
    assert client.post("/api/plan", json={"identifier_type": "email"}).status_code == 503
