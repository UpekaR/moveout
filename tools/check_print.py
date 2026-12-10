"""Print check for the HTML report (development tool, synthetic data only).

Builds the synthetic email demo report (with synthetic breaches and a few statuses) and the phone demo report
through the normal demo endpoints, prints both to PDF with Microsoft Edge headless and checks with pypdf that
no content was lost: every account name, every factor explanation, every evidence line, every method line and
the disclaimer must appear in the PDF text.

Usage (project root):  python tools\\check_print.py [--out DIR] [--keep]
  --out DIR   where the HTML and PDF files go (default: a new folder under %TEMP%; never the repository)
  --keep      keep the files and print their paths (default: delete them afterwards)

Exit codes: 0 all checks passed, 1 content missing from a PDF, 2 setup problem (Edge, pypdf or engine missing).
Text extraction proves the text is in the PDF; it does not prove that nothing covers it. Look at the PDF too.
"""
import argparse
import html
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

EDGE_CANDIDATES = [
    Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft/Edge/Application/msedge.exe",
    Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Microsoft/Edge/Application/msedge.exe",
]
STATES = {  # a few statuses so the Resolved section and the status column are filled
    "revolut": {"status": "in_progress", "confirmed_active": True, "confirmed_dependency": False},
    "spotify": {"status": "migrated", "confirmed_active": False, "confirmed_dependency": False},
    "steam": {"status": "closed", "confirmed_active": False, "confirmed_dependency": False},
    "linkedin": {"status": "needs_check", "confirmed_active": False, "confirmed_dependency": False},
}


def find_edge():
    for p in EDGE_CANDIDATES:
        if p.exists():
            return p
    return shutil.which("msedge")


def norm(text: str) -> str:
    """Compare text without whitespace, so wrapping and line breaks in the PDF do not matter."""
    text = unicodedata.normalize("NFKC", html.unescape(text))
    return re.sub(r"\s+", "", text)


class SectionText(HTMLParser):
    """Collects the text of <p> and <li> elements under the Method and Limitations headings."""

    def __init__(self):
        super().__init__()
        self.section = None
        self.in_h2 = False
        self.depth = 0
        self.buf = []
        self.items = []
        self.h2 = []

    def handle_starttag(self, tag, attrs):
        if tag == "h2":
            self.in_h2, self.h2 = True, []
        elif tag in ("p", "li", "td") and self.section:
            self.depth += 1
            if self.depth == 1:
                self.buf = []

    def handle_endtag(self, tag):
        if tag == "h2":
            self.in_h2 = False
            title = "".join(self.h2).strip()
            self.section = title if title in ("Method", "Limitations and disclaimer") else None
        elif tag in ("p", "li", "td") and self.section and self.depth:
            self.depth -= 1
            if self.depth == 0:
                t = "".join(self.buf).strip()
                if t:
                    self.items.append(t)

    def handle_data(self, data):
        if self.in_h2:
            self.h2.append(data)
        elif self.section and self.depth:
            self.buf.append(data)


def expected_strings(analysis: dict, report_html: str) -> list:
    out = []
    for a in analysis["accounts"]:
        out.append(("account", a["name"]))
        for f in a["factors"]:
            out.append(("factor explanation", f["explanation"]))
        if a.get("how"):
            out.append(("how", a["how"]))
    # evidence lines and site texts come straight from the HTML list items of the appendix
    for m in re.finditer(r"<li>(Evidence: .*?|How to change it: .*?)</li>", report_html):
        out.append(("evidence/how line", re.sub(r"<[^>]+>", "", m.group(1))))
    for m in re.finditer(r'<span class="url">(.*?)</span>', report_html):
        out.append(("site", m.group(1)))
    p = SectionText()
    p.feed(report_html)
    for t in p.items:
        out.append(("method/limitations line", t))
    out.append(("disclaimer", analysis["disclaimer"]))
    return out


def build_reports(outdir: Path) -> list:
    from fastapi.testclient import TestClient

    from backend import server

    reports = []
    with TestClient(server.app, base_url="http://127.0.0.1") as c:
        for dataset in ("email", "phone"):
            r = c.post("/api/demo/start", json={"dataset": dataset})
            r.raise_for_status()
            body = r.json()
            aid, h = body["analysis_id"], {"X-Analysis-Secret": body["owner_secret"]}
            analysis = body["analysis"]
            if dataset == "email":
                c.post(f"/api/demo/{aid}/breaches", headers=h).raise_for_status()
                ids = {a["id"] for a in analysis["accounts"]}
                states = {k: v for k, v in STATES.items() if k in ids}
                r = c.put(f"/api/analysis/{aid}/states", headers=h, json={"user_states": states})
                r.raise_for_status()
                analysis = r.json()["analysis"]
            rep = c.get(f"/api/analysis/{aid}/report", params={"format": "html"}, headers=h)
            rep.raise_for_status()
            path = outdir / f"SYNTHETIC-{dataset}-demo-report.html"
            path.write_bytes(rep.content)
            reports.append((dataset, path, analysis, rep.text))
    return reports


def to_pdf(edge, html_path: Path) -> Path:
    pdf = html_path.with_suffix(".pdf")
    if pdf.exists():
        pdf.unlink()
    profile = html_path.parent / "edge-profile"
    subprocess.run([str(edge), "--headless", "--disable-gpu", "--no-first-run", "--no-pdf-header-footer",
                    f"--user-data-dir={profile}", f"--print-to-pdf={pdf}", html_path.as_uri()],
                   capture_output=True, timeout=120, check=False)
    if not pdf.exists():
        raise RuntimeError(f"Edge did not write {pdf.name}")
    return pdf


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()

    try:
        from pypdf import PdfReader
    except ImportError:
        print("SKIP: pypdf is not installed (pip install -r requirements-dev.txt).")
        return 2
    edge = find_edge()
    if not edge:
        print("SKIP: Microsoft Edge was not found; the print check needs Edge headless.")
        return 2

    outdir = Path(args.out) if args.out else Path(tempfile.mkdtemp(prefix="moveout-print-"))
    outdir.mkdir(parents=True, exist_ok=True)
    if ROOT in outdir.resolve().parents or outdir.resolve() == ROOT:
        print("Refusing to write inside the repository; choose a folder outside it.")
        return 2
    failures = 0
    try:
        for dataset, html_path, analysis, report_html in build_reports(outdir):
            pdf = to_pdf(edge, html_path)
            reader = PdfReader(str(pdf))
            text = norm("".join(page.extract_text() or "" for page in reader.pages))
            wanted = expected_strings(analysis, report_html)
            missing = [(kind, s) for kind, s in wanted if norm(s) not in text]
            print(f"{dataset} demo: {len(analysis['accounts'])} accounts, {len(reader.pages)} PDF pages, "
                  f"{len(wanted)} strings checked, {len(missing)} missing")
            for kind, s in missing[:15]:
                print(f"  MISSING {kind}: {html.unescape(s)[:110]}")
            failures += len(missing)
            if args.keep:
                print(f"  html: {html_path}\n  pdf:  {pdf}")
    finally:
        if not args.keep:
            shutil.rmtree(outdir, ignore_errors=True)
    print("PRINT CHECK " + ("PASSED" if failures == 0 else f"FAILED ({failures} strings missing)"))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
