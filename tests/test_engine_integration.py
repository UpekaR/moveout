"""Server <-> engine integration: real binary for the happy path, fake engines for failure modes."""
import re
import time
from datetime import date, timedelta

import pytest
from conftest import ROOT, fake_engine, server

from backend import settings
from backend.engine_client import REQUIRED_KEYS, EngineClient, EngineFailure

FACTORS = ["recovery_dependency", "sensitivity", "financial_impact", "breach_exposure", "recency", "uncertainty"]


def ago(days: int) -> str:
    return (date.today() - timedelta(days=days)).isoformat()


def analyze(client, evidence, identifier_type="email", **extra):
    body = {"identifier_type": identifier_type, "synthetic": False, "evidence": evidence, **extra}
    return client.post("/api/analyze", json=body)


def account(resp, account_id):
    return next(a for a in resp.json()["analysis"]["accounts"] if a["id"] == account_id)


def values(acc):
    by_name = {f["name"]: f["value_hundredths"] for f in acc["factors"]}
    return [by_name[n] for n in FACTORS]


def test_happy_path_returns_every_required_key(client):
    r = analyze(client, [{"source": "email", "sender": "Revolut <no-reply@revolut.com>",
                          "text": "Your verification code", "date": ago(7), "has_code": True}])
    assert r.status_code == 200, r.text
    body = r.json()
    assert set(body) == {"analysis_id", "owner_secret", "dropped_self_sent", "analysis"}
    assert body["dropped_self_sent"] is None  # counted for live scans only
    for key in REQUIRED_KEYS:
        assert key in body["analysis"]
    assert body["analysis"]["disclaimer"].startswith("Heuristic prototype. Discovery may be incomplete.")


def test_golden_revolut_85_critical(client):
    r = analyze(client, [{"source": "email", "sender": "Revolut <no-reply@revolut.com>",
                          "text": "Your verification code", "date": ago(7), "has_code": True}])
    acc = account(r, "revolut")  # still matches after sanitisation to "Revolut <revolut.com>"
    assert (acc["score"], acc["level"]) == (85, "critical")
    assert values(acc) == [90, 100, 100, 30, 100, 0]


def test_golden_novapay_68_high(client):
    r = analyze(client, [{"source": "sms", "sender": "NovaPay", "text": "Your NovaPay login code is ••••••",
                          "date": ago(3), "has_code": True}], identifier_type="phone")
    acc = account(r, "u:sms:novapay")
    assert (acc["score"], acc["level"]) == (68, "high")
    assert values(acc) == [90, 50, 50, 30, 100, 100]


def test_golden_spotify_35_medium(client):
    r = analyze(client, [{"source": "email", "sender": "Spotify <no-reply@spotify.com>",
                          "text": "Welcome to Spotify", "date": ago(730), "has_code": False}])
    acc = account(r, "spotify")
    assert (acc["score"], acc["level"]) == (35, "medium")
    assert values(acc) == [50, 40, 20, 30, 30, 0]


def test_points_sum_to_score(client):
    r = analyze(client, [{"source": "email", "sender": "PayPal <service@paypal.com>", "text": "Receipt",
                          "date": ago(40), "has_code": False}])
    for acc in r.json()["analysis"]["accounts"]:
        assert abs(sum(f["points"] for f in acc["factors"]) - acc["score"]) <= 1


ITEM = [{"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}]


@pytest.mark.parametrize("mode,status,message", [
    ("exit2", 400, "unknown value for scenario"),
    ("exit3", 500, "Engine configuration error — check config/."),
    ("exit1", 500, "Analysis failed."),
    ("badjson", 500, "Analysis failed."),
    ("big", 500, "Analysis failed."),
    ("missingkeys", 500, "Analysis failed."),
])
def test_engine_failure_modes_map_to_http(client, monkeypatch, mode, status, message):
    monkeypatch.setattr(server, "ENGINE", fake_engine(mode))
    r = analyze(client, ITEM)
    assert r.status_code == status
    assert r.json()["detail"] == message


def test_engine_timeout_returns_500_quickly(client, monkeypatch):
    monkeypatch.setattr(server, "ENGINE", fake_engine("sleep", timeout_s=1.0))
    t0 = time.monotonic()
    r = analyze(client, ITEM)
    assert r.status_code == 500
    assert r.json()["detail"] == "Analysis failed."
    assert time.monotonic() - t0 < 1.0 + 2.0


def test_missing_binary_returns_503_with_build_hint(client, monkeypatch, tmp_path):
    monkeypatch.setattr(server, "ENGINE", EngineClient(command=[str(tmp_path / "no_engine.exe")]))
    r = analyze(client, ITEM)
    assert r.status_code == 503
    assert "engine\\build.bat" in r.json()["detail"]
    cfg = client.get("/api/config").json()
    assert cfg["engine"] == {"available": False, "version": None}


def test_live_scan_engine_input_error_hides_engine_message(client, rec, monkeypatch):
    from conftest import verify
    auth = verify(client, rec)
    real = server.ENGINE
    monkeypatch.setattr(server, "ENGINE", fake_engine("exit2"))
    monkeypatch.setattr(server.ENGINE, "version", real.version)
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    assert r.status_code == 500
    assert r.json()["detail"] == "Analysis failed (input check)."


def test_oversized_request_refused_before_subprocess(monkeypatch):
    calls = []
    from backend import engine_client
    monkeypatch.setattr(engine_client.subprocess, "run", lambda *a, **k: calls.append(1))
    monkeypatch.setattr(settings, "MAX_REQUEST_BYTES", 1000)
    req = {"schema_version": 1, "today": "2026-12-10", "identifier": {"type": "email", "provider": "gmail"},
           "scenario": "graduation", "deadline": None, "breach_check": "not_checked", "verification": "none",
           "synthetic": False, "user_states": {},
           "evidence": [{"source": "sms", "sender": "SEB", "text": "x" * 290, "date": None, "has_code": False}] * 10}
    with pytest.raises(EngineFailure):
        EngineClient().analyse(req)
    assert calls == []


def test_config_reports_engine_version(client):
    cfg = client.get("/api/config").json()
    assert cfg["engine"] == {"available": True, "version": "0.2.0"}


def test_python_limits_match_engine_constants():
    hpp = (ROOT / "engine" / "include" / "moveout" / "request.hpp").read_text(encoding="utf-8")

    def const(name):
        m = re.search(name + r"\s*=\s*([^;]+);", hpp)
        assert m, name
        return eval(m.group(1).replace("u", ""), {})  # e.g. "5u * 1024u * 1024u"

    assert const("kMaxRequestBytes") == settings.MAX_REQUEST_BYTES
    assert const("kMaxEvidence") == settings.MAX_EVIDENCE_ITEMS
    assert const("kMaxString") == settings.MAX_TEXT
    assert const("kMaxClasses") == settings.MAX_CLASSES
    assert const("kMaxStateKey") == settings.MAX_STATE_KEY
    assert const("kMaxUserStates") == settings.MAX_USER_STATES
