"""Unit tests for backend/sanitize.py: the privacy boundary in front of the engine."""
import json
import re

import pytest

from backend import sanitize as s

KEY = b"test-secret"
ME = "me.student@gmail.com"


# ---------- code detection ----------
@pytest.mark.parametrize("text", [
    "Swedbank: jusu apstiprinajuma kods ir 482913.",
    "Revolut: your verification code is 774-201.",
    "Use 559 102 to verify your Instagram account.",
    "G-583021 is your Google verification code.",
    "Your Wolt login code is 2211",
    "Your Spotify code is 2024",          # year-shaped, but next to an explicit code word
    "Ваш код: 5512",
])
def test_has_code_sms_positive(text):
    assert s.has_code_sms(text)


@pytest.mark.parametrize("text", [
    "Bolt: 20% off your next 3 rides this weekend!",
    "Revolut: card payment 12.40 EUR at RIMI approved.",
    "Sveiki! Vai rit tiekamies 18:00?",
    "Your code is ready",                 # keyword, no number
    "Spotify Wrapped 2026: log in to see it",  # a year alone is not a code
    "See you in 2026",
    "Shopping list 4521",                 # number, but no keyword ("pin" inside "shopping" does not count)
])
def test_has_code_sms_negative(text):
    assert not s.has_code_sms(text)


@pytest.mark.parametrize("subject", ["Your verification code", "Reset your password", "One-time passcode",
                                     "Your security code", "482913 is your sign-in code", "Order 5512873 shipped"])
def test_has_code_email_positive(subject):
    assert s.has_code_email(subject)


@pytest.mark.parametrize("subject", ["Your 2026 year in review", "Welcome to Spotify", "Happy new year 2027!",
                                     "Invoice for March", "Meeting at 10:30"])
def test_has_code_email_negative(subject):
    assert not s.has_code_email(subject)


# ---------- free text ----------
def test_scrub_text_removes_identifier_and_its_local_part():
    out = s.scrub_text("Hi me.student, ME.STUDENT@gmail.com was added", ME)
    assert "me.student" not in out.lower()
    assert out.count("[you]") == 2


def test_scrub_text_removes_other_addresses_numbers_and_at():
    out = s.scrub_text("Contact anna.b@example.org or +371 2000 0000, ping @bob, code 4821", ME)
    assert "[address]" in out and "[number]" in out
    assert "@" not in out
    assert not re.search(r"\d", out)
    assert "••••" in out


def test_scrub_text_phone_identifier_any_format():
    for text in ("call +37120001234 now", "call 2000 1234 now", "call 371-2000-1234 now"):
        out = s.scrub_text(text, "+371 2000 1234")
        assert "[you]" in out, text
        assert not re.search(r"\d", out)


def test_scrub_text_truncates_and_collapses():
    out = s.scrub_text("a  \n b" + "x" * 500)
    assert out.startswith("a b")
    assert len(out) == 300


# ---------- email senders ----------
def test_service_sender_keeps_name_and_domain_only():
    assert s.sanitize_email_sender("Revolut <no-reply@revolut.com>", ME, KEY) == "Revolut <revolut.com>"
    assert s.sanitize_email_sender('"PayPal" <service@intl.paypal.com>', ME, KEY) == "PayPal <intl.paypal.com>"
    assert s.sanitize_email_sender("no-reply@spotify.com", ME, KEY) == "<spotify.com>"


def test_service_sender_name_with_address_or_number_dropped():
    assert s.sanitize_email_sender('"anna@x.org" <bounce@shop.example>', ME, KEY) == "<shop.example>"
    assert s.sanitize_email_sender('"Order 12345678" <orders@shop.example>', ME, KEY) == "<shop.example>"
    assert s.sanitize_email_sender('"Shop 24" <orders@shop.example>', ME, KEY) == "Shop •• <shop.example>"
    assert s.sanitize_email_sender('"Me Student" <x@shop.example>', ME, KEY) == "Me Student <shop.example>"
    assert s.sanitize_email_sender('"me.student" <x@shop.example>', ME, KEY) == "<shop.example>"


def test_person_at_work_domain_loses_display_name():
    assert s.sanitize_email_sender("John Smith <john.smith@uni.example>", ME, KEY) == "<uni.example>"
    assert s.sanitize_email_sender("Spotify <spotify@news.spotify.com>", ME, KEY) == "Spotify <news.spotify.com>"


def test_free_mail_sender_becomes_opaque_key():
    out = s.sanitize_email_sender("Anna Berzina <anna.berzina@gmail.com>", ME, KEY)
    assert re.fullmatch(r"person-[a-z]{8} <gmail\.com>", out)
    assert "anna" not in out.lower()
    assert re.fullmatch(r"person-[a-z]{8} <gmx\.de>", s.sanitize_email_sender("M <m@gmx.de>", ME, KEY))


