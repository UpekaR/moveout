"""Shared test fixtures.

External services are replaced with fakes so tests never send email, touch a real mailbox
or call Have I Been Pwned. Each test gets clean in-memory state. The C++ engine is the real binary:
if it is missing, engine tests fail (they never skip) with the build hint.
"""
import subprocess
import sys
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from backend import server, settings  # noqa: E402
from backend.engine_client import EngineClient  # noqa: E402

FAKE_ENGINE = ROOT / "tests" / "fake_engine.py"
REAL_SEND_CODE = server.send_code  # kept before the fixture replaces it
BUILD_FIRST = "Build the engine first: engine\\build.bat"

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
        self.fetch_calls = 0
        self.headers = list(FAKE_HEADERS)
        self.breaches = list(FAKE_BREACHES)


def require_engine_binary() -> None:
    if not settings.ENGINE_PATH.exists():
        pytest.fail(BUILD_FIRST, pytrace=False)


def fake_engine(mode: str, **kw) -> EngineClient:
    """An EngineClient that runs tests/fake_engine.py in the given failure mode."""
    return EngineClient(command=[sys.executable, str(FAKE_ENGINE), mode], **kw)


@pytest.fixture
def rec():
    return Recorder()


@pytest.fixture
def client(monkeypatch, rec):
    require_engine_binary()
    server.codes.clear()
    server.sessions.clear()
    server.buckets.clear()
    server.STORE.clear()
    monkeypatch.setattr(server, "DEV", True)
    monkeypatch.setattr(server, "ENGINE", EngineClient())
    monkeypatch.setattr(server, "send_code", lambda to, code: rec.codes.__setitem__(to, code))
    monkeypatch.setattr(server, "HIBP_KEY", "test-key")
    monkeypatch.setattr(server, "hibp_lookup", lambda addr: rec.breaches)

    def fake_fetch(host, user, password, limit):
        rec.fetch_calls += 1
        rec.imap.update(host=host, user=user, password=password, limit=limit)
        return rec.headers

    monkeypatch.setattr(server, "fetch_headers", fake_fetch)
    return TestClient(server.app, client=("127.0.0.1", 50000))


@pytest.fixture
def spy(monkeypatch):
    """Records every stdin payload sent to the engine subprocess (the real engine still runs)."""
    from backend import engine_client
    sent = []
    real_run = subprocess.run

    def spying_run(cmd, *args, **kwargs):
        if kwargs.get("input") is not None:
            sent.append(kwargs["input"])
        return real_run(cmd, *args, **kwargs)

    monkeypatch.setattr(engine_client.subprocess, "run", spying_run)
    return sent


def verify(client, rec, address="me@gmail.com"):
    """Run the OTP flow and return auth headers for the verified address."""
    r = client.post("/api/start", json={"email": address})
    assert r.status_code == 200, r.text
    code = rec.codes[address.lower()]
    r = client.post("/api/verify", json={"email": address, "code": code})
    assert r.status_code == 200, r.text
    return {"Authorization": "Bearer " + r.json()["token"]}
