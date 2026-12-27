#!/usr/bin/env python3
"""Keeps the saved ESPN documents in tests/fixtures/ to the fields the panel reads.

The panel reads every ESPN document through an ArduinoJson filter, so the
fields it reads are the union of those filters. tests/fixtures/espn_fields.json
holds that union, learned from the parsers themselves. A recorded document is
trimmed to it before it is committed: the scores, clocks, names and plays the
parsers use stay, and ESPN's own writing (headlines, recaps, articles), the
betting lines and the links to photos and videos go.

  python3 scripts/espn_fixture_trim.py learn            rebuild espn_fields.json from the parsers
  python3 scripts/espn_fixture_trim.py trim <file>...   trim recorded documents in place
  python3 scripts/espn_fixture_trim.py check            fail if a fixture holds a field no filter reads
  python3 scripts/espn_fixture_trim.py --selftest

`learn` builds the host tests and the heap figures against a copy of
ArduinoJson that logs each filter the parsers build, runs them, and merges the
filters. Run it after a parser starts reading a new field, then `trim` the
fixture that carries it. `check` runs in `make -C tests`.

Trimming keeps what the filters keep, so a parse of the trimmed document gives
the same result as a parse of the recording. A value a filter asks for with an
object or a list where ESPN sent a single value is kept as null, as
ArduinoJson does. Numbers are written as recorded, duplicate keys stay in
their order (ESPN's NHL event has two `status` objects, and the parser reads
the last), and a `.gz` or `.jsonl.z` file is unpacked, trimmed and packed again.
"""
import gzip
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FIXTURES = REPO / "tests" / "fixtures"
FIELDS = FIXTURES / "espn_fields.json"
# The documents recorded from ESPN. Two are already reduced to shapes of their
# own, not ESPN's, so they aren't checked against the filters: plays_* (one
# list per play) and golf_rsm_2026.json (a course's pars, the cut, rounds to par).
ESPN_GLOBS = ("day_*.json", "event_*.json", "scoreboard_*.json", "scoreboard_*.json.gz",
              "schedule_*.json", "team_*.json", "summary_*.json", "rankings_*.json",
              "news_*.json", "golf_*.json", "espn_*.json.gz", "f1/*.json", "f1/*.jsonl.z")


# ---- documents with their numbers and duplicate keys as recorded ----------------

class Num(str):
    """A number as the recording wrote it."""


class Obj(list):
    """An object's (key, value) pairs in order, duplicates included."""


def loads(text):
    return json.loads(text, object_pairs_hook=Obj, parse_int=Num, parse_float=Num, parse_constant=Num)


def dumps(v, indent=None, level=0):
    if isinstance(v, Num):
        return str(v)
    if isinstance(v, Obj):
        items = [json.dumps(k, ensure_ascii=False) + ":" + ("" if indent is None else " ") +
                 dumps(x, indent, level + 1) for k, x in v]
        return _wrap("{", items, "}", indent, level)
    if isinstance(v, list):
        return _wrap("[", [dumps(x, indent, level + 1) for x in v], "]", indent, level)
    return json.dumps(v, ensure_ascii=False)


def _wrap(open_, items, close, indent, level):
    if not items:
        return open_ + close
    if indent is None:
        return open_ + ",".join(items) + close
    pad = "\n" + " " * (indent * (level + 1))
    return open_ + pad + ("," + pad).join(items) + "\n" + " " * (indent * level) + close


# ---- filters ------------------------------------------------------------------

def allows(f):
    """ArduinoJson's Filter::allow(): anything but null, false and 0."""
    return f is not None and f is not False and f != 0


def merge(a, b):
    """The union of two filters: whatever either one keeps."""
    if not allows(a):
        return b if allows(b) else None
    if not allows(b):
        return a
    if a is True or b is True:
        return True
    if isinstance(a, dict) and isinstance(b, dict):
        out = dict(a)
        for k, v in b.items():
            out[k] = merge(out.get(k), v)
        return out
    if isinstance(a, list) and isinstance(b, list):
        return [merge(a[0] if a else None, b[0] if b else None)]
    raise ValueError(f"one filter wants an object where another wants a list: {a!r} / {b!r}")


