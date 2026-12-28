#!/usr/bin/env python3
"""Every link inside our own sites lands on something.

The docs build passes with a link to a page or a heading that isn't there, so
an owner is the first to find it. This reads the built docs and fails for:

  - a link, picture or file in the docs that isn't in the build, and a #heading
    that isn't on the page it names
  - the same between the docs and the install site (docs/site), both ways
  - a docs address in the firmware, the device page, the README or
    CONTRIBUTING.md that the build lacks
  - an address in docs/wiki/linked-from-outside.txt: pages the phone apps, the
    app site or printed papers send people to. A page that moves keeps its old
    address with a redirect in docs/wiki/astro.config.mjs.

It opens nothing on the internet, so another site being down never fails it,
and it doesn't check links to other sites.

  npm run build                             in docs/wiki, first
  python3 scripts/docs_links.py             check this checkout's build
  python3 scripts/docs_links.py --selftest

CI's "Build docs" job runs it after the build.
"""

import os
import re
import sys
import tempfile
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urljoin, urlsplit

DOCS = "docs.gameday-scoreboard.com"
INSTALL = "install.gameday-scoreboard.com"
BUILD = {DOCS: "docs/wiki/dist", INSTALL: "docs/site"}
OUTSIDE = "docs/wiki/linked-from-outside.txt"
# Files that send people to the docs. The device page's bundles are built from
# app.js, so they aren't read twice.
MENTIONS = ["README.md", "CONTRIBUTING.md", "firmware/**/*.yaml", "firmware/web/app.js", "firmware/web/panels.js",
            "components/**/*.h", "components/**/*.cpp"]
MENTION = re.compile(r"https?://" + re.escape(DOCS) + r"[A-Za-z0-9/#._~%?&=-]*")
# On the install site but put there by a release, not kept in docs/site.
RELEASED = ("/firmware/",)
# The install site's changelog gets a card for each release when the site is
# deployed (scripts/release_notes.py --page), named by its version.
CHANGELOG = "/changelog/"


class Page(HTMLParser):
    def __init__(self, text):
        super().__init__(convert_charrefs=True)
        self.links, self.ids = [], set()
        self.redirect = None
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if a.get("id"):
            self.ids.add(a["id"])
        if tag == "a" and a.get("name"):
            self.ids.add(a["name"])
        # A page's own canonical address isn't a link anyone follows.
        if a.get("href") and not (tag == "link" and a.get("rel") == "canonical"):
            self.links.append(a["href"])
        for picture in ("src", "poster"):
            if a.get(picture):
                self.links.append(a[picture])
        if tag == "meta" and (a.get("http-equiv") or "").lower() == "refresh":
            self.redirect = (a.get("content") or "").partition("url=")[2]


class Sites:
    def __init__(self, root):
        self.root = Path(root)
        self.pages = {}

    def page(self, file):
        if file not in self.pages:
            self.pages[file] = Page(file.read_text(encoding="utf-8"))
        return self.pages[file]

    def wrong(self, url):
        """Why an address on one of our sites is wrong, or None."""
        u = urlsplit(url)
        if u.hostname not in BUILD or (u.hostname == INSTALL and u.path.startswith(RELEASED)):
            return None
        file = self.root / BUILD[u.hostname] / unquote(u.path).lstrip("/")
        if file.is_dir():
            file = file / "index.html"
        if not file.is_file():
            return "there is no such page or file"
        name = unquote(u.fragment)
        if not name or file.suffix != ".html":
            return None
        page = self.page(file)
        if page.redirect:
            # A browser follows it to the redirect's own #heading, not this
            # one. That address is a link on the page, so it's checked there.
            return None if "#" in page.redirect else f"the redirect there goes to a page without naming a heading, so #{name} is lost"
        if name in page.ids or (u.hostname == INSTALL and u.path == CHANGELOG and name in self.releases()):
            return None
        return f"the page has no heading #{name}"

    def releases(self):
        log = self.root / "CHANGELOG.md"
        return set(re.findall(r"^## (v\S+)", log.read_text(encoding="utf-8"), re.M)) if log.is_file() else set()


def outside(text):
    """(line number, address) for each address in linked-from-outside.txt."""
    for n, line in enumerate(text.splitlines(), 1):
        line = line.split(" # ")[0].strip()
        if line and not line.startswith("#"):
            yield n, line


def check(root):
    """(links read, problems)."""
    root = Path(root)
    if not (root / BUILD[DOCS] / "index.html").is_file():
        return 0, [f"{BUILD[DOCS]} has no built site. Run `npm run build` in docs/wiki first."]
    sites, seen, out = Sites(root), 0, []

    def look(where, url, shown=None):
        nonlocal seen
        if urlsplit(url).hostname not in BUILD:
            return
        seen += 1
        why = sites.wrong(url)
        if why:
            out.append(f"{where} links to {shown or url}, and {why}.")

    for host, folder in BUILD.items():
        base = root / folder
        for file in sorted(base.rglob("*.html")):
            at = "/" + file.relative_to(base).as_posix().removesuffix("index.html")
            for link in sites.page(file).links:
                look(host + at, urljoin(f"https://{host}{at}", link), link)
    for pattern in MENTIONS:
        for file in sorted(root.glob(pattern)):
            for m in MENTION.finditer(file.read_text(encoding="utf-8", errors="replace")):
                look(file.relative_to(root).as_posix(), m.group(0).rstrip("."))
    for n, url in outside((root / OUTSIDE).read_text(encoding="utf-8")):
        if urlsplit(url).hostname != DOCS:
            out.append(f"{OUTSIDE}:{n} isn't an address on {DOCS}: {url}")
        else:
            look(f"{OUTSIDE}:{n}", url)
    return seen, list(dict.fromkeys(out))


