"""backend/analysis_store.py: in-memory, owner-bound, expiring storage of sanitised evidence."""
import pytest
from conftest import server, verify

from backend.analysis_store import AnalysisStore, owner_for_secret, owner_for_session


class Clock:
    def __init__(self):
        self.t = 1000.0

    def __call__(self):
        return self.t


def make(store, owner="o1", kind="import", **kw):
    args = dict(owner=owner, kind=kind, synthetic=kind == "demo", verification="none", identifier_type="email",
                provider="gmail", scenario="graduation", deadline=None, breach_check="not_checked")
    args.update(kw)
    return store.create(**args)


def test_create_and_get():
    st = AnalysisStore()
    a = make(st, email_evidence=[{"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}])
    assert st.get(a.id, "o1") is a
    assert len(a.id) >= 16


def test_wrong_owner_unknown_and_expired_return_none():
    clock = Clock()
    st = AnalysisStore(ttl=60, clock=clock)
    a = make(st)
    assert st.get(a.id, "someone-else") is None
    assert st.get("no-such-id", "o1") is None
    clock.t += 61
    assert st.get(a.id, "o1") is None


def test_sliding_expiry():
    clock = Clock()
    st = AnalysisStore(ttl=60, clock=clock)
    a = make(st)
    for _ in range(5):
        clock.t += 50
        assert st.get(a.id, "o1") is a  # each successful get extends the lifetime
    clock.t += 61
    assert st.get(a.id, "o1") is None


def test_per_owner_limit_replaces_oldest():
    clock = Clock()
    st = AnalysisStore(per_owner=3, clock=clock)
    ids = []
    for _ in range(4):
        clock.t += 1
        ids.append(make(st).id)
    assert st.get(ids[0], "o1") is None
    assert all(st.get(i, "o1") for i in ids[1:])


def test_global_limit_evicts_oldest():
    clock = Clock()
    st = AnalysisStore(total=5, clock=clock)
    ids = []
    for i in range(6):
        clock.t += 1
        ids.append(make(st, owner=f"o{i}").id)
    assert len(st) == 5
    assert st.get(ids[0], "o0") is None


def test_kind_and_synthetic_are_immutable():
    st = AnalysisStore()
    a = make(st, kind="demo")
    with pytest.raises(AttributeError):
        a.kind = "live"
    with pytest.raises(AttributeError):
        a.synthetic = False
    with pytest.raises(ValueError):
        make(st, kind="import", synthetic=True)  # synthetic data is demo-only
    with pytest.raises(ValueError):
        make(st, kind="demo", synthetic=False)


def test_live_analysis_ends_with_session(client, rec):
    auth = verify(client, rec)
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    aid = r.json()["analysis_id"]
    token = auth["Authorization"].split()[1]
    assert server.STORE.get(aid, owner_for_session(token)) is not None
    server.sessions[token]["exp"] = 0
    server.sweep()
    assert server.STORE.get(aid, owner_for_session(token)) is None


def test_new_scan_replaces_email_evidence_but_keeps_user_states(client, rec):
    auth = verify(client, rec)
    aid = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis_id"]
    client.put(f"/api/analysis/{aid}/states", json={"user_states": {"spotify": {"status": "migrated"}}},
               headers=auth)
    rec.headers = [{"from": "PayPal <service@paypal.com>", "subject": "Receipt", "date": None}]
    server.buckets.clear()  # IMAP rate limit is not under test here
    r = client.post("/api/inbox", json={"app_password": "x"}, headers=auth)
    assert r.json()["analysis_id"] == aid
    token = auth["Authorization"].split()[1]
    a = server.STORE.get(aid, owner_for_session(token))
    assert [e["sender"] for e in a.email_evidence] == ["PayPal <paypal.com>"]
    assert a.user_states["spotify"]["status"] == "migrated"


def test_owner_secret_is_stored_only_as_hash(client):
    r = client.post("/api/analyze", json={"identifier_type": "phone", "synthetic": False, "evidence": [
        {"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}]})
    secret, aid = r.json()["owner_secret"], r.json()["analysis_id"]
    a = server.STORE.get(aid, owner_for_secret(secret))
    assert a is not None and secret not in a.owner
