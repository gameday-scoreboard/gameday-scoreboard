"""Every device page row and every /gameday/set key is named on a docs page.

"Docs updated" passes when any docs page changes, so nothing notices a new
device page row or a new set key that no page names at all. This does:

  rows  each row label on the device page (<label> text and the controlDefs
        labels in firmware/web/app.js) appears in bold on some page under
        docs/wiki/src/content/docs/, like **Night schedule**, as a whole
        phrase in a bold run (any case), the way the pages name controls
  keys  each key in tests/fixtures/api/set_params.json appears on a page as
        code, `big`, or as big= in a command

A row or key no page names goes in scripts/docs_coverage_allow.json with the
reason it isn't documented (bench only, an older key, no page lists the API's
keys yet). The check also fails on an allowlist entry that is out of date: a
page names it now, or the row or key is gone. Either way, drop the entry.

Where a change's docs go is listed in docs/wiki/README.md.

CI's "Docs updated" job runs it on every PR into dev.

  python3 scripts/docs_coverage.py           check this checkout
  python3 scripts/docs_coverage.py --list    every row and key, and where it's named
  python3 scripts/docs_coverage.py --selftest
"""

import html
import json
import os
import re
import sys
from pathlib import Path

APP_JS = "firmware/web/app.js"
SET_KEYS = "tests/fixtures/api/set_params.json"
PAGES = "docs/wiki/src/content/docs"
ALLOW = "scripts/docs_coverage_allow.json"

# Text before the first tag or ${ in a <label>, and the label: "..." of a
# control the page builds from controlDefs (slider labels included).
LABEL = re.compile(r"<label\b[^>]*>([^<`]*)")
DEF_LABEL = re.compile(r"""\blabel:\s*"([^"]+)\"""")
BOLD = re.compile(r"\*\*([^*\n]+)\*\*")
MIN_REASON = 10


def norm(text):
    return re.sub(r"\s+", " ", text.replace("’", "'")).strip().lower()


def row_labels(app_js):
    """The device page's row labels, in page order, each once."""
    found = []
    for m in LABEL.finditer(app_js):
        text = html.unescape(m.group(1).split("${")[0]).strip()
        if text:
            found.append(text)
    found += DEF_LABEL.findall(app_js)
    return list(dict.fromkeys(found))


def phrase(name):
    return re.compile(r"(?<!\w)" + re.escape(norm(name)) + r"(?!\w)")


def row_pages(label, pages):
    pat = phrase(label)
    return [p for p, text in pages.items() if any(pat.search(norm(b)) for b in BOLD.findall(text))]


def key_pages(key, pages):
    pat = re.compile(r"`" + re.escape(key) + r"`|(?<![\w-])" + re.escape(key) + r"=")
    return [p for p, text in pages.items() if pat.search(text)]


def coverage(app_js, set_keys, pages):
    """{"rows": {label: [pages]}, "keys": {key: [pages]}}."""
    return {
        "rows": {l: row_pages(l, pages) for l in row_labels(app_js)},
        "keys": {k: key_pages(k, pages) for k in set_keys},
    }


WHAT = {"rows": "device page row", "keys": "/gameday/set key"}
HOW = {
    "rows": "Name it in bold on the page for its feature and on using/device-page.md",
    "keys": "Name it on a page as `{name}` or {name}= in a command",
}


def problems(app_js, set_keys, pages, allow):
    """The check's failures, each a sentence that says what to do."""
    out = []
    for kind in ("rows", "keys"):
        if not isinstance(allow.get(kind, {}), dict):
            out.append(f'{ALLOW}: "{kind}" should map each name to its reason')
    for kind in allow:
        if kind not in WHAT:
            out.append(f'{ALLOW}: unknown group "{kind}"; it holds "rows" and "keys"')
    cov = coverage(app_js, set_keys, pages)
    for kind in ("rows", "keys"):
        listed = allow.get(kind, {}) if isinstance(allow.get(kind, {}), dict) else {}
        for name, where in cov[kind].items():
            if where and name in listed:
                out.append(f"{WHAT[kind]} {name!r} is named on {where[0]} now. Remove it from {ALLOW}.")
            elif not where and name not in listed:
                out.append(f"{WHAT[kind]} {name!r} isn't named on any page under {PAGES}. "
                           + HOW[kind].format(name=name)
                           + f", or add it to {ALLOW} with the reason it has no docs.")
        for name, reason in listed.items():
            if name not in cov[kind]:
                out.append(f"{ALLOW} lists {WHAT[kind]} {name!r}, which is gone. Remove it.")
            elif not isinstance(reason, str) or len(reason.strip()) < MIN_REASON:
                out.append(f"{ALLOW}: {WHAT[kind]} {name!r} needs its reason, a short sentence.")
    return out


