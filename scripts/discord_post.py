#!/usr/bin/env python3
"""Write the Discord message for a merged pull request, a release or a beta.

  python3 scripts/discord_post.py merge event.json   # {"pull_request": GitHub's API answer for it}
  python3 scripts/discord_post.py release rel.json   # GitHub's API answer for one release
  python3 scripts/discord_post.py beta notes.json    # beta_notes.py's answer for one beta
  python3 scripts/discord_post.py --selftest

Prints the JSON body for a Discord webhook. discord.yml sends it, and
build.yml's announce-beta job for a beta. The body is
Discord's component layout, which needs ?with_components=true on the address.

A pull request's title and text can come from anyone, so they are only ever
read as data here, and allowed_mentions is empty: a post can't ping anybody.
"""

import json
import re
import sys
from datetime import datetime

# Discord allows 4000 characters of text in one message, title and all:
# https://docs.discord.com/developers/components/reference
TEXT = 4000 - 100  # room for emoji, which Discord counts as two
TITLE = 256
COMPONENTS_V2 = 1 << 15  # the message flag for the layout
SECTION, TEXT_DISPLAY, THUMBNAIL, SEPARATOR, CONTAINER = 9, 10, 11, 14, 17
# What one card shows of a pull request: a few lines, the rest is a click away.
SHORT = 350
BETA = 2000  # a beta can have a hundred changes; the first few and a link do
GOLD = 0xF2A900
PURPLE = 0x8957E5
BLUE = 0x3B82F6
REPO = "https://github.com/gameday-scoreboard/gameday-scoreboard"
UPDATE_DOCS = "https://docs.gameday-scoreboard.com/using/updates/#beta-versions"


def cut(text, limit):
    """text, ended at a word with "..." when it's over limit."""
    if len(text) <= limit:
        return text
    return text[: limit - 3].rsplit(" ", 1)[0].rstrip(" ,;:") + "..."


def first_paragraph(body):
    """The first paragraph of a pull request's text that isn't a heading or one of the template's comments.
    A list keeps a line for each item."""
    text = re.sub(r"<!--.*?(-->|\Z)", "", (body or "").replace("\r\n", "\n"), flags=re.S)
    for part in re.split(r"\n\s*\n", text):
        # "#12 broke this" is a sentence: a heading has a space after its marks.
        lines = [ln.strip() for ln in part.splitlines() if ln.strip() and not re.match(r"\s*#{1,6}(\s|$)", ln)]
        if lines:
            out = []
            for ln in lines:
                if out and not re.match(r"([-*+]|\d+\.) ", ln):
                    out[-1] += " " + ln
                else:
                    out.append(ln)
            return "\n".join(out)
    return ""


def plain(text):
    """text with Discord's markdown switched off. Not for the words of a link: Discord shows the backslashes there."""
    return re.sub(r"([\\\[\]*_~`|<])", r"\\\1", text)


def when(stamp, style):
    """GitHub's time as one Discord shows in each reader's own time zone."""
    return f"<t:{int(datetime.fromisoformat(stamp.replace('Z', '+00:00')).timestamp())}:{style}>"


def words(content):
    return {"type": TEXT_DISPLAY, "content": content}


def message(color, *parts):
    return {"flags": COMPONENTS_V2, "allowed_mentions": {"parse": []},
            "components": [{"type": CONTAINER, "accent_color": color, "components": list(parts)}]}


def merge(event):
    pr = event["pull_request"]
    lines = [f"### [#{pr['number']}]({pr['html_url']}) {plain(cut(pr['title'], TITLE))}"]
    text = cut(first_paragraph(pr.get("body")), SHORT)
    if text:
        lines.append(text)
    lines.append(f"-# Merged into {pr['base']['ref']} by {plain(pr['user']['login'])}, {when(pr['merged_at'], 'f')}")
    return message(PURPLE, {
        "type": SECTION,
        "components": [words("\n".join(lines))],
        "accessory": {"type": THUMBNAIL, "media": {"url": pr["user"]["avatar_url"]}},
    })