def member_filter(f, key):
    # Filter::operator[]: the key's own filter, else the "*" one. The union of
    # several filters can hold both, so a member gets both.
    return merge(f.get(key), f.get("*"))


def trim(v, f):
    """What a parse through filter f keeps of value v, as a document again."""
    if f is True:
        return v
    if isinstance(v, Obj):
        if not isinstance(f, dict):
            return None
        out = Obj()
        for k, x in v:
            child = member_filter(f, k)
            if allows(child):
                out.append((k, trim(x, child)))
        return out
    if isinstance(v, list):
        if not isinstance(f, list):
            return None
        element = f[0] if f else None
        return [trim(x, element) for x in v] if allows(element) else []
    return None  # a single value where the filter wants an object or a list


# ---- files --------------------------------------------------------------------

def read_doc(path):
    """(kind, documents, header) for a fixture: plain JSON, gzip, or a zlib tape of JSON lines."""
    raw = path.read_bytes()
    if path.name.endswith(".gz"):
        return "gz", [raw_text(gzip.decompress(raw))], raw
    if path.name.endswith(".jsonl.z"):
        return "tape", raw_text(zlib.decompress(raw)).split("\n"), raw
    return "json", [raw_text(raw)], raw


def raw_text(b):
    return b.decode("utf-8")


def trim_text(text, fields):
    """The trimmed text of one JSON document, laid out like the original."""
    doc = loads(text)
    out = trim(doc, fields)
    lines = text.strip().count("\n")
    body = dumps(out, indent=1 if lines > 0 else None)
    return body + ("\n" if text.endswith("\n") else "")


def trim_tape_line(line, fields):
    # {"t": seconds, "k": kind, "id": athlete, "d": the document}: only "d" is ESPN's.
    if not line.strip():
        return line
    row = loads(line)
    row = Obj((k, trim(v, fields) if k == "d" else v) for k, v in row)
    return dumps(row)


def gz_name(raw):
    """The file name in a gzip header (FNAME), or None."""
    if len(raw) > 10 and raw[3] & 0x08:
        at = 10
        if raw[3] & 0x04:
            at += 2 + raw[10] + 256 * raw[11]
        end = raw.index(b"\0", at)
        return raw[at:end].decode("latin-1")
    return None


def trimmed_bytes(path, fields):
    kind, docs, raw = read_doc(path)
    if kind == "json":
        return trim_text(docs[0], fields).encode("utf-8")
    if kind == "gz":
        text = trim_text(docs[0], fields).encode("utf-8")
        buf = io.BytesIO()
        with gzip.GzipFile(filename=gz_name(raw) or "", mode="wb", fileobj=buf, mtime=0) as g:
            g.write(text)
        return buf.getvalue()
    lines = [trim_tape_line(line, fields) for line in docs]
    return zlib.compress("\n".join(lines).encode("utf-8"), 9)


def is_trimmed(path, fields):
    kind, docs, _ = read_doc(path)
    if kind == "tape":
        return all(not line.strip() or loads(line) == loads(trim_tape_line(line, fields)) for line in docs)
    doc = loads(docs[0])
    return doc == trim(doc, fields)


OWN_SHAPE = {"golf_rsm_2026.json"}


def espn_fixtures():
    out = set()
    for pattern in ESPN_GLOBS:
        out.update(p for p in FIXTURES.glob(pattern) if p.name not in OWN_SHAPE)
    return sorted(out)


def load_fields():
    return json.loads(FIELDS.read_text())


# ---- learn: the filters the parsers build ---------------------------------------

