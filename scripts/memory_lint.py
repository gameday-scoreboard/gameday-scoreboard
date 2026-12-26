#!/usr/bin/env python3
"""Patterns AGENTS.md's "Memory in C++" rules out, in components/ and firmware/.
In tests/, which never runs on a panel, only the NUL byte counts.

The "memory" rule of scripts/pr_check.py runs this on a pull request's merge
and on its base. NEVER are patterns the tree has none of: any use fails.
FEWER are ones older code still has: a PR may move them but not raise the
tree's total, so there is no file of today's counts for two PRs to conflict
on. A line that needs one says why at its end, or in a comment by itself on
the line above: `// memory-ok: <why>`.

It reads text, not C++. It can't tell code that runs over and over from
setup, or a list that grows from one that doesn't: those stay with review.

  python3 scripts/pr_check.py memory         this branch's merge into origin/dev
  python3 scripts/memory_lint.py --selftest
"""
import re
import sys
from collections import Counter

FOLDERS = ("components", "firmware", "tests")
SUFFIXES = (".h", ".hpp", ".c", ".cpp", ".yaml")
OK = re.compile(r"(?://|#).*\bmemory-ok:\s*[^\s<].{3,}")
COMMENT_LINE = re.compile(r"\s*(?://|#)")
NUL = "a NUL byte in the source"
NEVER = {
    "new (std::nothrow)": (re.compile(r"\bnew\s*\(\s*std::nothrow"),
                           "it aborts anyway with exceptions off. Use psram_alloc, or RAMAllocator and check for nullptr"),
    "a map, set, deque or list": (re.compile(r"\bstd::(?:(?:unordered_)?(?:multi)?(?:map|set)|deque|list|forward_list)\s*<"),
                                  "it allocates again and again as it fills. Use an array of structs and a loop"),
    "sprintf": (re.compile(r"\bv?sprintf\s*\("), "nothing bounds what it writes. Use snprintf"),
    "a string stream or regex": (re.compile(r"\bstd::(?:basic_)?(?:[io]?stringstream|regex)\b"),
                                 "it costs heap and flash. Use snprintf or a small parser"),
    "a delay() of 50 ms or more": (re.compile(r"(?<![\w.])delay\s*\(\s*(?:[5-9]\d|[1-9]\d{2,})[uUlL]*\s*\)"),
                                   "it stops the main loop, and the panel with it. Use set_timeout"),
    NUL: (re.compile("\0"), "grep takes the file for a binary and skips it. Write '\\0'"),
}
FEWER = {
    "sscanf": (re.compile(r"\bv?sscanf\s*\("), "use strtol, so the build can drop scanf once the last one is gone"),
}
RULES = {**NEVER, **FEWER}
# A string or a character, or a comment. A quote between digits (1'000) is neither.
QUOTED_OR_COMMENT = re.compile(r'("(?:\\.|[^"\\\n])*"|(?<![0-9a-fA-F])\'(?:\\.|[^\'\\\n])+\')|//[^\n]*|/\*.*?\*/', re.S)
YAML_COMMENT = re.compile(r"^[ \t]*#.*$|//.*$", re.M)


def code(text, yaml):
    """text without its comments and what is in quotes, its lines kept."""
    def blank(m):
        # A NUL counts wherever it is, a quoted one most of all.
        return " " + "".join(c for c in m.group(0) if c in "\n\0")
    # YAML's quotes hold lambdas, so they stay.
    return (YAML_COMMENT if yaml else QUOTED_OR_COMMENT).sub(blank, text)


def excused(raw, n):
    """Whether line n (from 0) has its reason, on it or in a comment above."""
    return bool(OK.search(raw[n]) or (n and COMMENT_LINE.match(raw[n - 1]) and OK.search(raw[n - 1])))


def hits(files):
    """[(rule, path, line)] over {path: text}."""
    out = []
    for path, text in sorted(files.items()):
        body, raw = code(text, path.endswith(".yaml")), text.split("\n")
        for name, (pattern, _) in RULES.items():
            if path.startswith("tests/") and name != NUL:
                continue
            for m in pattern.finditer(body):
                n = body.count("\n", 0, m.start())
                if not excused(raw, n):
                    out.append((name, path, n + 1))
    return out


def problems(now, was):
    """What the files in now break, one message each; was is the same files
    before the change."""
    new, old = hits(now), hits(was)
    out = [f"{path}:{line}: {name}: {NEVER[name][1]}." for name, path, line in new if name in NEVER]
    for name in FEWER:
        a, b = (Counter(path for n, path, _ in found if n == name) for found in (new, old))
        before, after = sum(b.values()), sum(a.values())
        if after > before:
            where = ", ".join(f"{path} +{a[path] - b[path]}" for path in sorted(a) if a[path] > b[path])
            out.append(f"{name}: {before} before, {after} now ({where}): {FEWER[name][1]}.")
    return out


