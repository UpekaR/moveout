"""Phase 5: identifier-specific guidance, catalog additions and the unknown-domain breach merge, through the API."""
import json
import re

from conftest import ROOT, server, verify

CATALOG = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
PHONE_WORDS = re.compile(r"phone|sms|number", re.I)


def start(client, dataset):
    r = client.post("/api/demo/start", json={"dataset": dataset})
    assert r.status_code == 200, r.text
    return r.json()


def test_catalog_has_no_old_how_key_and_wording_fits_each_type():
    for s in CATALOG["services"]:
        assert "how" not in s, s["id"]
        assert not PHONE_WORDS.search(s.get("how_email", "")), s["id"]
        assert "email address" not in s.get("how_phone", "").lower(), s["id"]


def test_email_and_phone_demo_guidance(client):
    email = start(client, "email")["analysis"]["accounts"]
    phone = start(client, "phone")["analysis"]["accounts"]
    for a in email:
        assert isinstance(a["how_is_generic"], bool) and a["how"], a["id"]
        assert not PHONE_WORDS.search(a["how"]), (a["id"], a["how"])
    for a in phone:
        assert isinstance(a["how_is_generic"], bool) and a["how"], a["id"]
        assert "email address" not in a["how"].lower(), (a["id"], a["how"])
    revolut = next(a for a in email if a["id"] == "revolut")
    assert revolut["how_is_generic"] is True
    assert revolut["how"].startswith("Sign in to Revolut, open your account or security settings, change the email")
    unknown = [a for a in email if not a["in_catalog"]]
    assert unknown and all(a["how_is_generic"] for a in unknown)
    assert any(not a["how_is_generic"] for a in email)  # precise paths remain where known
    whatsapp = [a for a in phone if a["id"] == "whatsapp"]
    assert whatsapp and whatsapp[0]["how_is_generic"] is False and "Change number" in whatsapp[0]["how"]


def test_reports_and_page_label_generic_guidance(client):
    d = start(client, "email")
    h = {"X-Analysis-Secret": d["owner_secret"]}
    html = client.get(f"/api/analysis/{d['analysis_id']}/report?format=html", headers=h).text
    md = client.get(f"/api/analysis/{d['analysis_id']}/report?format=markdown", headers=h).text
    assert '<span class="generic">General guidance</span>' in html
    assert "How to change it (General guidance): Sign in to Revolut" in md
    assert "Revolut app" not in html + md  # the old phone path is gone from email mode
    js = (ROOT / "static" / "app.js").read_text(encoding="utf-8")
    assert "acc.how_is_generic" in js and "'General guidance'" in js


def test_canva_moves_into_the_catalog_without_changing_demo_levels(client, monkeypatch):
    """Phase 5 added Canva (developer). The demo's single old Canva welcome mail used to be the unknown account
    u:canva.com (49, medium); it is now the catalog account canva (43, medium), so the pinned totals hold."""
    monkeypatch.setattr(server, "today_iso", lambda: "2026-12-10")
    accounts = start(client, "email")["analysis"]["accounts"]
    ids = {a["id"] for a in accounts}
    assert "u:canva.com" not in ids
    canva = next(a for a in accounts if a["id"] == "canva")
    assert (canva["score"], canva["level"], canva["category"]) == (43, "medium", "developer")
    sens = next(f for f in canva["factors"] if f["name"] == "sensitivity")
    assert sens["explanation"] == "Accounts in the category 'work and productivity' have this level of sensitivity."


def test_unknown_domain_breach_merges_with_live_email_account(client, rec):
    rec.headers = [{"from": "NovaPay <no-reply@mail.novapay.example>", "subject": "Your verification code",
                    "date": "2026-11-02T10:00:00+00:00"}]
    rec.breaches = [
        {"name": "NovaPay", "title": "NovaPay", "domain": "novapay.example", "date": "2024-03-01",
         "classes": ["Email addresses", "Passwords"]},
        {"name": "ShopCN", "title": "ShopCN", "domain": "shop.com.cn", "date": "2022-01-01",
         "classes": ["Email addresses"]},
    ]
    auth = verify(client, rec)
    scan = client.post("/api/inbox", json={"app_password": "x"}, headers=auth).json()
    assert {a["id"] for a in scan["analysis"]["accounts"]} == {"u:novapay.example"}
    merged_before = scan["analysis"]["summary"]["merged_duplicates"]
    after = client.get("/api/breaches", headers=auth).json()["analysis"]
    ids = {a["id"] for a in after["accounts"]}
    assert ids == {"u:novapay.example", "b:shop.com.cn"}  # exact domain merged; uncertain suffix kept apart
    nova = next(a for a in after["accounts"] if a["id"] == "u:novapay.example")
    assert next(f for f in nova["factors"] if f["name"] == "breach_exposure")["value_hundredths"] == 100
    assert after["summary"]["merged_duplicates"] == merged_before + 1