LOG_DECL = "template <typename V> void filter_log(const V& v);\nclass Filter {"
LOG_DEF = """
ARDUINOJSON_BEGIN_PUBLIC_NAMESPACE
namespace DeserializationOption {
// Where in the document the filter being built applies, for the parsers that
// reach part of a document without ArduinoJson (see SITES): "" is the root,
// "-" a filter that isn't the document's.
inline std::string& filter_prefix() { static std::string p; return p; }
inline bool filter_at(const std::string& p) { filter_prefix() = p; return true; }
inline bool filter_end(bool r) { filter_prefix().clear(); return r; }
template <typename F> F filter_reset(F f) { filter_prefix().clear(); return f; }
template <typename V> void filter_log(const V& v) {
  const char* path = getenv("FILTER_LOG");  // a folder
  if (path == nullptr || filter_prefix() == "-") return;
  std::string json;  // serializeJson replaces what a string holds
  serializeJson(v, json);
  std::string s = filter_prefix() + "\\t" + json;
  static std::set<std::string> seen;
  if (!seen.insert(s).second) return;
  // One file a process, so tests running at once can't mix their lines.
  std::string name = std::string(path) + "/" + std::to_string(getpid()) + ".log";
  FILE* f = fopen(name.c_str(), "a");
  if (f == nullptr) return;
  fprintf(f, "%s\\n", s.c_str());
  fclose(f);
}
}  // namespace DeserializationOption
ARDUINOJSON_END_PUBLIC_NAMESPACE

using namespace ArduinoJson;
"""

# The parsers that reach part of a document on their own and deserialize
# only that part through a filter: parse_golf walks the document key by key
# (JsonWalk), and each_golf_status skips to the first "competitors" list.
# Each site's filter is logged with the path it applies at, and the walk's
# read of a key isn't logged. (file, text, replacement); each text once.
_AT = "DeserializationOption::filter_at"
_END = "DeserializationOption::filter_end"
SITES = [
    ("components/gameday/espn_parse_impl.h",
     "this->value(this->key_, this->all_.template as<JsonVariantConst>(), 1)",
     f'({_AT}("-") && {_END}(this->value(this->key_, this->all_.template as<JsonVariantConst>(), 1)))'),
    ("components/gameday/espn_parse_impl.h",
     "w.value(g.doc, g.status_filter(), comp)",
     f'({_AT}("events/[]/competitions/[]/status") && {_END}(w.value(g.doc, g.status_filter(), comp)))'),
    ("components/gameday/espn_parse_impl.h",
     "w.value(g.doc, g.golfer_filter(), list)",
     f'({_AT}("events/[]/competitions/[]/competitors/[]") && {_END}(w.value(g.doc, g.golfer_filter(), list)))'),
    ("components/gameday/espn_parse_impl.h",
     "w.value(g.doc, filter, ev)",
     f'({_AT}(std::string("events/[]/") + key) && {_END}(w.value(g.doc, filter, ev)))'),
    ("components/gameday/golf_status.h",
     "deserializeJson(doc, pin, DeserializationOption::Filter(filter),",
     f'deserializeJson(doc, pin, ({_AT}("events/[]/competitions/[]/competitors/[]"), '
     'DeserializationOption::filter_reset(DeserializationOption::Filter(filter))),'),
]


def patch_sites(root):
    for name, old, new in SITES:
        path = root / name
        text = path.read_text()
        if text.count(old) != 1:
            raise SystemExit(f"{name} changed: can't find {old!r} once; update SITES")
        path.write_text(text.replace(old, new))


def rooted(prefix, f):
    """A filter that applies at prefix ("events/[]/status"), as the document's own."""
    for step in reversed([s for s in prefix.split("/") if s]):
        f = [f] if step == "[]" else {step: f}
    return f


def patch_arduinojson(text):
    """ArduinoJson with every filter a parser builds written to $FILTER_LOG."""
    swaps = [
        ("class Filter {", LOG_DECL),
        ("    doc.shrinkToFit();\n  }", "    doc.shrinkToFit();\n    filter_log(doc);\n  }"),
        ("  explicit Filter(JsonVariantConst variant) : variant_(variant) {}",
         "  explicit Filter(JsonVariantConst variant) : variant_(variant) { filter_log(variant); }\n"
         "  Filter(JsonVariantConst variant, int) : variant_(variant) {}"),
        ("return Filter(member.isNull() ? variant_[\"*\"] : member);",
         "return Filter(member.isNull() ? variant_[\"*\"] : member, 0);"),
        ("ARDUINOJSON_END_PUBLIC_NAMESPACE\n\nusing namespace ArduinoJson;\n",
         "ARDUINOJSON_END_PUBLIC_NAMESPACE\n" + LOG_DEF),
    ]
    for old, new in swaps:
        if text.count(old) != 1:
            raise SystemExit(f"ArduinoJson.h changed: can't find {old.splitlines()[0]!r} once; update patch_arduinojson")
        text = text.replace(old, new)
    return "#include <cstdio>\n#include <cstdlib>\n#include <set>\n#include <string>\n#include <unistd.h>\n" + text