def notes(body, url, limit=TEXT):
    """The release notes, whole when they fit. Over the limit, each group keeps its first bullets, takes
    turns with the others for the room there is, and says how many more there are."""
    body = body.replace("\r\n", "\n").strip()
    if len(body) <= limit:
        return body
    lead, groups = [], []
    for ln in body.splitlines():
        if ln.startswith("#"):
            groups.append((ln, []))
        elif groups and ln.startswith("- "):
            groups[-1][1].append(ln)
        elif groups and groups[-1][1] and ln.strip():
            groups[-1][1][-1] += "\n" + ln
        elif not groups and ln.strip():
            lead.append(ln)
    end = f"[Read all the notes]({url})"

    def text(shown):
        parts = [" ".join(lead)] if lead else []
        for (head, bullets), n in zip(groups, shown):
            left = len(bullets) - n
            more = [f"- and {left} more"] if left else []
            parts.append("\n".join([head] + bullets[:n] + more))
        return "\n\n".join(parts + [end])

    shown = [0] * len(groups)
    if not groups or len(text(shown)) > limit:
        return cut(body, limit - len(end) - 2) + "\n\n" + end
    full = set()
    while len(full) < len(groups):
        for i, (_, bullets) in enumerate(groups):
            if i in full:
                continue
            shown[i] += 1
            if shown[i] > len(bullets) or len(text(shown)) > limit:
                shown[i] -= 1
                full.add(i)
    return text(shown)


def release(rel):
    url = rel["html_url"]
    head = f"## [Game Day Scoreboard {plain(rel['tag_name'])}]({url})\n-# {when(rel['published_at'], 'D')}"
    body = notes(rel.get("body") or "", url, TEXT - len(head))
    parts = [words(head)]
    if body:
        parts += [{"type": SEPARATOR}, words(body)]
    return message(GOLD, *parts)


def beta(doc):
    """One beta: who gets it, what the beta before didn't have, how to update and where the files are."""
    number = doc["version"].split("-")[0]
    parts = [words(f"## Game Day Scoreboard v{plain(number)} beta\n-# {plain(doc['version'])}"),
             words("For panels with **Follow beta** turned on. Everyone else stays on the latest release.")]
    links = words(f"[How to update]({UPDATE_DOCS}) · [Download the beta]({REPO}/releases/tag/beta-firmware)\n"
                  "-# A beta is a test build and can have bugs. Tell us what you find.")
    room = TEXT - sum(len(p["content"]) for p in parts + [links])
    text = " ".join(plain(n) for n in doc["new"])
    if doc["changes"]:
        text += "\n\n### New in this beta\n" + "\n".join(f"- {plain(c)}" for c in doc["changes"])
    text = notes(text, f"{REPO}/blob/beta/CHANGELOG.md", min(room, BETA))
    if text:
        parts += [{"type": SEPARATOR}, words(text)]
    return message(BLUE, *parts, {"type": SEPARATOR}, links)


