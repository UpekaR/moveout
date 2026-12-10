"""The sanitiser's output must always satisfy the engine's validator (approved change D7).

A varied synthetic corpus is sanitised and sent to the REAL engine binary; every request must exit 0.
"""
import random

from conftest import require_engine_binary

from backend import sanitize as s
from backend.engine_client import EngineClient

KEY = b"agreement-secret"
ME = "kim.example@icloud.com"
PHONE = "+371 2000 1234"

SERVICE_SENDERS = [
    "Revolut <no-reply@revolut.com>", "PayPal <service@intl.paypal.com>", '"Spotify" <no-reply@spotify.com>',
    "Steam Support <noreply@steampowered.com>", "Wise <hello@wise.com>", "noreply@github.com",
    "Nova Shop <no-reply@mail.novashop.example.org>", "=?utf-8?q?Caf=C3=A9?= <x@cafe.example>",
    "Café Ünïcode <hello@xn--caf-dma.example>", "Bücher <shop@bücher.example>", "Shop 2024 <a@shop2024.example>",
    "Order 12345678 <orders@shop.example>", '"anna@friend.example" <bounce@list.example>',
    "<weird@@double.example>", "no address at all", "", "John Smith <john.smith@uni.example>",
    "Uber Receipts <uber.us@uber.com>", "Booking.com <noreply@booking.com>", "Ēriks <eriks@company.lv>",
    "😀 Emoji Shop <hi@emoji.example>", "A" * 400 + " <long@long.example>", "Kim <kim.example@icloud.com>",
]
FREE_SENDERS = [f"Person {i} <person.{i}@{d}>" for i, d in enumerate(
    ["gmail.com", "icloud.com", "outlook.com", "gmx.de", "gmx.net", "proton.me", "inbox.lv", "yahoo.com"] * 3)]
SUBJECTS = [
    "Your verification code is 482913", "Reset your password", "Welcome to the service", "Receipt for order 99812",
    "Your 2026 year in review", "Call me at +371 2000 0000", "Reply to kim.example@icloud.com", "Re: dinner",
    "Fwd: tickets", "Weekly newsletter", "🔐 Security alert 😀", "x" * 450, "@@@ @ @handle", "Kim, your account",
    "Code: 1234-5678-9012", "Sign in from 192.168.10.200", "IBAN LV80BANK0000435195001", "",
]
SMS_SENDERS = ["SEB", "Swedbank", "NovaPay", "Bolt", "+37120000000", "+371 2000 1234", "1830", "29123456",
               "Shop2024", "Ünï", "kim.example@icloud.com", "+44 (0)20 7946 0018", "Revolut", "x" * 120]
SMS_TEXTS = ["Your code is 482913", "Your Bolt code: 6612.", "Sveiki! Vai rit tiekamies 18:00?",
             "PIN 8812 for parcel", "Use 559 102 to verify", "Call +371 2000 0000", "Telegram code 72915",
             "Wrapped 2026: log in", "🙂 code 1234 🙂", "y" * 400, "mail me: kim.example@icloud.com", ""]
BREACHES = [
    {"Name": "Canva", "Domain": "canva.com", "BreachDate": "2019-05-24", "DataClasses": ["Email addresses", "Passwords"]},
    {"Name": "Collection1", "Domain": "", "BreachDate": "2019-01-07", "DataClasses": ["Email addresses"]},
    {"Name": "Breach2024", "Domain": "breach2024.example", "BreachDate": "2024-02-30", "DataClasses": ["Phone 12345"]},
    {"name": "LinkedIn", "domain": "linkedin.com", "date": "2012-05-05", "classes": ["Email addresses"] * 150},
    {"Name": "", "Domain": "", "BreachDate": None},
]
DATES = ["2026-11-02T10:00:00+00:00", "Mon, 02 Nov 2026 10:00:00 +0000", None, "garbage", "2026-12-09",
         "1899-12-31", "2199-12-31T23:59:59"]