def merge_log(lines):
    """The union of the logged filters: one a line, "<path>\t<filter>"."""
    fields = None
    for n, line in enumerate(lines, 1):
        if line.strip():
            prefix, tab, f = line.partition("\t")
            try:
                if not tab:
                    raise ValueError("no tab")
                fields = merge(fields, rooted(prefix, json.loads(f)))
            except ValueError as e:
                raise SystemExit(f"filter log line {n} doesn't read ({e}): {line[:200]!r}")
    return fields


def learn():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        # The tests also read the device page, the fonts and a script beside tests/.
        for part in ("components", "firmware", "scripts", "tests"):
            shutil.copytree(REPO / part, root / part, ignore=shutil.ignore_patterns("build", "__pycache__"))
        # Every league on: a field only a switched-off league reads stays listed.
        subprocess.run([sys.executable, str(root / "scripts" / "switch_leagues.py"), "all"], check=True)
        # test_many_leagues's headers, which PYTHON=true below leaves unwritten.
        subprocess.run([sys.executable, "made_up_league.py", "build/league40"], cwd=root / "tests", check=True)
        header = root / "tests" / "ArduinoJson.h"
        header.write_text(patch_arduinojson(header.read_text()))
        patch_sites(root)
        logs = root / "filters"
        logs.mkdir()
        env = dict(os.environ, FILTER_LOG=str(logs))
        jobs = str(os.cpu_count() or 2)
        for target in ("all", "build/heap_budget"):
            # PYTHON=true: the tests' own Python checks, this script's
            # `check` among them, don't run against the copy.
            r = subprocess.run(["make", "-C", str(root / "tests"), "-j", jobs, target, "PYTHON=true"], env=env)
            if r.returncode != 0:
                raise SystemExit(f"make {target} failed ({r.returncode}); the fields file is unchanged")
        # Run for its log only: writing that takes blocks its limits would count.
        subprocess.run(["./build/heap_budget"], cwd=root / "tests", env=env, stdout=subprocess.DEVNULL)
        lines = [line for f in sorted(logs.iterdir()) for line in f.read_text().splitlines()]
        # Kept for a look when the merge fails: tests/build is the tests' own scratch.
        (REPO / "tests" / "build").mkdir(exist_ok=True)
        (REPO / "tests" / "build" / "espn_filters.log").write_text("\n".join(lines) + "\n")
        fields = merge_log(lines)
    FIELDS.write_text(json.dumps(fields, indent=1, sort_keys=True) + "\n")
    print(f"wrote {FIELDS.relative_to(REPO)}")


# ---- commands -------------------------------------------------------------------

def cmd_trim(paths):
    fields = load_fields()
    for p in paths:
        path = Path(p)
        before = path.read_bytes()
        after = trimmed_bytes(path, fields)
        if is_trimmed(path, fields):
            print(f"{path}: already trimmed")
            continue
        path.write_bytes(after)
        print(f"{path}: {len(before):,} B to {len(after):,} B")


def cmd_check():
    fields = load_fields()
    bad = [p for p in espn_fixtures() if not is_trimmed(p, fields)]
    for p in bad:
        print(f"{p.relative_to(REPO)} holds fields no parser reads; "
              f"run: python3 scripts/espn_fixture_trim.py trim {p.relative_to(REPO)}")
    if bad:
        print("A parser that reads a new field: run `python3 scripts/espn_fixture_trim.py learn` first.")
        return 1
    print(f"espn fixtures: {len(espn_fixtures())} files hold only fields the parsers read")
    return 0