def selftest():
    good = {
        "docs/wiki/dist/index.html": '<a href="/using/wifi/#two-networks">x</a><a href="#top">x</a><p id="top">'
                                     '<img src="/pic.png"><a href="https://example.com/gone">x</a>',
        "docs/wiki/dist/404.html": '<link rel="canonical" href="https://docs.gameday-scoreboard.com/404/">',
        "docs/wiki/dist/using/wifi/index.html": '<h2 id="two-networks">x</h2><a href="../../">up</a>'
                                                '<a href="https://install.gameday-scoreboard.com/diy/#power">x</a>'
                                                '<a href="https://install.gameday-scoreboard.com/firmware/a.bin">x</a>',
        "docs/wiki/dist/pic.png": "",
        "docs/site/diy/index.html": '<h2 id="power">x</h2><a href="https://docs.gameday-scoreboard.com/using/wifi/">x</a>',
        "README.md": "See https://docs.gameday-scoreboard.com/using/wifi/.",
        OUTSIDE: "# the apps\nhttps://docs.gameday-scoreboard.com/using/wifi/#two-networks # both apps\n",
    }

    def run(**change):
        with tempfile.TemporaryDirectory() as d:
            for name, text in {**good, **change.get("files", {})}.items():
                if text is None:
                    continue
                f = Path(d) / name
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_text(text, encoding="utf-8")
            return check(d)

    # By hand: 4 on the docs' front page (3 of ours), 3 on Wi-Fi, 1 on the
    # install site, 1 in the README, 1 outside.
    assert run() == (9, []), run()

    def fails(files, *words):
        got = run(files=files)[1]
        assert len(got) == 1 and all(w in got[0] for w in words), (words, got)

    fails({"docs/wiki/dist/help/index.html": '<a href="/using/wi-fi/">x</a>'}, "/help/", "no such page")
    fails({"docs/wiki/dist/help/index.html": '<a href="/using/wifi/#three">x</a>'}, "no heading #three")
    fails({"docs/wiki/dist/help/index.html": '<a href="#here">x</a>'}, "no heading #here")
    fails({"docs/wiki/dist/pic.png": None}, "/pic.png", "no such page or file")
    fails({"docs/site/diy/index.html": '<h2 id="supply">x</h2>'}, "no heading #power")
    fails({"docs/site/index.html": '<a href="https://docs.gameday-scoreboard.com/gone/">x</a>'}, INSTALL, "/gone/")
    fails({"firmware/web/app.js": "`https://docs.gameday-scoreboard.com/remote/`"}, "firmware/web/app.js", "/remote/")
    fails({"README.md": "https://docs.gameday-scoreboard.com/using/wifi/?from=panel#nope"}, "README.md", "no heading #nope")
    fails({"docs/site/index.html": '<video poster="media/gone.jpg">'}, "media/gone.jpg", "no such page or file")
    release = '<a href="https://install.gameday-scoreboard.com/changelog/#v2026.12.2">x</a>'
    log = {"docs/site/changelog/index.html": "<!-- RELEASES -->", "docs/wiki/dist/help/index.html": release}
    assert run(files={**log, "CHANGELOG.md": "## Unreleased\n\n## v2026.12.2\n"})[1] == []
    fails({**log, "CHANGELOG.md": "## Unreleased\n\n## v2026.12.1\n"}, "no heading #v2026.12.2")
    # Wi-Fi moved: the old address keeps working only when the redirect names
    # the heading.
    def moved(to):
        return {"docs/wiki/dist/using/wifi/index.html": f'<meta http-equiv="refresh" content="0;url={to}"><a href="{to}">x</a>',
                "docs/wiki/dist/index.html": "", "docs/wiki/dist/network/index.html": '<h2 id="two-networks">x</h2>'}
    assert run(files=moved("/network/#two-networks"))[1] == []
    fails(moved("/network/"), f"{OUTSIDE}:2", "#two-networks is lost")
    fails(moved("/network/#gone"), "no heading #gone")
    fails({OUTSIDE: "https://docs.gameday-scoreboard.com/fcc\n"}, f"{OUTSIDE}:1", "/fcc")
    fails({OUTSIDE: "/fcc/\n"}, f"{OUTSIDE}:1", "isn't an address")
    fails({"docs/wiki/dist/index.html": None}, "npm run build")
    print("selftest ok")
    return 0


def main(argv):
    if argv[1:] == ["--selftest"]:
        return selftest()
    if argv[1:]:
        print(__doc__)
        return 2
    seen, found = check(Path(__file__).resolve().parent.parent)
    for p in found:
        print(f"::error::{p}" if "GITHUB_ACTIONS" in os.environ else p)
    if found:
        print(f"{len(found)} problem(s). A page that moved keeps its old address with a redirect in "
              "docs/wiki/astro.config.mjs.")
        return 1
    print(f"All {seen} links between the docs, the install site and the panel land on something.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
