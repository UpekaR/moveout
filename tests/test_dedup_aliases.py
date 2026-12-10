"""Curated catalog aliases: each brand family becomes one account; no domain belongs to two services."""
import json
from collections import Counter

import pytest
from conftest import ROOT

from backend import sanitize as s
from backend.engine_client import EngineClient

CATALOG = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
KEY = b"alias-test"

FAMILIES = {
    "apple": ["Apple <no_reply@email.apple.com>", "Apple ID <appleid@id.apple.com>", "Apple <appleid@appleid.com>",
              "<no-reply@appleid.com>", "Apple Support <support@appleid.com>", "iCloud <news@insideicloud.icloud.com>",
              "Apple <news@apple.com>"],
    "google": ["Google <no-reply@accounts.google.com>", "Google <googlealerts-noreply@google.com>",
               "YouTube <noreply@youtube.com>"],
    "microsoft": ["Microsoft account team <account-security-noreply@accountprotection.microsoft.com>",
                  "Microsoft <msa@communication.microsoft.com>"],
    "facebook": ["Facebook <security@facebookmail.com>", "Facebook <notification@facebook.com>"],
    "instagram": ["Instagram <security@mail.instagram.com>", "Instagram <no-reply@instagram.com>"],
    "amazon": ["Amazon.de <bestellbestaetigung@amazon.de>", "Amazon <account-update@amazon.com>",
               "Amazon.co.uk <auto-confirm@amazon.co.uk>"],
    "paypal": ["PayPal <service@paypal.com>", "PayPal <service@intl.paypal.com>", "PayPal <service@paypal.lv>"],
    "revolut": ["Revolut <no-reply@revolut.com>", "Revolut <noreply@info.revolut.com>"],
}


@pytest.mark.parametrize("family", sorted(FAMILIES))
def test_each_alias_family_is_one_account(family):
    items = [s.sanitize_email_header({"from": f, "subject": "Your account", "date": None}, "me@gmail.com", KEY)
             for f in FAMILIES[family]]
    req = s.build_engine_request(today="2026-12-10", identifier_type="email", provider="gmail", scenario="closing_email",
                                 deadline=None, breach_check="not_checked", verification="none", synthetic=True,
                                 evidence=items)
    out = EngineClient().analyse(req)
    assert [a["id"] for a in out["accounts"]] == [family]
    assert out["summary"]["merged_duplicates"] == len({i["sender"] for i in items}) - 1


def test_no_domain_in_two_catalog_entries():
    counts = Counter(d for svc in CATALOG["services"] for d in svc.get("domains", []))
    assert [d for d, n in counts.items() if n > 1] == []


def test_no_catalog_domain_is_a_personal_domain():
    """icloud.com, outlook.com and the like stay personal: adding them to a service would turn every friend
    writing from such an address into that service (catalog domains are checked first)."""
    personal = set(CATALOG["personal_domains"])
    for svc in CATALOG["services"]:
        for d in svc.get("domains", []):
            assert d not in personal, (svc["id"], d)


def test_unknown_domains_are_not_merged_by_name_similarity():
    items = [s.sanitize_email_header({"from": f, "subject": "Confirm your account", "date": None}, None, KEY)
             for f in ("Nova <a@novashop.example>", "Nova <a@novashop-mail.example>")]
    req = s.build_engine_request(today="2026-12-10", identifier_type="email", provider="gmail", scenario="closing_email",
                                 deadline=None, breach_check="not_checked", verification="none", synthetic=True,
                                 evidence=items)
    ids = sorted(a["id"] for a in EngineClient().analyse(req)["accounts"])
    assert ids == ["u:novashop-mail.example", "u:novashop.example"]


def test_brand_display_name_kept_when_brand_is_in_the_domain():
    """Root-cause fix for issue 2: "Apple <appleid@appleid.com>" lost its display name in Phase 2."""
    assert s.sanitize_email_sender("Apple <appleid@appleid.com>", None, KEY) == "Apple <appleid.com>"
    assert s.sanitize_email_sender("John Smith <john.smith@uni.example>", None, KEY) == "<uni.example>"
