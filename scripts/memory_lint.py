"""Patterns AGENTS.md's "Memory in C++" rules out, in components/ and firmware/.

NEVER are patterns the tree has none of: any use fails. FEWER are ones older
code still has: a PR may move them around but not raise the tree's total, so
there is no list of today's counts to keep (or to conflict on). A line that
needs one says why in a comment: `// memory-ok: <why>`.

  python3 scripts/memory_lint.py             NEVER, this tree; FEWER's counts
  python3 scripts/memory_lint.py origin/dev  both, against that ref
  python3 scripts/memory_lint.py --selftest
"""
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUFFIXES = (".h", ".hpp", ".cpp", ".yaml")
OK = re.compile(r"memory-ok:\s*\S.{3,}")
NEVER = {
    "nothrow": (re.compile(r"\bnew\s*\(\s*std::nothrow"), "aborts anyway with exceptions off; use psram_alloc or RAMAllocator and check for nullptr"),
    "node container": (re.compile(r"\bstd::(?:unordered_)?(?:multi)?(?:map|set)\s*<|\bstd::(?:deque|list|forward_list)\s*<"), "an allocation per entry (a deque takes 512 bytes for its first); use an array of structs and a loop"),
    "sprintf": (re.compile(r"(?<![\w])v?sprintf\s*\("), "no bound on what it writes; use snprintf"),
    "stream or regex": (re.compile(r"\bstd::(?:[io]?stringstream|regex)\b"), "heap and flash; use snprintf or a small parser"),
    "long delay": (re.compile(r"(?<![\w.])delay\s*\(\s*(?:[5-9]\d|\d{3,})\s*\)"), "holds the main loop for 50 ms or more; use set_timeout"),
    "NUL in the source": (re.compile("\x00"), "grep takes the file for binary and finds nothing in it; write '\\0'"),
}
FEWER = {
    "sscanf": (re.compile(r"\bv?sscanf\s*\("), "about 9 KB of flash while any is left; use strtol or parse_ints"),
    "std::to_string": (re.compile(r"\bstd::to_string\s*\("), "a string each call; snprintf into a buffer"),
    "std::vector": (re.compile(r"(?<!\w)std::vector\s*<"), "internal RAM that grows; use PsVector, StaticVector or FixedVector"),
}
COMMENT = re.compile(r'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\')|//[^\n]*|/\*.*?\*/', re.S)


def code(text, yaml):
    """text with comments and what is in quotes blanked, its lines kept."""
    if yaml:  # its quotes hold lambdas, so they stay
        return re.sub(r"(?m)^\s*#.*$|//[^\n]*", "", text)
    return COMMENT.sub(lambda m: (m.group(1)[0] + ("\x00" if "\x00" in m.group(1) else "") + m.group(1)[0]) if m.group(1)
                       else "\n" * m.group(0).count("\n"), text)


def hits(files):
    """[(rule, "file:line")] over {path: text}."""
    out = []
    for path, text in sorted(files.items()):
        body, raw = code(text, path.endswith(".yaml")), text.split("\n")
        for name, (pattern, _) in {**NEVER, **FEWER}.items():
            for m in pattern.finditer(body):
                n = body.count("\n", 0, m.start())
                if not any(OK.search(ln) for ln in raw[max(0, n - 1):n + 1]):
                    out.append((name, f"{path}:{n + 1}"))
    return out


def problems(now, was=None):
    found, out = hits(now), []
    out += [f"{at}: {name}: {NEVER[name][1]}" for name, at in found if name in NEVER]
    if was is not None:
        new, old = Counter(n for n, _ in found), Counter(n for n, _ in hits(was))
        for name in FEWER:
            if new[name] > old[name]:
                # Per file, so the message names where they were added.
                a = Counter(at.rsplit(":", 1)[0] for n, at in found if n == name)
                b = Counter(at.rsplit(":", 1)[0] for n, at in hits(was) if n == name)
                where = ", ".join(f"{f} +{a[f] - b[f]}" for f in sorted(a) if a[f] > b[f])
                out.append(f"{name}: {old[name]} before, {new[name]} now ({where}): {FEWER[name][1]}")
    return out


def tree():
    return {p.relative_to(ROOT).as_posix(): p.read_text(encoding="utf-8")
            for top in ("components", "firmware") for p in (ROOT / top).rglob("*")
            if p.suffix in SUFFIXES and p.is_file() and ".esphome" not in p.parts}


def ref(r):
    def git(*a):
        return subprocess.run(["git", *a], cwd=ROOT, check=True, capture_output=True).stdout.decode("utf-8")
    return {p: git("show", f"{r}:{p}") for p in git("ls-tree", "-r", "--name-only", r, "components", "firmware").split("\n")
            if p.endswith(SUFFIXES)}


H, Y = "components/a/a.h", "firmware/a.yaml"
SELFTEST = {
    "clean": ({H: "PsVector<int> v;\n"}, None, 0),
    "nothrow": ({H: "auto *p = new (std::nothrow) T;\n"}, None, 1),
    "map": ({H: "std::map<int, int> m;\n"}, None, 1),
    "map in a comment": ({H: "// not a std::map<int, int>\n/* std::set<int> */\n"}, None, 0),
    "deque in a lambda": ({Y: "- lambda: 'static std::deque<int> q;'\n"}, None, 1),
    "yaml comment": ({Y: "  # std::deque<int>\n"}, None, 0),
    "snprintf": ({H: "snprintf(b, sizeof(b), x);\n"}, None, 0),
    "sprintf": ({H: "sprintf(b, x);\n"}, None, 1),
    "a word in a string": ({H: 'log("sprintf(");\n'}, None, 0),
    "short delay": ({H: "delay(2);\n"}, None, 0),
    "long delay": ({H: "delay(50);\n"}, None, 1),
    "a script's delay": ({Y: "- delay: 100ms\n"}, None, 0),
    "allowed, with a reason": ({H: "// memory-ok: the driver needs one\nstd::map<int, int> m;\n"}, None, 0),
    "allowed, no reason": ({H: "// memory-ok:\nstd::map<int, int> m;\n"}, None, 1),
    "NUL": ({H: "if (c == '\x00')\n"}, None, 1),
    "old vector, no base": ({H: "std::vector<int> v;\n"}, None, 0),
    "same vectors": ({H: "std::vector<int> v;\n"}, {H: "std::vector<int> w;\n"}, 0),
    "one more": ({H: "std::vector<int> v, x;\nstd::vector<int> w;\n"}, {H: "std::vector<int> v;\n"}, 1),
    "moved to another file": ({"components/a/b.h": "std::vector<int> v;\n"}, {H: "std::vector<int> v;\n"}, 0),
}


def selftest():
    bad = 0
    for name, (now, was, want) in SELFTEST.items():
        got = len(problems(now, was))
        print(f"{'ok ' if got == want else 'BAD'}  {name}: {got}, want {want}")
        bad += got != want
    return 1 if bad else 0


def main(argv):
    if argv == ["--selftest"]:
        return selftest()
    now = tree()
    found = problems(now, ref(argv[0]) if argv else None)
    print("\n".join(found + [f"{n}: {c}" for n, c in sorted(Counter(n for n, _ in hits(now)).items())]))
    return 1 if found or not now else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
