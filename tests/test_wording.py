"""Honest wording (Phase 3 section 6): evidence-based explanations, "confirmed" only for user confirmations,
"potential accounts", the privacy pill and the badges."""
import json
import re

from conftest import ROOT, verify

JS = (ROOT / "static" / "app.js").read_text(encoding="utf-8")
HTML = (ROOT / "static" / "index.html").read_text(encoding="utf-8")
CONFIRM = re.compile(r"\bconfirm(ed|s)\b", re.IGNORECASE)

EVIDENCE = [
    {"source": "email", "sender": "Revolut <no-reply@revolut.com>", "text": "Your code", "date": "2026-11-02",
     "has_code": True},
    {"source": "email", "sender": "Spotify <no-reply@spotify.com>", "text": "Weekly picks", "date": None,
     "has_code": False},
]


def analyse(client, states=None):
    r = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": EVIDENCE})
    imp = r.json()
    if states:
        r = client.put(f"/api/analysis/{imp['analysis_id']}/states", json={"user_states": states},
                       headers={"X-Analysis-Secret": imp["owner_secret"]})
        return r.json()["analysis"]
    return imp["analysis"]


def explanations(a):
    return {acc["id"]: [f["explanation"] for f in acc["factors"]] for acc in a["accounts"]}


def test_no_confirmed_wording_without_user_confirmation(client):
    a = analyse(client)
    for acc in a["accounts"]:
        assert acc["confidence"] == "potential"
        for f in acc["factors"]:
            assert not CONFIRM.search(f["explanation"]), f["explanation"]
        assert not CONFIRM.search(acc["recommendation"])
    assert not CONFIRM.search(a["next_action"])


def test_confirmed_wording_only_after_toggle(client):
    a = analyse(client, {"revolut": {"status": "pending", "confirmed_dependency": True}})
    ex = explanations(a)
    assert any("You confirmed this account uses this address" in e for e in ex["revolut"])
    assert not any(CONFIRM.search(e) for e in ex["spotify"])


def test_explanations_describe_evidence(client):
    ex = explanations(analyse(client))
    assert "Login or reset codes were sent to this address: 1 message, last on 2 Nov 2026." in ex["revolut"]
    assert any(e.startswith("No login or reset codes were seen") or e.startswith("Only newsletters")
               for e in ex["spotify"])


def test_report_markdown_uses_verified_not_confirmed(client, rec):
    auth = verify(client, rec)
    a = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()["analysis"]
    assert "ownership confirmed" not in a["report_markdown"].lower()


def test_page_wording():
    assert "Analysed on this computer · only your migration progress is saved, in this browser" in HTML
    assert "Heuristic prototype — not a validated risk model." in HTML
    assert "hashing is not encryption and does not guarantee anonymity" in HTML
    assert "' found — based on the messages scanned; some accounts may be missing.'" in JS
    for label in ("Possible account", "Seen in a data breach", "You confirmed you use it",
                  "You confirmed it relies on this address"):
        assert label in JS
    assert "Inbox access verified (email code)" in JS
    assert "Ownership verified" not in JS + HTML  # an emailed code shows inbox access, not legal ownership
    assert "Simulated verification — ownership not proven (development mode)" in JS
    assert "Mailbox access: used once for this scan, not stored" in HTML


def test_no_overclaiming_in_page():
    text = (HTML + JS).lower().replace("does not guarantee that the identifier is safe to abandon", "")
    for phrase in ("all accounts found", "safe to abandon", "guaranteed", "fully anonym", "completely anonym",
                   "anonymised", "anonymized", "45 days"):
        assert phrase not in text, phrase


def test_confirmed_appears_only_in_user_confirmed_contexts_in_js():
    for line in JS.splitlines():
        if CONFIRM.search(line):
            assert "You confirmed" in line or "confirmed_" in line or "You marked" in line, line


def test_university_only_in_graduation_engine_wording():
    src = (ROOT / "engine" / "src" / "recommendation_engine.cpp").read_text(encoding="utf-8")
    for line in src.splitlines():
        if "university" in line.lower():
            assert "graduation" in line, line
    for line in (HTML + JS).splitlines():  # the page names it only in the graduation option label
        if "university" in line.lower():
            assert "graduation" in line.lower(), line


OLD_HINT = "We email a 6-digit code. Only the owner of the address can see results."
SIMULATED_HINT = ("Development mode: no email is sent. The 6-digit code is printed in the server terminal on this "
                  "computer. This simulates verification and does not prove that you own the address.")
OTP_HINT = ("We email a 6-digit code to this address. Entering it shows that you can read its inbox. Results appear "
            "only in this browser session.")


def test_old_verification_sentence_gone_and_both_hints_present():
    for name in ("index.html", "app.js", "app.css"):
        assert "Only the owner of the address can see results" not in (ROOT / "static" / name).read_text(encoding="utf-8")
    assert OLD_HINT not in (ROOT / "README.md").read_text(encoding="utf-8")
    assert SIMULATED_HINT in JS and OTP_HINT in JS
    assert 'id="verHint"' in HTML
    assert "VER_HINT[serverVerification]" in JS  # chosen from /api/config -> verification


def test_server_reports_the_mode_the_hint_depends_on(client, monkeypatch):
    from backend import server
    assert client.get("/api/config").json()["verification"] == "simulated"
    monkeypatch.setattr(server, "DEV", False)
    assert client.get("/api/config").json()["verification"] == "email_otp"


def test_report_verification_wordings(client, rec, monkeypatch):
    from backend import server
    imp = client.post("/api/analyze", json={"identifier_type": "email", "synthetic": False, "evidence": EVIDENCE}).json()
    md = client.get(f"/api/analysis/{imp['analysis_id']}/report", headers={"X-Analysis-Secret": imp["owner_secret"]}).text
    assert "| Verification | Imported file — ownership not verified |" in md
    d = client.post("/api/demo/start", json={"dataset": "email"}).json()
    md = client.get(f"/api/analysis/{d['analysis_id']}/report", headers={"X-Analysis-Secret": d["owner_secret"]}).text
    assert "| Verification | Demo — no verification (synthetic data) |" in md
    auth = verify(client, rec)
    live = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    md = client.get(f"/api/analysis/{live['analysis_id']}/report", headers=auth).text
    assert "| Verification | Simulated verification — ownership not proven |" in md
    monkeypatch.setattr(server, "DEV", False)
    auth = verify(client, rec, "other.person@gmail.com")
    live = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    md = client.get(f"/api/analysis/{live['analysis_id']}/report", headers=auth).text
    assert "| Verification | Inbox access verified by email code |" in md


def test_demo_mode_wording_in_page():
    assert "DEMO MODE — synthetic data, not a real scan" in HTML
    assert "Try the demo (synthetic data)" in HTML and "Exit demo" in HTML
    assert "Check breaches (synthetic)" in HTML and "Demo — no verification" in HTML
    assert "HTML (print to PDF)" in HTML and "Open the HTML file in your browser and choose Print → Save as PDF." in HTML