def read(root):
    """(app_js, set_keys, pages, allow) from a checkout or an extracted tree."""
    root = Path(root)
    app_js = (root / APP_JS).read_text(encoding="utf-8")
    set_keys = json.loads((root / SET_KEYS).read_text(encoding="utf-8"))
    base = root / PAGES
    pages = {p.relative_to(base).as_posix(): p.read_text(encoding="utf-8")
             for p in sorted(base.rglob("*")) if p.suffix in (".md", ".mdx")}
    allow_path = root / ALLOW
    allow = json.loads(allow_path.read_text(encoding="utf-8")) if allow_path.exists() else {}
    return app_js, set_keys, pages, allow


def check(root):
    """The problems for a checkout or an extracted tree (pr-preflight calls this)."""
    return problems(*read(root))


def selftest():
    app = ('<div class="ctl"><label>Night schedule<small>x</small></label></div>'
           '<label for="a">Free PSRAM</label><label>${t}</label><label for=b></label>'
           '<label>Only today&#39;s games</label>'
           '{ name: "Log Level", into: "#diagCtls", label: "Log detail" },'
           '{ domain: "light", label: "Panel on", slider: { label: "Brightness" } }')
    keys = ["night", "big", "panels", "spark"]
    pages = {
        "using/device-page.md": "Set the **Night schedule** and **Brightness**. The `night` key.\n"
                                "The **Log detail** setting. **Only today’s games**. Panel on.",
        "using/backup.md": 'Like `"kept":["nick"]` and panels=4.',
    }
    labels = row_labels(app)
    assert labels == ["Night schedule", "Free PSRAM", "Only today's games", "Log detail",
                      "Panel on", "Brightness"], labels
    cov = coverage(app, keys, pages)
    assert cov["rows"]["Night schedule"] == ["using/device-page.md"]
    assert cov["rows"]["Only today's games"], "curly apostrophe on the page"
    assert not cov["rows"]["Panel on"], "named, but not in bold"
    assert not cov["rows"]["Free PSRAM"]
    assert cov["keys"]["night"] and cov["keys"]["panels"] and not cov["keys"]["big"]
    assert key_pages("night", {"p": "The `nightstart` key, at night=."}) == ["p"], "night= counts"
    assert key_pages("night", {"p": "The `nightstart` key and darknight=1."}) == []
    assert row_pages("Look", {"p": "**Weather look**"}) == ["p"], "a whole word in a bold run"
    assert row_pages("Day", {"p": "**Game Daycard**"}) == []

    good = {"rows": {"Free PSRAM": "Named as free memory in Diagnostics.", "Panel on": "Bench only, for now."},
            "keys": {"big": "API only, no page lists it yet.", "spark": "Accepted and ignored."}}
    assert problems(app, keys, pages, good) == [], problems(app, keys, pages, good)

    def fails(allow, *words):
        got = problems(app, keys, pages, allow)
        assert len(got) == 1 and all(w in got[0] for w in words), (words, got)

    fails({**good, "keys": {"spark": "Accepted and ignored."}}, "'big'", "isn't named")
    fails({**good, "rows": {"Panel on": "Bench only, for now."}}, "'Free PSRAM'", "isn't named")
    fails({**good, "keys": {**good["keys"], "night": "Older key, kept for apps."}}, "'night'", "named on", "Remove")
    fails({**good, "keys": {**good["keys"], "fav9": "Older key, kept for apps."}}, "'fav9'", "gone")
    fails({**good, "rows": {**good["rows"], "Free PSRAM": "tbd"}}, "'Free PSRAM'", "reason")
    fails({**good, "row": {}}, "unknown group")
    print("selftest ok")
    return 0


def main(argv):
    root = Path(__file__).resolve().parent.parent
    if argv[1:] == ["--selftest"]:
        return selftest()
    if argv[1:] == ["--list"]:
        app_js, set_keys, pages, allow = read(root)
        for kind, names in coverage(app_js, set_keys, pages).items():
            print(f"# {WHAT[kind]}s")
            for name, where in names.items():
                why = allow.get(kind, {}).get(name)
                print(f"{name}: " + (", ".join(where) if where else f"no page (allowlist: {why})" if why else "no page"))
        return 0
    if argv[1:]:
        print(__doc__)
        return 2
    found = check(root)
    for p in found:
        print(f"::error::{p}" if "GITHUB_ACTIONS" in os.environ else p)
    if found:
        print(f"{len(found)} problem(s). Where each kind of change's docs go: docs/wiki/README.md.")
        return 1
    print("Every device page row and /gameday/set key is named on a page or allowlisted with a reason.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