H, Y = "components/a/a.h", "firmware/a.yaml"
ONE = {H: 'sscanf(s, "%d", &n);\n'}
# what: (the files now, the files before, how many problems)
SELFTEST = {
    "clean": ({H: "PsVector<int> v;\n"}, {}, 0),
    "nothrow": ({H: "auto *p = new (std::nothrow) T;\n"}, {}, 1),
    "map": ({H: "std::map<int, int> m;\n"}, {}, 1),
    "map that was there before": ({H: "std::map<int, int> m;\n"}, {H: "std::map<int, int> m;\n"}, 1),
    "unordered_multiset, deque, list": (
        {H: "std::unordered_multiset<int> a;\nstd::deque<int> b;\nstd::list<int> c;\n"}, {}, 3),
    "map in a comment": ({H: "// not a std::map<int, int>\n/* std::set<int>\n */\n"}, {}, 0),
    "map after a digit separator": ({H: "int n = 1'000;\nstd::map<int, int> m;\nint k = 2'000;\n"}, {}, 1),
    "deque in a lambda": ({Y: "- lambda: 'static std::deque<int> q;'\n"}, {}, 1),
    "yaml comment": ({Y: "  # std::deque<int>\n"}, {}, 0),
    "snprintf": ({H: "snprintf(b, sizeof(b), x);\n"}, {}, 0),
    "sprintf": ({H: "sprintf(b, x);\nstd::vsprintf(b, x, args);\n"}, {}, 2),
    "a word in a string": ({H: 'log("sprintf(");\n'}, {}, 0),
    "string stream": ({H: "std::ostringstream s;\n"}, {}, 1),
    "short delay": ({H: "delay(2);\nvTaskDelay(100);\n"}, {}, 0),
    "long delay": ({H: "delay(50);\nesphome::delay(1000UL);\n"}, {}, 2),
    "a script's delay": ({Y: "- delay: 100ms\n"}, {}, 0),
    "allowed, with a reason": ({H: "// memory-ok: the driver needs one\nstd::map<int, int> m;\n"}, {}, 0),
    "allowed, no reason": ({H: "// memory-ok:\nstd::map<int, int> m;\n"}, {}, 1),
    "allowed, the reason left as <why>": ({H: "std::map<int, int> m;  // memory-ok: <why>\n"}, {}, 1),
    "a reason at the end of the line above": (
        {H: "std::map<int, int> m;  // memory-ok: the driver needs one\nstd::map<int, int> n;\n"}, {}, 1),
    "allowed in a lambda": ({Y: "  # memory-ok: the driver needs one\n  static std::map<int, int> m;\n"}, {}, 0),
    "NUL in quotes": ({H: "if (c == '\0')\n"}, {}, 1),
    "NUL in a comment": ({H: "// a \0\n"}, {}, 1),
    "NUL in a yaml comment": ({Y: "  # a \0\n"}, {}, 1),
    "NUL in a test": ({"tests/a.cpp": "char c = '\0';\n"}, {}, 1),
    "map in a test": ({"tests/a.cpp": "std::map<int, int> m;\n"}, {}, 0),
    "NUL written out": ({H: "if (c == '\\0')\n"}, {}, 0),
    "as many sscanf": (ONE, ONE, 0),
    "one more sscanf": ({H: ONE[H] * 2}, ONE, 1),
    "one more sscanf, with a reason": ({H: ONE[H] + "// memory-ok: a vendor format\n" + ONE[H]}, ONE, 0),
    "one fewer sscanf": ({}, ONE, 0),
    "sscanf moved to another file": ({"components/a/b.h": ONE[H]}, ONE, 0),
}


def selftest():
    bad = 0
    for name, (now, was, want) in SELFTEST.items():
        got = len(problems(now, was))
        print(f"{'ok ' if got == want else 'BAD'}  {name}: {got}, want {want}")
        bad += got != want
    line = problems({H: "\n/* two\nlines */\nstd::map<int, int> m;\n"}, {})[0]
    if not line.startswith(f"{H}:4: "):
        print(f"BAD  the message names the line: {line}")
        bad += 1
    return 1 if bad else 0


if __name__ == "__main__":
    if sys.argv[1:] != ["--selftest"]:
        sys.exit(__doc__)
    sys.exit(selftest())
