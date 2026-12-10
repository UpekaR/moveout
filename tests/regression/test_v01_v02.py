"""Synthetic regression: why v0.1 and v0.2 can count the same mailbox differently (53 vs 44 in the user's scan).

Each category of invented senders runs through the v0.1 classifier (faithful port) and through the real v0.2
pipeline (sanitiser exactly as /api/inbox uses it, then the C++ engine). The printed table shows possible
explanations for a count difference. It does NOT prove why a real inbox count changed: the real mailbox was
never read by these tests and its make-up is unknown.

Run with `python -m pytest -q -s tests/regression` to see the table.
"""
import json
from pathlib import Path

import pytest

import v01_classifier
from backend import sanitize
from backend.engine_client import EngineClient

CORPUS = json.loads((Path(__file__).parent / "corpus_v01_v02.json").read_text(encoding="utf-8"))
IDENT = CORPUS["identifier"]
KEY = b"regression-key"


def run_v02(messages):
    items = [sanitize.sanitize_email_header({"from": m["from"], "subject": m["subject"], "date": None}, IDENT, KEY)
             for m in messages]
    self_sent = sum(1 for m in messages if sanitize.same_email(_addr(m["from"]), IDENT))
    kept = [i for i in items if i is not None]
    req = sanitize.build_engine_request(today="2026-12-10", identifier_type="email", provider="inboxlv",
                                        scenario="closing_email", deadline=None, breach_check="not_checked",
                                        verification="none", synthetic=True, evidence=kept)
    out = EngineClient().analyse(req, IDENT)
    return out, kept, self_sent


def _addr(header):
    from email.utils import parseaddr
    return parseaddr(header)[1]


def counts_line(out, self_sent):
    s = out["summary"]
    return (f"ignored_personal {s['ignored_personal']}, ignored_unmatched {s['ignored_unmatched']}, "
            f"dropped_self_sent {self_sent}, merged_duplicates {s['merged_duplicates']}")


@pytest.mark.parametrize("cat", CORPUS["categories"], ids=lambda c: f"cat{c['id']}")
def test_category(cat):
    v01 = v01_classifier.classify(cat["messages"])
    out, kept, self_sent = run_v02(cat["messages"])
    assert len(v01) == cat["expect"]["v01"], sorted(v01)
    assert out["summary"]["total"] == cat["expect"]["v02"], [a["id"] for a in out["accounts"]]
    s = out["summary"]
    if cat["id"] == 1:
        assert [a["id"] for a in out["accounts"]] == ["u:nordwind-shop.example"]
        assert s["merged_duplicates"] == 2
    elif cat["id"] == 2:
        assert s["ignored_personal"] == 3
    elif cat["id"] == 3:
        assert self_sent == 2 and kept == []
    elif cat["id"] == 4:
        assert sorted(a["id"] for a in out["accounts"]) == ["apple", "google"]
        assert s["merged_duplicates"] == 2
        assert "u:appleid.com" in v01 and "u:<no-reply@youtube.com>" not in v01
    elif cat["id"] == 5:
        assert v01 == {"steam", "bolt", "signal"}
        assert s["ignored_unmatched"] == 3
    elif cat["id"] == 6:
        assert all(i["text"] == "" for i in kept)
        assert s["ignored_unmatched"] == 2
    elif cat["id"] == 7:
        assert all(i["has_code"] is False for i in kept)
        assert s["ignored_unmatched"] == 1
    elif cat["id"] == 8:
        assert s["ignored_unmatched"] == 2


def test_print_table():
    rows, all_msgs = [], []
    for cat in CORPUS["categories"]:
        out, _kept, self_sent = run_v02(cat["messages"])
        rows.append((cat["id"], cat["label"], len(v01_classifier.classify(cat["messages"])),
                     out["summary"]["total"], counts_line(out, self_sent)))
        all_msgs += cat["messages"]
    out, _kept, self_sent = run_v02(all_msgs)
    v01_total = len(v01_classifier.classify(all_msgs))
    lines = ["", "Synthetic regression v0.1 -> v0.2 (invented senders; possible explanations, not proof)",
             f"{'#':<2} {'Category':<44} {'v0.1':>4} {'v0.2':>4}  v0.2 counts line"]
    lines += [f"{i:<2} {label:<44} {a:>4} {b:>4}  {c}" for i, label, a, b, c in rows]
    lines.append(f"{'':<2} {'All categories together':<44} {v01_total:>4} {out['summary']['total']:>4}  "
                 f"{counts_line(out, self_sent)}")
    print("\n".join(lines))
    assert v01_total == sum(r[2] for r in rows)
    assert out["summary"]["total"] == sum(r[3] for r in rows)
