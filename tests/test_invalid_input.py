"""Bad input gives 4xx, never 500."""
import pytest
from conftest import verify

OK_ITEM = {"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}


def body(**over):
    b = {"identifier_type": "phone", "synthetic": False, "evidence": [OK_ITEM]}
    b.update(over)
    return b


@pytest.mark.parametrize("payload", [
    body(extra="x"),
    body(evidence=[{**OK_ITEM, "raw": "x"}]),
    body(identifier_type="fax"),
    body(scenario="holiday"),
    body(synthetic="yes-please"),
    body(evidence=[{**OK_ITEM, "source": "breach"}]),
    body(evidence=[{**OK_ITEM, "has_code": "maybe"}]),
    body(evidence=[{**OK_ITEM, "date": "10.12.2026"}]),
    body(evidence=[{**OK_ITEM, "date": "2026-02-30"}]),
    body(deadline="2027-13-01"),
    body(evidence=[{**OK_ITEM, "sender": "x" * 301}]),
    body(evidence=[{**OK_ITEM, "text": "x" * 301}]),
    body(identifier="x" * 300),
    body(evidence=[]),
    body(evidence="not a list"),
    body(evidence=[OK_ITEM] * 20001),
    {"synthetic": False, "evidence": [OK_ITEM]},
    [],
    "null",
])
def test_analyze_rejects_bad_input_with_4xx(client, payload):
    r = client.post("/api/analyze", json=payload)
    assert 400 <= r.status_code < 500, (r.status_code, r.text[:200])


def test_analyze_rejects_non_json(client):
    r = client.post("/api/analyze", content=b"{not json", headers={"Content-Type": "application/json"})
    assert 400 <= r.status_code < 500


@pytest.mark.parametrize("payload", [
    {}, {"app_password": ""}, {"app_password": "x", "imap_host": "imap.evil.example"},
    {"app_password": "x", "scenario": "holiday"}, {"app_password": "x", "deadline": "tomorrow"},
    {"app_password": 123}, {"app_password": "x" * 201},
])
def test_inbox_rejects_bad_input_with_4xx(client, rec, payload):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json=payload, headers=auth)
    assert 400 <= r.status_code < 500, (r.status_code, r.text[:200])
    assert rec.imap == {}


@pytest.mark.parametrize("states", [
    {"revolut": {"status": "gone"}}, {"revolut": {"status": "migrated", "note": "x"}}, {"": {"status": "pending"}},
    {"x" * 101: {"status": "pending"}}, {"revolut": "migrated"}, "migrated",
])
def test_states_reject_bad_input_with_4xx(client, states):
    imp = client.post("/api/analyze", json=body()).json()
    r = client.put(f"/api/analysis/{imp['analysis_id']}/states", json={"user_states": states},
                   headers={"X-Analysis-Secret": imp["owner_secret"]})
    assert 400 <= r.status_code < 500, (r.status_code, r.text[:200])


def test_import_text_with_digits_and_addresses_is_sanitised_not_rejected(client):
    r = client.post("/api/analyze", json=body(evidence=[
        {"source": "sms", "sender": "+37120000000", "text": "code 482913 for a@b.com", "date": None,
         "has_code": True}]))
    assert r.status_code == 200, r.text
