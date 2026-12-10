"""Phase 5: keep the documentation honest. References must point at real code, numbers must look like real test
output, the title must not promise AI, no document may claim live SMTP or HIBP tests, and screenshots must be used."""
import re

import pytest
from conftest import ROOT

DOCS = ROOT / "docs"
ENGINE = ROOT / "engine"
README = (ROOT / "README.md").read_text(encoding="utf-8")
REQUIRED_DOCS = ["architecture.md", "uml.md", "oop-mapping.md", "risk-model.md", "security.md", "windows-setup.md",
                 "roadmap.md", "demo-script.md"]
# `include/moveout/account.hpp:25 — Account::addEvidence` (path relative to engine/)
REF = re.compile(r"`((?:include|src|tests)/[\w/.\-]+):(\d+) — ([^`]+)`")


def all_docs():
    files = [ROOT / "README.md", ROOT / "CHANGELOG.md"] + [DOCS / n for n in REQUIRED_DOCS]
    return {p.name: p.read_text(encoding="utf-8") for p in files}


def names_in(label: str) -> list:
    """`Account::status_` -> ['status_', 'Account']; `EmailEvidence : Evidence` -> ['EmailEvidence'];
    `RecencyFactor::evaluate ... override` -> ['evaluate', 'RecencyFactor']."""
    head = re.split(r" \.\.\.| : |\(", label, maxsplit=1)[0].strip()
    parts = [p for p in head.split("::") if p]
    return list(reversed(parts)) if parts else [label]


def test_required_documents_exist():
    for name in REQUIRED_DOCS:
        assert (DOCS / name).is_file(), name
    assert (ROOT / "CHANGELOG.md").is_file()
    assert not (ROOT / "LICENSE").exists() and "License: to be decided by the author." in README


def test_every_oop_reference_points_at_the_named_code():
    text = (DOCS / "oop-mapping.md").read_text(encoding="utf-8")
    refs = REF.findall(text)
    assert len(refs) >= 27  # at least three per concept
    for path, line, label in refs:
        f = ENGINE / path
        assert f.is_file(), path
        lines = f.read_text(encoding="utf-8").splitlines()
        n = int(line)
        assert 1 <= n <= len(lines), f"{path}:{line} beyond end of file"
        names = names_in(label)
        assert any(name in lines[n - 1] for name in names), f"{path}:{line} does not contain {names}: {lines[n - 1]!r}"
    concepts = re.findall(r"^## \d+\. (.+)$", text, flags=re.M)
    assert concepts == ["Classes and objects", "Encapsulation", "Inheritance", "Abstraction", "Polymorphism",
                        "Constructors and destructors", "Overloading", "Overriding", "Exception handling"]


def test_readme_oop_table_uses_checked_references():
    rows = REF.findall(README)
    assert len(rows) >= 9
    mapping = (DOCS / "oop-mapping.md").read_text(encoding="utf-8")
    for path, line, label in rows:
        assert f"`{path}:{line} — {label}`" in mapping, (path, line, label)


def test_readme_test_numbers_look_like_real_output():
    assert re.search(r"\b\d+ tests, \d+ checks, 0 failures\b", README)
    assert re.search(r"\b\d+ passed\b", README)
    assert re.search(r"Test results \(\d{1,2} \w+ \d{4}\)", README)


def test_title_has_no_ai_claim():
    for name, text in all_docs().items():
        assert "AI-Assisted" not in text, name
    assert README.startswith("# MoveOut: A Digital Identity Migration and Account Security Management System")
    for f in (ROOT / "static" / "index.html", ROOT / "engine" / "src" / "report_generator.cpp"):
        assert "AI-Assisted" not in f.read_text(encoding="utf-8")


LIVE_CLAIM = re.compile(r"(SMTP|OTP delivery|HIBP|Have I Been Pwned)[^.\n|]{0,60}\b(tested|verified) (live|end to end|"
                        r"with a real)", re.I)


def test_no_document_claims_live_smtp_or_hibp_tests():
    for name, text in all_docs().items():
        for m in LIVE_CLAIM.finditer(text):
            window = text[max(0, m.start() - 40):m.end()]
            assert re.search(r"\bnot\b|\bnever\b|n't", window), f"{name}: {m.group(0)!r}"
    for name in ("README.md", "security.md"):
        text = all_docs()[name]
        assert "Verification status" in text
        assert re.search(r"SMTP[^\n]*\|[^\n]*Not tested", text), name
        assert re.search(r"HIBP[^\n]*\|[^\n]*Not tested", text), name
        assert re.search(r"Outlook[^\n]*\|[^\n]*(Unverified|Not tested)", text), name
        assert re.search(r"iCloud[^\n]*\|[^\n]*Tested manually", text), name


def test_every_screenshot_is_referenced_and_synthetic_only():
    shots = sorted((DOCS / "screenshots").glob("*.png"))
    assert len(shots) >= 5
    for p in shots:
        assert f"docs/screenshots/{p.name}" in README, p.name
    assert "live" not in " ".join(p.name for p in shots).lower()


CODE_NAMES = None


def code_names() -> set:
    global CODE_NAMES
    if CODE_NAMES is None:
        names = set()
        for f in list((ENGINE / "include").rglob("*.hpp")) + list((ENGINE / "src").rglob("*.cpp")):
            names.update(re.findall(r"\b(?:class|struct)\s+(\w+)", f.read_text(encoding="utf-8")))
        CODE_NAMES = names
    return CODE_NAMES


def mermaid_blocks(text):
    return re.findall(r"```mermaid\n(.*?)```", text, flags=re.S)


def test_uml_class_diagram_uses_only_real_classes():
    blocks = mermaid_blocks((DOCS / "uml.md").read_text(encoding="utf-8"))
    assert blocks
    declared = set()
    for b in blocks:
        declared.update(re.findall(r"^\s*class (\w+)", b, flags=re.M))
        for a, c in re.findall(r"^\s*(\w+) [<*o.|-]+[-.>|*o]+ (\w+)", b, flags=re.M):
            declared.update((a, c))
    assert len(declared) >= 25
    missing = sorted(declared - code_names())
    assert not missing, missing


@pytest.mark.parametrize("doc", ["README.md", "architecture.md"])
def test_architecture_diagrams_name_real_files(doc):
    text = README if doc == "README.md" else (DOCS / doc).read_text(encoding="utf-8")
    blocks = mermaid_blocks(text)
    assert len(blocks) >= 2, doc
    for b in blocks:
        for f in re.findall(r"\b([\w/]+\.(?:py|js|html|cpp|hpp|json|ps1))\b", b):
            hits = list(ROOT.rglob(f.split("/")[-1]))
            hits = [h for h in hits if ".venv" not in h.parts and "build" not in h.parts]
            assert hits, f"{doc}: {f} not found"
        for cls in re.findall(r"\b([A-Z]\w+(?:Report|Engine|Planner|Analyzer|Catalog|Factory|Generator|Session|Factor))\b", b):
            assert cls in code_names(), f"{doc}: {cls}"
