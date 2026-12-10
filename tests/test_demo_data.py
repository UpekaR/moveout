"""Lint of the synthetic datasets in demo/: invented people only, no real-looking personal numbers."""
import json
import re
from email.utils import parseaddr

from conftest import ROOT

DEMO = ROOT / "demo"
INBOX = json.loads((DEMO / "demo_inbox.json").read_text(encoding="utf-8"))
SMS = json.loads((DEMO / "demo_sms.json").read_text(encoding="utf-8"))
BREACHES = json.loads((DEMO / "demo_breaches.json").read_text(encoding="utf-8"))
CATALOG = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
PERSONAL = set(CATALOG["personal_domains"])
CATALOG_DOMAINS = {d for s in CATALOG["services"] for d in s.get("domains", [])}


def is_catalog(domain):
    return any(domain == d or domain.endswith("." + d) for d in CATALOG_DOMAINS)


def test_sizes_and_days_ago():
    assert 100 <= len(INBOX["messages"]) <= 140
    assert 35 <= len(SMS["messages"]) <= 50
    assert 3 <= len(BREACHES) <= 4
    for m in INBOX["messages"]:
        assert set(m) == {"from", "subject", "days_ago"} and isinstance(m["days_ago"], int) and m["days_ago"] >= 0
    for m in SMS["messages"]:
        assert set(m) == {"sender", "body", "days_ago"} and isinstance(m["days_ago"], int) and m["days_ago"] >= 0


def test_every_sender_is_a_service_an_example_domain_or_an_invented_person():
    for m in INBOX["messages"]:
        addr = parseaddr(m["from"])[1].lower()
        local, _, domain = addr.rpartition("@")
        assert local and domain, m["from"]
        if is_catalog(domain) or domain == "canva.com":
            continue  # real company names appear only as message senders
        if domain in ("example.org", "example.com") or domain.endswith(".example"):
            continue
        assert domain in PERSONAL, m["from"]
        assert local.endswith(".demo"), m["from"]  # free-mail people carry an obviously invented name


def test_mix_required_by_the_prompt():
    froms = [m["from"].lower() for m in INBOX["messages"]]
    subjects = [m["subject"] for m in INBOX["messages"]]
    assert sum("alex.demo@example.org" in f for f in froms) >= 2                         # self-sent
    assert any("@gmail.com" in f for f in froms) and any("@icloud.com" in f for f in froms)  # people
    assert sum(bool(re.match(r"^(re|fwd?|fw)\s*:", s, re.I)) for s in subjects) >= 3      # threads
    assert sum(any(d in f for d in ("appleid.com", "email.apple.com", "id.apple.com")) for f in froms) >= 3
    assert sum(".example>" in f for f in froms) >= 10                                     # unknown services
    assert any(re.search(r"\b\d{6}\b", s) for s in subjects)                               # realistic codes


def test_breaches_are_hibp_shaped_with_passwords_and_match_inbox_services():
    froms = " ".join(m["from"].lower() for m in INBOX["messages"])
    for b in BREACHES:
        assert set(b) == {"Name", "Title", "Domain", "BreachDate", "DataClasses"}
        assert re.fullmatch(r"\d{4}-\d{2}-\d{2}", b["BreachDate"])
        stem = b["Domain"].split(".")[0]
        assert stem in froms or (stem == "twitter" and "@x.com" in froms), b["Domain"]
    assert any("Passwords" in b["DataClasses"] for b in BREACHES)


def test_no_real_looking_personal_phone_numbers():
    numeric = [m["sender"] for m in SMS["messages"] if re.fullmatch(r"\+?\d[\d ]*", m["sender"])]
    for n in numeric:
        digits = re.sub(r"\D", "", n)
        # invented Latvian pattern +371 2000 00xx, or a short service code (4 digits or fewer)
        assert re.fullmatch(r"3712000\d{4}", digits) or len(digits) <= 4, n
    for m in SMS["messages"] + INBOX["messages"]:
        text = m.get("body", "") + m.get("subject", "")
        assert not re.search(r"\+?\b(?!3712000)\d{3}[\s-]?\d{3}[\s-]?\d{4,}\b", text), text


def test_readme_present_and_sample_removed_from_page():
    readme = (DEMO / "README.md").read_text(encoding="utf-8")
    assert "All data in this folder is invented for demonstrations." in readme
    assert "Real company names appear only as message senders." in readme
    js = (ROOT / "static" / "app.js").read_text(encoding="utf-8")
    assert "SAMPLE" not in js and "loadSample" not in js


def test_former_page_sample_now_lives_in_demo_sms():
    bodies = {m["body"] for m in SMS["messages"]}
    assert "G-583021 is your Google verification code." in bodies
    assert "NovaPay: your one-time code is 771203" in bodies


def test_demo_request_is_valid_synthetic_and_sanitised():
    req = json.loads((DEMO / "demo_request.json").read_text(encoding="ascii"))
    assert req["synthetic"] is True and req["source"] == "demo" and req["today"] == "2026-12-10"
    for item in req["evidence"]:
        for field in ("sender", "text", "service_hint"):
            value = item.get(field) or ""
            assert "@" not in value and not re.search(r"\d{4,}", value)
