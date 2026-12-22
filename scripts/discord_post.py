#!/usr/bin/env python3
"""Write the Discord message for a merged pull request or a release.

  python3 scripts/discord_post.py merge event.json   # GitHub's pull_request event
  python3 scripts/discord_post.py release rel.json   # GitHub's API answer for one release
  python3 scripts/discord_post.py --selftest

Prints the JSON body for a Discord webhook. discord.yml sends it.

A pull request's title and text can come from anyone, so they are only ever
read as data here, and allowed_mentions is empty: a post can't ping anybody.
"""

import json
import re
import sys

# Discord's own limits: https://docs.discord.com/developers/resources/message
TITLE = 256
TEXT = 4096 - 96  # room for emoji, which Discord counts as two
# What one card shows of a pull request: a few lines, the rest is a click away.
SHORT = 350
GOLD = 0xF2A900
PURPLE = 0x8957E5


def cut(text, limit):
    """text, ended at a word with "..." when it's over limit."""
    if len(text) <= limit:
        return text
    return text[: limit - 3].rsplit(" ", 1)[0].rstrip(" ,;:") + "..."


def first_paragraph(body):
    """The first paragraph of a pull request's text that isn't a heading or one of the template's comments."""
    text = re.sub(r"<!--.*?(-->|\Z)", "", (body or "").replace("\r\n", "\n"), flags=re.S)
    for part in re.split(r"\n\s*\n", text):
        lines = [ln.strip() for ln in part.splitlines() if ln.strip() and not ln.lstrip().startswith("#")]
        if lines:
            return " ".join(lines)
    return ""


def message(embed):
    return {"embeds": [embed], "allowed_mentions": {"parse": []}}


def merge(event):
    pr = event["pull_request"]
    embed = {
        "title": cut(f"#{pr['number']} {pr['title']}", TITLE),
        "url": pr["html_url"],
        "description": cut(first_paragraph(pr.get("body")), SHORT),
        "color": PURPLE,
        "author": {"name": f"Merged into {pr['base']['ref']}, by {pr['user']['login']}",
                   "icon_url": pr["user"]["avatar_url"]},
        "timestamp": pr["merged_at"],
    }
    if not embed["description"]:
        del embed["description"]
    return message(embed)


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
    return message({
        "title": cut(f"Game Day Scoreboard {rel['tag_name']}", TITLE),
        "url": rel["html_url"],
        "description": notes(rel.get("body") or "", rel["html_url"]),
        "color": GOLD,
        "timestamp": rel["published_at"],
    })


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
    card = merge({"pull_request": pr})
    embed = card["embeds"][0]
    check("a merge names the pull request", embed["title"] == "#7 Say hello")
    check("its text is the first paragraph under the template's heading", embed["description"] == "The panel now says hello.")
    check("it says who and where to", embed["author"]["name"] == "Merged into dev, by someone")
    check("nothing in a post can ping", card["allowed_mentions"] == {"parse": []})
    for body in (None, "", "<!-- only a comment -->", "<!-- never closed\n\nhidden", "## Only a heading"):
        got = merge({"pull_request": {**pr, "body": body}})["embeds"][0]
        check(f"no text for {body!r}", "description" not in got)
    long = merge({"pull_request": {**pr, "title": "t " * 300, "body": "word " * 400}})["embeds"][0]
    check("a long title fits", len(long["title"]) <= 256 and long["title"].endswith("..."))
    check("a long paragraph is cut at a word", len(long["description"]) <= 350 and long["description"].endswith("word..."))

    url = "https://github.com/o/r/releases/tag/v2026.12.1"
    small = "One line.\n\n### New\n\n- a\n- b"
    check("short notes stay whole", notes(small, url) == small)
    new = [f"- new {i} " + "n" * 150 for i in range(40)]
    fixes = [f"- fix {i} " + "f" * 150 for i in range(60)]
    big = notes("One line.\n\n### New\n\n" + "\n".join(new) + "\n\n### Fixes\n\n" + "\n".join(fixes), url)
    check("long notes fit Discord's limit", 3500 < len(big) <= 4096)
    check("they start with the summary line", big.startswith("One line.\n\n### New\n- new 0 "))
    n, f = big.count("- new "), big.count("- fix ")
    check("both groups get their share", n > 5 and abs(n - f) <= 1)
    check("each says how many are left", f"- and {40 - n} more" in big and f"- and {60 - f} more" in big)
    check("and links the whole notes", big.endswith(f"[Read all the notes]({url})"))
    check("no bullet is cut in half", all(ln in new + fixes for ln in big.splitlines() if ln.startswith(("- new", "- fix"))))
    check("one huge bullet still fits", len(notes("### New\n\n- " + "x " * 5000, url)) <= 4096)
    check("notes with no groups still fit", len(notes("x " * 5000, url)) <= 4096)
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    if len(sys.argv) != 3 or sys.argv[1] not in ("merge", "release"):
        raise SystemExit(__doc__)
    with open(sys.argv[2], encoding="utf-8") as f:
        data = json.load(f)
    print(json.dumps((merge if sys.argv[1] == "merge" else release)(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
