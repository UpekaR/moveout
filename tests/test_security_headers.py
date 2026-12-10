"""Security headers on every response, no-store on the API, no external origins, safe service links,
startup warnings and non-echoing validation errors (Phase 3 security table rows 2, 7, 8, 12, 14)."""
import re

import pytest
from conftest import ROOT

from backend import server, settings


def headers_ok(r):
    csp = r.headers["content-security-policy"]
    assert "default-src 'self'" in csp and "script-src 'self'" in csp and "frame-ancestors 'none'" in csp
    assert "unsafe-eval" not in csp and "unsafe-inline" not in csp  # Phase 4: styles tightened too
    assert "style-src 'self';" in csp
    assert r.headers["x-content-type-options"] == "nosniff"
    assert r.headers["referrer-policy"] == "no-referrer"
    assert r.headers["x-frame-options"] == "DENY"


@pytest.mark.parametrize("path", ["/", "/static/app.js", "/static/app.css"])
def test_page_and_static_headers(client, path):
    r = client.get(path)
    assert r.status_code == 200
    headers_ok(r)
    assert "no-store" not in r.headers.get("cache-control", "")


def test_api_headers_and_no_store(client):
    for r in (client.get("/api/config"), client.post("/api/plan", json={"identifier_type": "email"}),
              client.post("/api/start", json={"email": "not-an-address"})):
        headers_ok(r)
        assert r.headers["cache-control"] == "no-store"


def test_no_external_origins_in_page():
    """Offline rendering: no Google Fonts, no CDN, nothing loaded from another origin."""
    for name in ("index.html", "app.css", "app.js"):
        text = (ROOT / "static" / name).read_text(encoding="utf-8")
        assert "fonts.googleapis" not in text and "fonts.gstatic" not in text
        assert not re.search(r"http://(?!localhost[:/])", text)
        assert "cdn" not in text.lower()
    html = (ROOT / "static" / "index.html").read_text(encoding="utf-8")
    assert 'src="/static/app.js"' in html and 'href="/static/app.css"' in html


@pytest.mark.parametrize("url,ok", [
    ("https://account.example.com/security", True),
    ("http://example.com", False),
    ("javascript:alert(1)", False),
    ("data:text/html,x", False),
    ("https://user:pw@example.com/", False),
    ("https:///nohost", False),
    ('https://example.com/"onmouseover=x', False),
    ("https://example.com/<script>", False),
    ("https://exa mple.com", False),
    ("https://example.com\\@evil.example", False),
    ("", False), (None, False),
])
def test_safe_url(url, ok):
    assert server.safe_url(url) == (url if ok else "")


def test_every_catalog_url_survives_safe_url(client):
    import json
    cat = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
    for svc in cat["services"]:
        if svc.get("url"):
            assert server.safe_url(svc["url"]) == svc["url"], svc["id"]


def test_startup_warnings(monkeypatch):
    monkeypatch.setattr(settings, "SECRET_FROM_ENV", False)
    monkeypatch.setattr(server, "DEV", True)
    w = server.startup_warnings(["uvicorn", "backend.server:app", "--host", "0.0.0.0"])
    assert any(x.startswith("MOVEOUT_SECRET not set: anonymous sender keys reset on restart") for x in w)
    assert any("non-loopback" in x for x in w)
    monkeypatch.setattr(settings, "SECRET_FROM_ENV", True)
    assert server.startup_warnings(["uvicorn", "--host", "127.0.0.1"]) == []
    monkeypatch.setattr(server, "DEV", False)
    assert server.startup_warnings(["uvicorn", "--host", "0.0.0.0"]) == []


def test_validation_errors_do_not_echo_input(client):
    secret = "my-secret-app-password-XYZ"
    r = client.post("/api/plan", json={"identifier_type": "email", "deadline": secret})
    assert r.status_code == 422 and secret not in r.text
    r = client.post("/api/analyze", json={"identifier_type": "email", "identifier": "victim@gmail.com",
                                          "synthetic": False, "evidence": [], "extra": secret})
    assert r.status_code == 422 and secret not in r.text and "victim" not in r.text
    r = client.post("/api/analyze", json={"identifier_type": secret, "synthetic": False, "evidence": []})
    assert r.status_code == 422 and secret not in r.text


def test_start_and_verify_bodies_forbid_extra_fields(client):
    r = client.post("/api/start", json={"email": "me@gmail.com", "imap_host": "evil.example"})
    assert r.status_code == 422 and "evil" not in r.text
    r = client.post("/api/verify", json={"email": "me@gmail.com", "code": "123456", "token": "x"})
    assert r.status_code == 422


def test_secret_warning_appears_once_through_logging_only(monkeypatch, caplog, capsys):
    import asyncio
    monkeypatch.setattr(settings, "SECRET_FROM_ENV", False)
    monkeypatch.setattr(server, "DEV", False)

    async def run_lifespan():
        async with server.lifespan(server.app):
            pass

    with caplog.at_level("WARNING", logger="moveout.server"):
        asyncio.run(run_lifespan())
    hits = [r for r in caplog.records if "MOVEOUT_SECRET not set" in r.getMessage()]
    assert len(hits) == 1
    assert "MOVEOUT_SECRET" not in capsys.readouterr().out  # no extra print