def test_two_free_mail_people_get_different_keys_and_one_person_the_same_key():
    a1 = s.sanitize_email_sender("Anna <anna@gmail.com>", ME, KEY)
    a2 = s.sanitize_email_sender("Anna B. <ANNA@gmail.com>", ME, KEY)
    b = s.sanitize_email_sender("Anna <anna2@gmail.com>", ME, KEY)
    assert a1 == a2
    assert a1 != b
    # A different server secret gives different keys: the key cannot be precomputed.
    assert s.sanitize_email_sender("Anna <anna@gmail.com>", ME, b"other") != a1


def test_self_sent_mail_dropped():
    assert s.sanitize_email_sender("Me <Me.Student@Gmail.com>", ME, KEY) is None
    assert s.sanitize_email_header({"from": ME, "subject": "notes", "date": None}, ME, KEY) is None


def test_free_mail_item_text_and_code_discarded():
    item = s.sanitize_email_header({"from": "Anna <anna@gmail.com>", "subject": "Dinner? code 1234",
                                    "date": "2026-11-02T10:00:00+00:00"}, ME, KEY)
    assert item["text"] == "" and item["has_code"] is False
    assert item["date"] == "2026-11-02"


def test_conversation_subject_discarded():
    item = s.sanitize_email_header({"from": "Shop <a@shop.example>", "subject": "Re: my order for Anna",
                                    "date": None}, ME, KEY)
    assert item["text"] == ""


def test_conversation_subject_carries_no_code_signal():
    """Phase 3 fix found by the 2d regression: a forward's subject is discarded and must not set has_code."""
    for subject in ("Fwd: Password for the site office", "Re: your verification code", "FW: reset link"):
        item = s.sanitize_email_header({"from": "Mark <mark@build.example>", "subject": subject, "date": None},
                                       ME, KEY)
        assert item["text"] == "" and item["has_code"] is False, subject
    item = s.sanitize_email_header({"from": "Shop <a@shop.example>", "subject": "Your password reset",
                                    "date": None}, ME, KEY)
    assert item["has_code"] is True
    # browser imports are re-checked the same way, even if the browser claims a code
    item = s.sanitize_import_item({"source": "email", "sender": "Mark <mark@build.example>",
                                   "text": "Fwd: Password for the site office", "date": None, "has_code": True}, ME, KEY)
    assert item["text"] == "" and item["has_code"] is False


# ---------- SMS senders ----------
def test_sms_alphanumeric_ids_kept():
    assert s.sanitize_sms_sender("  SEB ", None, KEY) == "SEB"
    assert s.sanitize_sms_sender("NovaPay", None, KEY) == "NovaPay"
    assert s.sanitize_sms_sender("Shop2024", None, KEY) == "Shop••••"


def test_sms_numeric_senders_become_number_keys():
    a = s.sanitize_sms_sender("+371 2000 0000", None, KEY)
    b = s.sanitize_sms_sender("+37120000001", None, KEY)
    assert re.fullmatch(r"number-[a-z]{8}", a)
    assert a == s.sanitize_sms_sender("+37120000000", None, KEY)
    assert a != b
    assert re.fullmatch(r"number-[a-z]{8}", s.sanitize_sms_sender("1830", None, KEY))


def test_sms_own_number_dropped_and_number_conversation_text_removed():
    assert s.sanitize_sms_sender("+371 2000 1234", "20001234", KEY) is None
    item = s.sanitize_import_item({"source": "sms", "sender": "+37120000000", "text": "See you at 6, Anna",
                                   "date": None, "has_code": False}, None, KEY)
    assert item["text"] == ""
    item = s.sanitize_import_item({"source": "sms", "sender": "+37120000000", "text": "Your code ••••",
                                   "date": None, "has_code": True}, None, KEY)
    assert item["text"] == "Your code ••••"


# ---------- breaches, dates, providers ----------
def test_breach_hint_from_domain_or_name():
    r = s.sanitize_breach({"Name": "Canva", "Domain": "canva.com", "BreachDate": "2019-05-24",
                           "DataClasses": ["Email addresses", "Passwords"]})
    assert r == {"source": "breach", "service_hint": "canva.com", "date": "2019-05-24",
                 "classes": ["Email addresses", "Passwords"]}
    r = s.sanitize_breach({"name": "Collection1234", "domain": "", "date": "2019-01-07", "classes": []})
    assert r["service_hint"] == "Collection••••"
    assert len(s.sanitize_breach({"Name": "X", "DataClasses": ["c"] * 500})["classes"]) == 100


@pytest.mark.parametrize("value,expected", [
    ("2026-11-02", "2026-11-02"), ("2026-11-02T10:00:00+00:00", "2026-11-02"), ("2026-11-02T10:00:00Z", "2026-11-02"),
    ("Mon, 02 Nov 2026 10:00:00 +0000", "2026-11-02"), ("2 Nov 2026 10:00:00 -0500", "2026-11-02"),
    ("", None), (None, None), ("not a date", None), ("1800-01-01", None),
])
def test_normalise_date(value, expected):
    assert s.normalise_date(value) == expected


