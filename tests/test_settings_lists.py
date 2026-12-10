"""The fail-closed free-mail fallback must match the catalog's personal_domains (security row 10)."""
import json

from conftest import ROOT

from backend import settings


def test_fallback_personal_list_equals_catalog():
    cat = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
    assert sorted(settings._DEFAULT_PERSONAL) == sorted(cat["personal_domains"])


def test_loaded_list_equals_catalog():
    cat = json.loads((ROOT / "config" / "services.json").read_text(encoding="utf-8"))
    assert sorted(settings.PERSONAL_DOMAINS) == sorted(cat["personal_domains"])


def test_fallback_used_when_catalog_missing(tmp_path):
    assert settings.load_personal_domains(tmp_path) == settings._DEFAULT_PERSONAL