def selftest():
    bad = 0

    def check(name, ok):
        nonlocal bad
        print(f"{'ok ' if ok else 'BAD'}  {name}")
        bad += not ok

    template = "<!-- PRs go into dev. -->\r\n\r\n## What and why\r\n\r\n<!-- Start with\nplain words. -->\r\n\r\nThe panel now\r\nsays hello.\r\n\r\n- a detail"
    pr = {"number": 7, "title": "Say hello", "html_url": "https://github.com/o/r/pull/7", "body": template,
          "user": {"login": "someone", "avatar_url": "https://a/1"}, "base": {"ref": "dev"},
          "merged_at": "2026-12-22T05:26:56Z"}

    def shown(event_pr):
        """The lines a merge card shows."""
        return merge({"pull_request": event_pr})["components"][0]["components"][0]["components"][0]["content"].split("\n")

    card = merge({"pull_request": pr})
    lines = shown(pr)
    check("a merge names and links the pull request", lines[0] == "### [#7](https://github.com/o/r/pull/7) Say hello")
    check("its text is the first paragraph under the template's heading", lines[1] == "The panel now says hello.")
    check("it says who, where to and when", lines[2] == "-# Merged into dev by someone, <t:1797917216:f>")
    check("nothing in a post can ping", card["allowed_mentions"] == {"parse": []})
    check("it is the new layout, which allows no old content or embeds",
          card["flags"] == 32768 and set(card) == {"flags", "allowed_mentions", "components"})
    for body in (None, "", "<!-- only a comment -->", "<!-- never closed\n\nhidden", "## Only a heading"):
        check(f"no text for {body!r}", len(shown({**pr, "body": body})) == 2)
    check("a link or bold in a title shows as typed",
          shown({**pr, "title": "Fix [x](y) *now* (#6)"})[0] == r"### [#7](https://github.com/o/r/pull/7) Fix \[x\](y) \*now\* (#6)")
    check("a paragraph can start with a number sign", shown({**pr, "body": "## Why\n\n#6 broke this."})[1] == "#6 broke this.")
    check("a list keeps its lines", shown({**pr, "body": "- one\n  and more\n- two"})[1:3] == ["- one and more", "- two"])
    long = shown({**pr, "title": "t " * 300, "body": "word " * 400})
    check("a long title is cut", len(long[0]) < 330 and long[0].endswith("..."))
    check("a long paragraph is cut at a word", len(long[1]) <= 350 and long[1].endswith("word..."))

    url = "https://github.com/o/r/releases/tag/v2026.12.1"
    small = "One line.\n\n### New\n\n- a\n- b"
    check("short notes stay whole", notes(small, url) == small)
    new = [f"- new {i} " + "n" * 150 for i in range(40)]
    fixes = [f"- fix {i} " + "f" * 150 for i in range(60)]
    big = notes("One line.\n\n### New\n\n" + "\n".join(new) + "\n\n### Fixes\n\n" + "\n".join(fixes), url)
    check("long notes fit Discord's limit", 3500 < len(big) <= 4000)
    check("they start with the summary line", big.startswith("One line.\n\n### New\n- new 0 "))
    n, f = big.count("- new "), big.count("- fix ")
    check("both groups get their share", n > 5 and abs(n - f) <= 1)
    check("each says how many are left", f"- and {40 - n} more" in big and f"- and {60 - f} more" in big)
    check("and links the whole notes", big.endswith(f"[Read all the notes]({url})"))
    check("no bullet is cut in half", all(ln in new + fixes for ln in big.splitlines() if ln.startswith(("- new", "- fix"))))
    check("one huge bullet still fits", len(notes("### New\n\n- " + "x " * 5000, url)) <= 4000)
    check("notes with no groups still fit", len(notes("x " * 5000, url)) <= 4000)
    rel = {"tag_name": "v2026.12.1", "html_url": url, "published_at": "2026-12-19T01:02:03Z",
           "body": "One line.\n\n### New\n\n" + "\n".join(new)}
    box = release(rel)["components"][0]["components"]
    check("a release is its title, a line and the notes", [p["type"] for p in box] == [10, 14, 10])
    check("all its text together fits", 3500 < sum(len(p.get("content", "")) for p in box) <= 4000)
    check("a release with no notes is only its title", len(release({**rel, "body": None})["components"][0]["components"]) == 1)

    doc = {"v": 1, "version": "2026.12.2-beta.4261", "new": ["See *two* games."], "changes": ["🏈 One", "⛳ Two"], "try": []}
    box = beta(doc)["components"][0]["components"]
    said = [p["content"] for p in box if p["type"] == TEXT_DISPLAY]
    check("a beta says it is one, with its version", said[0] == "## Game Day Scoreboard v2026.12.2 beta\n-# 2026.12.2-beta.4261")
    check("and who gets it", "**Follow beta**" in said[1])
    check("its changes are listed", said[2] == "See \\*two\\* games.\n\n### New in this beta\n- 🏈 One\n- ⛳ Two")
    check("it links how to update and the download", UPDATE_DOCS in said[3] and "/releases/tag/beta-firmware" in said[3])
    many = beta({**doc, "changes": [f"line {i} " + "x" * 200 for i in range(90)]})["components"][0]["components"]
    said = [p["content"] for p in many if p["type"] == TEXT_DISPLAY]
    check("a long beta is cut, with a link to the rest", len(said[2]) <= BETA and " more\n" in said[2] and "CHANGELOG.md" in said[2])
    check("and keeps both links", UPDATE_DOCS in said[3] and sum(map(len, said)) <= 4000)
    check("a beta with no summary starts with its changes",
          beta({**doc, "new": []})["components"][0]["components"][3]["content"].startswith("### New in this beta"))
    return 1 if bad else 0


WRITERS = {"merge": merge, "release": release, "beta": beta}


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    if len(sys.argv) != 3 or sys.argv[1] not in WRITERS:
        raise SystemExit(__doc__)
    with open(sys.argv[2], encoding="utf-8") as f:
        data = json.load(f)
    print(json.dumps(WRITERS[sys.argv[1]](data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