def selftest():
    fields = {"events": [{"id": True, "competitions": [{"competitors": [{"score": True, "team": {"abbreviation": True}}]}],
                          "status": {"type": {"state": True}}}], "leagues": True, "x": {"*": {"v": True}}}
    doc = loads('{"events":[{"id":"1","name":"A at B","competitions":[{"headlines":[{"description":"recap"}],'
                '"competitors":[{"score":"7","team":{"abbreviation":"DAL","logo":"http://x"}}],'
                '"odds":[{"details":"DAL -3.5"}]}],"status":{"type":{"state":"in","detail":"Q2"}},'
                '"status":{"type":{"state":"post"}}}],"leagues":[{"n":1.50}],"x":{"a":{"v":1,"w":2}},'
                '"news":[]}')
    want = ('{"events":[{"id":"1","competitions":[{"competitors":[{"score":"7","team":{"abbreviation":"DAL"}}]}],'
            '"status":{"type":{"state":"in"}},"status":{"type":{"state":"post"}}}],"leagues":[{"n":1.50}],'
            '"x":{"a":{"v":1}}}')
    got = dumps(trim(doc, fields))
    assert got == want, got
    assert trim(loads('"text"'), {"a": True}) is None  # a value where the filter wants an object
    assert trim(loads('{"a":[1,2]}'), {"a": [False]}) == Obj([("a", [])])
    assert merge({"a": True}, {"a": {"b": True}, "c": [{"d": True}]}) == {"a": True, "c": [{"d": True}]}
    assert merge([{"a": True}], [{"b": True}]) == [{"a": True, "b": True}]
    try:
        merge({"a": {"b": True}}, {"a": [True]})
        raise AssertionError("object and list filters merged")
    except ValueError:
        pass
    assert merge_log(['\t{"a":true}', "", '\t{"b":[{"c":true}]}']) == {"a": True, "b": [{"c": True}]}
    assert merge_log(['events/[]/status\t{"period":true}', '\t{"events":[{"id":true}]}']) == \
        {"events": [{"id": True, "status": {"period": True}}]}
    for name, old, _ in SITES:
        assert (REPO / name).read_text().count(old) == 1, (name, old)
    assert dumps(loads('{"a": [1, {"b": 2}]}'), indent=1) == '{\n "a": [\n  1,\n  {\n   "b": 2\n  }\n ]\n}'
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / "x.json.gz"
        buf = io.BytesIO()
        with gzip.GzipFile(filename="x.json", mode="wb", fileobj=buf, mtime=0) as g:
            g.write(b'{"leagues":[1],"article":"words"}')
        p.write_bytes(buf.getvalue())
        out = trimmed_bytes(p, fields)
        assert gzip.decompress(out) == b'{"leagues":[1]}' and gz_name(out) == "x.json"
        t = Path(tmp) / "t.jsonl.z"
        t.write_bytes(zlib.compress(b'{"t":0.5,"k":"order","d":{"leagues":[],"links":[]}}\n'))
        out = zlib.decompress(trimmed_bytes(t, fields))
        assert out == b'{"t":0.5,"k":"order","d":{"leagues":[]}}\n', out
    header = ("ARDUINOJSON_BEGIN_PUBLIC_NAMESPACE\nclass Filter {\n public:\n"
              "  explicit Filter(JsonDocument& doc) : variant_(doc) {\n    doc.shrinkToFit();\n  }\n"
              "  explicit Filter(JsonVariantConst variant) : variant_(variant) {}\n"
              "    return Filter(member.isNull() ? variant_[\"*\"] : member);\n"
              "ARDUINOJSON_END_PUBLIC_NAMESPACE\n\nusing namespace ArduinoJson;\n")
    patched = patch_arduinojson(header)
    assert patched.count("filter_log(") == 4 and ", 0);" in patched and "getpid()" in patched
    try:
        merge_log(['{"a":true}'])
        raise AssertionError("a line with no path merged")
    except SystemExit:
        pass
    print("espn_fixture_trim selftest: ok")
    return 0


def main(argv):
    if argv[1:] == ["--selftest"]:
        return selftest()
    if argv[1:] == ["learn"]:
        learn()
        return 0
    if argv[1:] == ["check"]:
        return cmd_check()
    if len(argv) > 2 and argv[1] == "trim":
        cmd_trim(argv[2:])
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
