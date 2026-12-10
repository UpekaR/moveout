"""Security tests carried over from v0.1. They must keep passing in every phase."""
from conftest import FAKE_HEADERS, server, verify


def wrong_code(code: str) -> str:
    return "000000" if code != "000000" else "111111"


def test_scan_without_verification_is_refused(client):
    assert client.get("/api/breaches").status_code == 401
    assert client.post("/api/inbox", json={"app_password": "x"}).status_code == 401


def test_invalid_email_rejected(client):
    assert client.post("/api/start", json={"email": "not-an-email"}).status_code == 400


def test_code_sent_to_normalised_address(client, rec):
    assert client.post("/api/start", json={"email": "  Me@Gmail.com "}).status_code == 200
    assert "me@gmail.com" in rec.codes


def test_resend_within_30_seconds_blocked(client):
    client.post("/api/start", json={"email": "me@gmail.com"})
    assert client.post("/api/start", json={"email": "me@gmail.com"}).status_code == 429


def test_wrong_code_counts_attempts(client, rec):
    client.post("/api/start", json={"email": "me@gmail.com"})
    r = client.post("/api/verify", json={"email": "me@gmail.com", "code": wrong_code(rec.codes["me@gmail.com"])})
    assert r.status_code == 400
    assert "4 attempts left" in r.json()["detail"]


def test_code_does_not_work_for_another_address(client, rec):
    client.post("/api/start", json={"email": "me@gmail.com"})
    r = client.post("/api/verify", json={"email": "other@gmail.com", "code": rec.codes["me@gmail.com"]})
    assert r.status_code == 400


def test_code_is_single_use(client, rec):
    client.post("/api/start", json={"email": "me@gmail.com"})
    code = rec.codes["me@gmail.com"]
    assert client.post("/api/verify", json={"email": "me@gmail.com", "code": code}).status_code == 200
    assert client.post("/api/verify", json={"email": "me@gmail.com", "code": code}).status_code == 400


def test_code_burned_after_five_wrong_tries(client, rec):
    client.post("/api/start", json={"email": "b@example.com"})
    code = rec.codes["b@example.com"]
    for _ in range(5):
        client.post("/api/verify", json={"email": "b@example.com", "code": wrong_code(code)})
    assert client.post("/api/verify", json={"email": "b@example.com", "code": code}).status_code == 400


def test_expired_code_refused(client, rec):
    client.post("/api/start", json={"email": "e@example.com"})
    server.codes["e@example.com"]["exp"] = 0
    r = client.post("/api/verify", json={"email": "e@example.com", "code": rec.codes["e@example.com"]})
    assert r.status_code == 400


def test_forged_token_refused(client):
    assert client.get("/api/breaches", headers={"Authorization": "Bearer forged"}).status_code == 401


def test_expired_session_refused(client, rec):
    auth = verify(client, rec)
    for s in server.sessions.values():
        s["exp"] = 0
    assert client.get("/api/breaches", headers=auth).status_code == 401


def test_breaches_only_for_verified_address(client, rec):
    auth = verify(client, rec)
    r = client.get("/api/breaches", headers=auth)
    assert r.status_code == 200
    assert r.json()["email"] == "me@gmail.com"
    assert len(r.json()["breaches"]) == 2


def test_inbox_scan_logs_in_as_verified_address(client, rec):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json={"app_password": "abcd efgh ijkl mnop"}, headers=auth)
    assert r.status_code == 200
    assert r.json()["scanned"] == len(FAKE_HEADERS)  # v0.1 "count"; raw headers are no longer returned
    assert "messages" not in r.json()
    assert rec.imap["user"] == "me@gmail.com"
    assert rec.imap["host"] == "imap.gmail.com"
    assert rec.imap["password"] == "abcdefghijklmnop"


def test_icloud_maps_to_apple_imap(client, rec):
    auth = verify(client, rec, "student@icloud.com")
    assert client.post("/api/inbox", json={"app_password": "x"}, headers=auth).status_code == 200
    assert rec.imap["host"] == "imap.mail.me.com"


def test_page_served(client):
    r = client.get("/")
    assert r.status_code == 200
    assert "Send code" in r.text


def test_unsupported_imap_domain_refused(client, rec):
    auth = verify(client, rec, "student@university.example")
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    assert r.status_code == 400
    assert r.json()["detail"] == "This email provider is not supported yet."
    assert rec.imap == {}  # no IMAP connection was attempted


def test_custom_imap_host_field_rejected(client, rec):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json={"app_password": "x", "imap_host": "evil.example"}, headers=auth)
    assert r.status_code == 422
    assert rec.imap == {}


def test_dev_mode_log_line_masks_address(monkeypatch, capsys):
    monkeypatch.setattr(server, "DEV", True)
    server.send_code("student@icloud.com", "123456")
    out = capsys.readouterr().out
    assert "[SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for s***@icloud.com: 123456" in out
    assert "student@icloud.com" not in out
