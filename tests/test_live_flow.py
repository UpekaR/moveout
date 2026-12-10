"""Live flow with faked IMAP and HIBP and the real engine: verify -> scan -> breaches -> status updates."""
from conftest import server, verify


def factor(acc, name):
    return next(f for f in acc["factors"] if f["name"] == name)


def acc_by_id(analysis, account_id):
    return next(a for a in analysis["accounts"] if a["id"] == account_id)


def test_scan_returns_analysis_without_raw_headers(client, rec):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json={"app_password": "abcd efgh"}, headers=auth)
    assert r.status_code == 200, r.text
    body = r.json()
    assert set(body) == {"analysis_id", "scanned", "kept", "verification", "breach_check", "dropped_self_sent",
                         "analysis"}
    assert body["dropped_self_sent"] == 0
    assert body["scanned"] == 2 and body["kept"] == 2
    assert body["verification"] == "simulated" and body["breach_check"] == "not_checked"
    assert {a["id"] for a in body["analysis"]["accounts"]} == {"revolut", "spotify"}
    text = r.text
    assert "no-reply@revolut.com" not in text  # raw senders are not echoed back
    assert "Your verification code" not in text  # nor raw subject lines
    assert "messages" not in body


def test_breach_check_before_and_after_scan(client, rec):
    auth = verify(client, rec)
    r = client.get("/api/breaches", headers=auth)
    assert r.status_code == 200, r.text
    first = r.json()
    assert first["breach_check"] == "checked"
    assert {a["id"] for a in first["analysis"]["accounts"]} == {"canva", "linkedin"}  # Canva joined the catalog in Phase 5
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    second = r.json()
    assert second["analysis_id"] == first["analysis_id"]  # one live analysis per session
    assert second["breach_check"] == "checked"
    assert {a["id"] for a in second["analysis"]["accounts"]} == {"canva", "linkedin", "revolut", "spotify"}


def test_breach_states_reach_the_engine(client, rec, monkeypatch):
    auth = verify(client, rec)
    # not_checked: scan only -> 30, "Breach history unknown..."
    a = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis"]
    f = factor(acc_by_id(a, "revolut"), "breach_exposure")
    assert f["value_hundredths"] == 30 and "no breach check was run" in f["explanation"]
    # checked, none found -> 0
    rec.breaches = []
    a = client.get("/api/breaches", headers=auth).json()["analysis"]
    f = factor(acc_by_id(a, "revolut"), "breach_exposure")
    assert f["value_hundredths"] == 0 and f["explanation"].startswith("Checked")
    # checked, found with passwords -> 100
    rec.breaches = [{"name": "Revolut", "title": "Revolut", "domain": "revolut.com", "date": "2022-09-01",
                     "classes": ["Email addresses", "Passwords"]}]
    a = client.get("/api/breaches", headers=auth).json()["analysis"]
    assert factor(acc_by_id(a, "revolut"), "breach_exposure")["value_hundredths"] == 100
    # unavailable (HIBP error) -> 30 on the next engine run
    from fastapi import HTTPException

    def broken(addr):
        raise HTTPException(502, "Could not reach the breach service.")
    monkeypatch.setattr(server, "hibp_lookup", broken)
    r = client.get("/api/breaches", headers=auth)
    assert r.status_code == 502
    aid = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert aid["breach_check"] == "unavailable"
    assert factor(acc_by_id(aid["analysis"], "revolut"), "breach_exposure")["value_hundredths"] == 30


def test_breach_key_missing_is_unavailable_503(client, rec, monkeypatch):
    auth = verify(client, rec)
    client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    monkeypatch.setattr(server, "HIBP_KEY", "")
    r = client.get("/api/breaches", headers=auth)
    assert r.status_code == 503
    assert r.json()["breach_check"] == "unavailable" and r.json()["analysis"] is None
    assert r.json()["detail"] == "Breach check is off: add HIBP_API_KEY to the .env file."


def test_status_updates_reuse_stored_evidence_and_never_change_score(client, rec):
    auth = verify(client, rec)
    first = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    aid = first["analysis_id"]
    before = acc_by_id(first["analysis"], "revolut")
    summaries = [first["analysis"]["summary"]]
    for states in ({"revolut": {"status": "migrated"}},
                   {"revolut": {"status": "migrated"}, "spotify": {"status": "closed"}},
                   {"revolut": {"status": "pending"}}):
        r = client.put(f"/api/analysis/{aid}/states", json={"user_states": states}, headers=auth)
        assert r.status_code == 200, r.text
        after = acc_by_id(r.json()["analysis"], "revolut")
        assert after["score"] == before["score"] and after["factors"] == before["factors"]  # D1
        summaries.append(r.json()["analysis"]["summary"])
    assert rec.fetch_calls == 1  # one scan, three status updates, no rescan
    assert summaries[1]["resolved"] == 1 and summaries[0]["resolved"] == 0
    assert summaries[1]["progress_pct"] > summaries[0]["progress_pct"]
    # Each update replaces the whole user_states map: the last one leaves nothing resolved.
    assert summaries[2]["resolved"] == 2 and summaries[3]["resolved"] == 0


def test_wrong_token_or_secret_on_status_update_is_404(client, rec):
    auth = verify(client, rec)
    aid = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis_id"]
    body = {"user_states": {"revolut": {"status": "migrated"}}}
    assert client.put(f"/api/analysis/{aid}/states", json=body,
                      headers={"Authorization": "Bearer forged"}).status_code == 404
    assert client.put(f"/api/analysis/{aid}/states", json=body,
                      headers={"X-Analysis-Secret": "guess"}).status_code == 404
    assert client.put(f"/api/analysis/{aid}/states", json=body).status_code == 404
    imp = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}]}).json()
    # An import secret does not open a live analysis, and a session does not open an import.
    assert client.put(f"/api/analysis/{aid}/states", json=body,
                      headers={"X-Analysis-Secret": imp["owner_secret"]}).status_code == 404
    assert client.put(f"/api/analysis/{imp['analysis_id']}/states", json=body, headers=auth).status_code == 404
    assert client.put(f"/api/analysis/{imp['analysis_id']}/states", json=body,
                      headers={"X-Analysis-Secret": imp["owner_secret"]}).status_code == 200


def test_scan_with_scenario_and_deadline(client, rec):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json={"app_password": "x", "scenario": "leaving_job", "deadline": "2099-01-01"},
                    headers=auth)
    a = r.json()["analysis"]
    assert a["scenario"] == "leaving_job" and a["deadline"] == "2099-01-01"
    assert a["summary"]["days_remaining"] > 0
