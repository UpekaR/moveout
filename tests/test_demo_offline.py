"""The whole demo flow works with outbound network blocked (only loopback connections allowed)."""
import ipaddress
import socket

import pytest


@pytest.fixture
def no_network(monkeypatch):
    real_connect = socket.socket.connect
    attempts = []

    def guarded(self, address):
        host = address[0] if isinstance(address, tuple) else address
        try:
            loopback = ipaddress.ip_address(host).is_loopback
        except ValueError:
            loopback = host == "localhost"
        if not loopback:
            attempts.append(host)
            raise OSError("network blocked by test")
        return real_connect(self, address)

    monkeypatch.setattr(socket.socket, "connect", guarded)
    monkeypatch.setattr(socket, "create_connection",
                        lambda *a, **k: (_ for _ in ()).throw(OSError("network blocked by test")))
    return attempts


def test_demo_flow_offline(client, no_network):
    sec = None
    page = client.get("/")
    assert page.status_code == 200
    for asset in ("/static/app.js", "/static/app.css"):
        assert client.get(asset).status_code == 200
    d = client.post("/api/demo/start", json={"dataset": "email"}).json()
    sec = {"X-Analysis-Secret": d["owner_secret"]}
    aid = d["analysis_id"]
    assert client.post(f"/api/demo/{aid}/breaches", headers=sec).status_code == 200
    first = d["analysis"]["accounts"][0]["id"]
    assert client.put(f"/api/analysis/{aid}/states", headers=sec,
                      json={"user_states": {first: {"status": "in_progress"}}}).status_code == 200
    assert client.put(f"/api/analysis/{aid}/settings", headers=sec,
                      json={"scenario": "moving_country", "deadline": "2027-02-01"}).status_code == 200
    for fmt in ("markdown", "html"):
        r = client.get(f"/api/analysis/{aid}/report", params={"format": fmt}, headers=sec)
        assert r.status_code == 200 and "SYNTHETIC" in r.text
    p = client.post("/api/demo/start", json={"dataset": "phone"})
    assert p.status_code == 200
    assert client.post("/api/plan", json={"identifier_type": "email"}).status_code == 200
    assert no_network == []  # nothing even tried to leave the machine


def test_guard_really_blocks(no_network):
    with pytest.raises(OSError):
        socket.create_connection(("example.com", 443), timeout=1)
    s = socket.socket()
    try:
        with pytest.raises(OSError):
            s.connect(("93.184.215.14", 443))
    finally:
        s.close()
    assert no_network == ["93.184.215.14"]
