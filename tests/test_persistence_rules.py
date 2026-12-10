"""Static checks of the browser persistence rules (Phase 3 section 4 and security rows 3 and 13)."""
import re

from conftest import ROOT

JS = (ROOT / "static" / "app.js").read_text(encoding="utf-8")


def storage_writes():
    return re.findall(r"(?:localStorage|sessionStorage)\.setItem\(([^;]*)\)", JS)


def test_session_token_stays_in_memory():
    assert "sessionStorage" not in JS
    for call in storage_writes():
        assert "token" not in call.lower(), call
    assert "document.cookie" not in JS


def test_only_salt_and_states_are_written():
    writes = storage_writes()
    assert len(writes) == 2
    assert any(w.startswith("'moveout:v2:salt'") for w in writes)
    assert any(w.startswith("key, JSON.stringify(states)") for w in writes)


def test_namespaces_and_salted_type_specific_hash():
    assert "'moveout:v2:' + hex(await sha256(salt() + '|' + type + '|' +" in JS
    assert "'moveout:demo:' + (dataset === 'phone' ? 'phone' : 'email')" in JS  # moveout:demo:<dataset>
    assert "moveout:v2:salt" in JS


def test_web_crypto_required_no_weak_fallback():
    assert "crypto.subtle.digest('SHA-256'" in JS
    assert "crypto.getRandomValues" in JS
    assert "Math.random" not in JS
    assert "fnv" not in JS.lower() and "0x811c9dc5" not in JS
    assert re.search(r"if \(!\(window\.crypto && crypto\.subtle", JS)


def test_saved_entries_hold_only_status_and_toggles():
    m = re.search(r"out\[id\] = \{([^}]*)\}", JS)
    assert m and set(re.findall(r"(\w+):", m.group(1))) == {"status", "confirmed_active", "confirmed_dependency"}


def test_forget_button_and_unsaved_import_notice():
    html = (ROOT / "static" / "index.html").read_text(encoding="utf-8")
    assert "Forget saved progress for this identifier" in html
    assert "localStorage.removeItem(storageKey)" in JS
    assert "not saved" in JS  # imports without an identifier tell the user progress is not persisted


def test_identifier_change_clears_context():
    assert "function clearContext" in JS
    assert re.search(r"function setMode[\s\S]{0,400}clearContext\(", JS)
    assert re.search(r"function identifierChanged[\s\S]{0,400}clearContext\(", JS)
