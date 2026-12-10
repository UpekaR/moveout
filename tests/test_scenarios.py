"""Scenario wording per identifier type; "university" only for graduation; invalid combinations rejected."""
import json

import pytest

WORDING = [("email", "graduation", "your university address"), ("email", "leaving_job", "your work address"),
           ("email", "closing_email", "this email address"), ("email", "moving_country", "this address"),
           ("phone", "moving_country", "this number"), ("phone", "phone_change", "your old number")]


def evidence(ident):
    if ident == "email":
        return [{"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "Your code", "date": None,
                 "has_code": True}]
    return [{"source": "sms", "sender": "Revolut", "text": "code ••••", "date": None, "has_code": True}]


@pytest.mark.parametrize("ident,scenario,phrase", WORDING)
def test_wording_per_scenario(client, ident, scenario, phrase):
    r = client.post("/api/analyze", json={"identifier_type": ident, "scenario": scenario, "synthetic": False,
                                          "evidence": evidence(ident)})
    assert r.status_code == 200, r.text
    a = r.json()["analysis"]
    assert phrase in a["next_action"]
    text = json.dumps(a, ensure_ascii=False).lower()
    if scenario != "graduation":
        assert "university" not in text
    plan = client.post("/api/plan", json={"identifier_type": ident, "scenario": scenario}).json()
    assert phrase in plan["next_action"]


@pytest.mark.parametrize("ident,scenario", [("email", "phone_change"), ("phone", "graduation"),
                                            ("phone", "leaving_job"), ("phone", "closing_email")])
def test_invalid_combinations_rejected(client, ident, scenario):
    r = client.post("/api/analyze", json={"identifier_type": ident, "scenario": scenario, "synthetic": False,
                                          "evidence": evidence(ident)})
    assert r.status_code == 400
    assert "does not apply" in r.json()["detail"]


def test_defaults_never_mention_university(client):
    r = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": evidence("email")})
    a = r.json()["analysis"]
    assert a["scenario"] == "closing_email"
    assert "university" not in json.dumps(a).lower()


def test_engine_rejects_combination_with_exit_2(client):
    """The engine enforces the rule itself, not only the API (defence in depth)."""
    from backend import sanitize
    from backend.engine_client import EngineClient, EngineInputError
    req = sanitize.build_engine_request(today="2026-12-10", identifier_type="phone", provider="none",
                                        scenario="graduation", deadline=None, breach_check="not_checked",
                                        verification="none", synthetic=False, evidence=[])
    with pytest.raises(EngineInputError):
        EngineClient().analyse(req)