@pytest.mark.parametrize("addr,expected", [
    ("a@gmail.com", "gmail"), ("a@googlemail.com", "gmail"), ("a@icloud.com", "icloud"), ("a@me.com", "icloud"),
    ("a@mac.com", "icloud"), ("a@outlook.com", "outlook"), ("a@hotmail.com", "outlook"), ("a@live.com", "outlook"),
    ("a@msn.com", "outlook"), ("a@yahoo.com", "yahoo"), ("a@inbox.lv", "inboxlv"), ("a@uni.example", "other"),
])
def test_provider_for(addr, expected):
    assert s.provider_for("email", addr) == expected
    assert s.provider_for("phone", addr) == "none"


# ---------- request builder and guard ----------
def _request(evidence, breach=None, breach_check="checked", states=None):
    return s.build_engine_request(today="2026-12-10", identifier_type="email", provider="gmail",
                                  scenario="graduation", deadline=None, breach_check=breach_check,
                                  verification="simulated", synthetic=False, evidence=evidence,
                                  breach_evidence=breach, user_states=states)


def test_build_engine_request_only_allowed_keys_and_no_identifier():
    headers = [{"from": "Revolut <no-reply@revolut.com>", "subject": f"Code for {ME}", "date": None},
               {"from": "Anna <anna@gmail.com>", "subject": "hi me.student", "date": None}]
    ev = [s.sanitize_email_header(h, ME, KEY) for h in headers]
    ev.append({**ev[0], "extra": "dropped"})
    req = _request(ev, [s.sanitize_breach(b) for b in [{"Domain": "canva.com", "DataClasses": []}]],
                   states={"revolut": {"status": "migrated", "note": "x"}, "bad": {"status": "nope"}})
    assert set(req) == s.ALLOWED_TOP - {"source", "reports"}  # Phase 4 keys appear only when asked for
    assert set(req["identifier"]) == {"type", "provider"}
    for item in req["evidence"]:
        assert set(item) in (s.ALLOWED_ITEM, s.ALLOWED_BREACH)
    assert req["user_states"] == {"revolut": {"status": "migrated", "confirmed_active": False,
                                              "confirmed_dependency": False}}
    blob = json.dumps(req)
    assert ME not in blob.lower() and "me.student" not in blob.lower()
    s.assert_engine_safe(req, ME)


def test_breach_items_only_when_checked():
    breach = [s.sanitize_breach({"Domain": "canva.com"})]
    for state in ("not_checked", "unavailable"):
        assert not [e for e in _request([], breach, state)["evidence"] if e["source"] == "breach"]
    assert len(_request([], breach, "checked")["evidence"]) == 1


def test_builder_does_not_resanitise_stored_items():
    stored = [s.sanitize_email_header({"from": "Anna <anna@gmail.com>", "subject": "x", "date": None}, ME, KEY)]
    first = _request(stored)["evidence"][0]["sender"]
    assert _request(stored)["evidence"][0]["sender"] == first  # stable stream key across status updates


def test_evidence_capped():
    item = {"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False}
    assert len(_request([item] * 20050)["evidence"]) == 20000


@pytest.mark.parametrize("mutate", [
    lambda r: r["evidence"].append({"source": "email", "sender": "a@b.com", "text": "", "date": None, "has_code": False}),
    lambda r: r["evidence"].append({"source": "sms", "sender": "SEB", "text": "code 4821", "date": None, "has_code": True}),
    lambda r: r["evidence"].append({"source": "breach", "service_hint": "x@y.com", "date": None, "classes": []}),
    lambda r: r["evidence"].append({"source": "sms", "sender": "SEB", "text": "hi me.student", "date": None,
                                    "has_code": False}),
    lambda r: r["evidence"].append({"source": "sms", "sender": "SEB", "text": "", "date": None, "has_code": False,
                                    "raw": "x"}),
    lambda r: r["identifier"].update(value=ME),
    lambda r: r.update(password="x"),
    lambda r: r.update(today="10.12.2026"),
    lambda r: r["evidence"].append({"source": "sms", "sender": "SEB", "text": "", "date": "2026-13-01",
                                    "has_code": False}),
])
def test_assert_engine_safe_raises(mutate):
    req = _request([])
    mutate(req)
    with pytest.raises(s.PrivacyViolation):
        s.assert_engine_safe(req, ME)


def test_assert_engine_safe_allows_iso_dates():
    req = _request([{"source": "sms", "sender": "SEB", "text": "", "date": "2026-12-01", "has_code": False}])
    req["deadline"] = "2027-01-31"
    s.assert_engine_safe(req, ME)


def test_browser_masked_senders_keep_domain_and_separate_people():
    # The browser masks digits and replaces the mailbox name with a salted letters-only token.
    assert s.sanitize_email_sender("Shop <hqwertyui@shop••••.example>", ME, KEY) == "Shop <shop••••.example>"
    a = s.sanitize_email_sender("Anna <habcdefgh@gmail.com>", ME, KEY)
    b = s.sanitize_email_sender("Anna <hzyxwvut@gmail.com>", ME, KEY)
    assert a != b and a.endswith("<gmail.com>")
    assert s.sanitize_email_sender("Bücher <shop@bücher.example>", ME, KEY) == "Bücher <xn--bcher-kva.example>"
