"""Full flow with caplog and capsys: nothing personal in any captured output (CLAUDE.md section 11)."""
import logging

from conftest import REAL_SEND_CODE, server

ADDRESS = "kim.student@icloud.com"
APP_PASSWORD = "abcd efgh ijkl mnop"
SUBJECT = "Your Revolut verification code"


def test_full_flow_logs_nothing_personal(client, rec, monkeypatch, caplog, capsys):
    caplog.set_level(logging.DEBUG)
    printed_codes = {}

    def send_and_record(to, code):
        printed_codes[to] = code
        REAL_SEND_CODE(to, code)  # prints the labelled simulated line (DEV is on in the fixture)
    monkeypatch.setattr(server, "send_code", send_and_record)
    rec.headers = [{"from": "Revolut <no-reply@revolut.com>", "subject": SUBJECT, "date": None},
                   {"from": "Anna <anna@gmail.com>", "subject": "Private dinner plans", "date": None}]

    client.post("/api/start", json={"email": ADDRESS})
    otp = printed_codes[ADDRESS]
    token = client.post("/api/verify", json={"email": ADDRESS, "code": otp}).json()["token"]
    auth = {"Authorization": "Bearer " + token}
    r = client.post("/api/inbox", json={"app_password": APP_PASSWORD}, headers=auth)
    aid = r.json()["analysis_id"]
    client.get("/api/breaches", headers=auth)
    client.put(f"/api/analysis/{aid}/states", json={"user_states": {"revolut": {"status": "migrated"}}}, headers=auth)
    client.post("/api/analyze", json={"identifier_type": "email", "identifier": ADDRESS, "synthetic": False,
                                      "evidence": [{"source": "email", "sender": "Bank <a@bank.example>",
                                                    "text": "Private subject line", "date": None,
                                                    "has_code": False}]})

    out = capsys.readouterr()
    logs = "\n".join(rec_.getMessage() for rec_ in caplog.records)
    everything = "\n".join([out.out, out.err, logs])
    assert any("engine exit=0" in m.getMessage() for m in caplog.records)  # the bridge did log its call line
    assert ADDRESS not in everything
    assert APP_PASSWORD not in everything and APP_PASSWORD.replace(" ", "") not in everything
    assert token not in everything
    assert SUBJECT not in everything and "Private dinner plans" not in everything
    assert "Private subject line" not in everything
    assert "revolut.com" not in everything and '"evidence"' not in everything  # no engine stdin/stdout
    # The OTP appears only in the one labelled simulated line, next to the masked address.
    lines_with_otp = [ln for ln in everything.splitlines() if otp in ln]
    assert lines_with_otp == [f"  [SIMULATED VERIFICATION - NOT AN OWNERSHIP CHECK] code for k***@icloud.com: {otp}"]


def test_mail_error_logs_type_name_only(client, monkeypatch, capsys):
    monkeypatch.setattr(server, "DEV", False)

    def failing(to, code):
        raise RuntimeError(f"recipient {to} refused")
    monkeypatch.setattr(server, "send_code", failing)
    r = client.post("/api/start", json={"email": ADDRESS})
    assert r.status_code == 502
    out = capsys.readouterr().out
    assert "RuntimeError" in out and ADDRESS not in out
