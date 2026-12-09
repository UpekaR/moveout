"""Shared test fixtures.

External services are replaced with fakes so tests never send email, touch a real mailbox
or call Have I Been Pwned. Each test gets clean in-memory state.
"""
import sys
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from backend import server  # noqa: E402

FAKE_BREACHES = [
    {"name": "Canva", "title": "Canva", "domain": "canva.com", "date": "2019-05-24",
     "classes": ["Email addresses", "Passwords"]},
    {"name": "LinkedIn", "title": "LinkedIn", "domain": "linkedin.com", "date": "2012-05-05",
     "classes": ["Email addresses", "Passwords"]},
]

FAKE_HEADERS = [
    {"from": "Revolut <no-reply@revolut.com>", "subject": "Your verification code", "date": "2026-11-02T10:00:00+00:00"},
    {"from": "Spotify <no-reply@spotify.com>", "subject": "Welcome to Spotify", "date": None},
]


class Recorder:
    """Captures what the fakes were asked to do."""

    def __init__(self):
        self.codes = {}
        self.imap = {}


@pytest.fixture
def rec():
    return Recorder()


@pytest.fixture
def client(monkeypatch, rec):
    server.codes.clear()
    server.sessions.clear()
    server.buckets.clear()
    monkeypatch.setattr(server, "send_code", lambda to, code: rec.codes.__setitem__(to, code))
    monkeypatch.setattr(server, "HIBP_KEY", "test-key")
    monkeypatch.setattr(server, "hibp_lookup", lambda addr: FAKE_BREACHES)

    def fake_fetch(host, user, password, limit):
        rec.imap.update(host=host, user=user, password=password, limit=limit)
        return FAKE_HEADERS

    monkeypatch.setattr(server, "fetch_headers", fake_fetch)
    return TestClient(server.app)


def verify(client, rec, address="me@gmail.com"):
    """Run the OTP flow and return auth headers for the verified address."""
    r = client.post("/api/start", json={"email": address})
    assert r.status_code == 200, r.text
    code = rec.codes[address.lower()]
    r = client.post("/api/verify", json={"email": address, "code": code})
    assert r.status_code == 200, r.text
    return {"Authorization": "Bearer " + r.json()["token"]}
