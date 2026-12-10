"""Accounts arrive in priority_rank order: unresolved first by score (critical before high), then resolved."""
from datetime import date, timedelta

from conftest import verify


def ago(days):
    return (date.today() - timedelta(days=days)).isoformat()


EVIDENCE = [
    {"source": "email", "sender": "Spotify <no-reply@spotify.com>", "text": "Welcome", "date": ago(730), "has_code": False},
    {"source": "email", "sender": "Nova <no-reply@novashop.example>", "text": "Welcome", "date": ago(5), "has_code": False},
    {"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "Your code", "date": ago(5), "has_code": True},
    {"source": "email", "sender": "PayPal <service@paypal.com>", "text": "Your code", "date": ago(9), "has_code": True},
]
RANK = {"critical": 0, "high": 1, "medium": 2, "low": 3}


def check_order(accounts):
    ranks = [a["priority_rank"] for a in accounts]
    assert ranks == list(range(1, len(accounts) + 1))
    resolved_seen = False
    last_score = 101
    for a in accounts:
        if a["resolved"]:
            resolved_seen = True
            continue
        assert not resolved_seen, "an unresolved account came after a resolved one"
        assert a["score"] <= last_score
        last_score = a["score"]


def test_api_returns_rank_order_critical_before_high(client):
    r = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": EVIDENCE})
    accounts = r.json()["analysis"]["accounts"]
    check_order(accounts)
    levels = [a["level"] for a in accounts]
    assert levels == sorted(levels, key=RANK.get)
    assert levels[0] == "critical"


def test_resolved_accounts_go_last(client):
    imp = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": EVIDENCE}).json()
    top = imp["analysis"]["accounts"][0]["id"]
    r = client.put(f"/api/analysis/{imp['analysis_id']}/states", json={"user_states": {top: {"status": "migrated"}}},
                   headers={"X-Analysis-Secret": imp["owner_secret"]})
    accounts = r.json()["analysis"]["accounts"]
    check_order(accounts)
    assert accounts[-1]["id"] == top and accounts[-1]["resolved"] is True


def test_live_scan_rank_order(client, rec):
    rec.headers = [{"from": e["sender"], "subject": e["text"], "date": e["date"]} for e in EVIDENCE]
    auth = verify(client, rec)
    check_order(client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis"]["accounts"])