def corpus(rng: random.Random) -> tuple:
    email_items, sms_items = [], []
    for _ in range(220):
        sender = rng.choice(SERVICE_SENDERS + FREE_SENDERS)
        subject = rng.choice(SUBJECTS)
        email_items.append({"from": sender, "subject": subject, "date": rng.choice(DATES)})
    for _ in range(120):
        sms_items.append({"source": "sms", "sender": rng.choice(SMS_SENDERS), "text": rng.choice(SMS_TEXTS),
                          "date": rng.choice(DATES), "has_code": rng.random() < 0.5})
    return email_items, sms_items


def build(email_items, sms_items, identifier, ident_type, breach_check):
    ev = [s.sanitize_email_header(h, identifier, KEY) for h in email_items]
    ev += [s.sanitize_import_item(i, identifier, KEY) for i in sms_items]
    ev += [s.sanitize_import_item({**i, "source": "email"}, identifier, KEY) for i in sms_items[:30]]
    ev = [e for e in ev if e is not None]
    br = [b for b in (s.sanitize_breach(x, identifier) for x in BREACHES) if b is not None]
    return s.build_engine_request(today="2026-12-10", identifier_type=ident_type,
                                  provider=s.provider_for(ident_type, identifier),
                                  scenario="closing_email" if ident_type == "email" else "phone_change",
                                  deadline="2027-01-31", breach_check=breach_check, verification="simulated",
                                  synthetic=False, evidence=ev, breach_evidence=br,
                                  user_states={"revolut": {"status": "migrated"}})


def test_corpus_always_accepted_by_real_engine():
    require_engine_binary()
    client = EngineClient()
    rng = random.Random(20261210)
    runs = 0
    for round_ in range(12):
        email_items, sms_items = corpus(rng)
        assert len(email_items) + len(sms_items) >= 300
        identifier, ident_type = (ME, "email") if round_ % 2 == 0 else (PHONE, "phone")
        breach_check = ("checked", "not_checked", "unavailable")[round_ % 3]
        req = build(email_items, sms_items, identifier, ident_type, breach_check)
        result = client.analyse(req, identifier)  # raises on any non-zero exit or privacy violation
        assert result["schema_version"] == 1
        runs += 1
    assert runs == 12


def test_two_free_mail_people_stay_separate_streams():
    """Observed in Step 0: sanitised free-mail people count as ignored_personal, one per item, and their
    sanitised senders differ, so the engine keys them as separate streams."""
    require_engine_binary()
    items = [s.sanitize_email_header({"from": f"P <p{i}@gmail.com>", "subject": "Your account", "date": None},
                                     ME, KEY) for i in range(2)]
    assert items[0]["sender"] != items[1]["sender"]
    req = s.build_engine_request(today="2026-12-10", identifier_type="email", provider="icloud",
                                 scenario="graduation", deadline=None, breach_check="not_checked",
                                 verification="simulated", synthetic=False, evidence=items)
    out = EngineClient().analyse(req, ME)
    assert out["summary"]["ignored_personal"] == 2
    assert out["summary"]["ignored_unmatched"] == 0
    assert out["accounts"] == []


def test_sanitised_service_senders_still_match_catalog_and_unknown_domains():
    require_engine_binary()
    heads = [{"from": "Revolut <no-reply@revolut.com>", "subject": "Your verification code", "date": None},
             {"from": "noreply@github.com", "subject": "Welcome", "date": None},
             {"from": "Nova Shop <no-reply@mail.novashop.example.org>", "subject": "Confirm your account",
              "date": None}]
    items = [s.sanitize_email_header(h, ME, KEY) for h in heads]
    req = s.build_engine_request(today="2026-12-10", identifier_type="email", provider="icloud",
                                 scenario="graduation", deadline=None, breach_check="not_checked",
                                 verification="simulated", synthetic=False, evidence=items)
    ids = {a["id"] for a in EngineClient().analyse(req, ME)["accounts"]}
    assert ids == {"revolut", "github", "u:example.org"}
