"""Scratch: print sizes, symbols and stack frames of a finished build to the log."""
import json, os, re, subprocess, sys
from pathlib import Path
sys.path.insert(0, "scripts")
import memory_report as mr
build = Path(sys.argv[1])
home = Path(os.environ["HOME"])
roots = [home / ".cache" / "esphome", home / ".platformio", home / ".espressif"]
T = lambda n: mr.find_tool(n, roots)
elf = str(build / "build" / "firmware.elf")
def run(*a):
    return subprocess.run(a, capture_output=True, text=True).stdout
print("##SECTIONS"); print(run(T("size"), "-A", elf))
print("##COMPONENTS")
try:
    mr.extract(build, Path("m.json")); d = json.load(open("m.json")); print(json.dumps(d.get("components"))[:60000])
except Exception as e: print("extract failed", e)
print("##SYMBOLS")
syms = []
for l in run(T("nm"), "-S", "--size-sort", "-r", "-C", elf).splitlines():
    p = l.split(None, 3)
    if len(p) == 4: syms.append((int(p[1], 16), p[2], p[0], p[3]))
for s, t, a, n in syms:
    if s >= (24 if t in "bBdD" else 200): print(f"@{s} {t} {a} {n[:220]}")
print("##PATTERNS")
for pat in ["_M_realloc_insert", "_M_realloc_append", "_M_default_append", "_M_fill_insert", "_M_range_insert", "_Rb_tree", "_Hashtable", "deque", "_Function_handler", "_M_manager", "basic_string", "vtable for", "typeinfo", "guard variable", "_GLOBAL__sub_I", "std::__introsort", "std::__insertion", "std::__merge", "std::regex", "std::__detail", "ArduinoJson", "DetailedStream", "Trigger", "Automation<", "LambdaAction", "espn::", "gameday::", "wled_fx"]:
    m = [x for x in syms if pat in x[3]]
    fl = sum(x[0] for x in m if x[1] not in "bB"); print(f"@P {pat}: {len(m)} symbols {fl} B flash")
print("##STACK")
su = []
for f in build.rglob("*.su"):
    for l in open(f, errors="replace"):
        p = l.rstrip("\n").split("\t")
        if len(p) >= 3 and int(p[1]) >= 256: su.append((int(p[1]), p[2], p[0]))
for s, k, w in sorted(set(su), reverse=True)[:500]: print(f"@S {s} {k} {w[-260:]}")
print("##MAP")
m = list((build / "build").glob("*.map"))
print(m)
if m:
    print(run(sys.executable, "-m", "esp_idf_size", "--archives", str(m[0]))[:40000] or "no esp_idf_size")
