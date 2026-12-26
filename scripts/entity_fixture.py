#!/usr/bin/env python3
"""The ESPHome entities the device page uses, tests/fixtures/api/entities.json.

The device API fixtures beside it cover /gameday/*. The device page also reads
and drives ESPHome entities over the event stream and the web server's
/{domain}/{name}/{action} URLs: the Showing select, the Smart board rows, the
effect controls, the Firmware update and the rest. The companion apps keep a
copy of this file, so a new page or control fails their tests until they
handle it or list it with a reason.

The file maps each entity's id, as the web server's events give it
("select/Select Page"), to a list: the options of a select whose options the
firmware fixes, in the order a panel lists them, and [] for every other
entity. "light/*" is the panel's one light, which has the panel's own name, so
the page finds it by its domain. "select/Effect playlist" lists only "None";
the owner's effect playlists follow it by name.

  python3 scripts/entity_fixture.py             check the fixture (make -C tests)
  python3 scripts/entity_fixture.py seed        print the fixture from the firmware
  python3 scripts/entity_fixture.py panel <ip>  compare a live panel with the fixture
  python3 scripts/entity_fixture.py --selftest

The check fails when firmware/web/app.js uses an entity, or compares a select
with an option, that the fixture lacks; when the fixture lists an entity the
page no longer uses or the firmware no longer has; when a select's options
differ from the firmware's; and when tests/web/mock_device.py offers an entity
or option the fixture lacks.

Where the options come from: Select Page from each lvgl_page_manager page's
friendly_name in firmware/ (and the Clock page's page_friendly_name), Effect
from the wled_fx allow-list in firmware/pages/effects.yaml, Log Level from the
logger's level, Effect playlist from kFxListStop in fx_playlists.h. Effect
Palette's list is wled_fx's own: it was read from a panel on WLED_FX below, so
moving wled_fx to another version fails the check until the palettes are read
again from a panel on the new build (`panel <ip>`) and WLED_FX is updated.
"""
import json
import re
import sys
import urllib.parse
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FIXTURE = REPO / "tests/fixtures/api/entities.json"
FIRMWARE = REPO / "firmware"
APP_JS = FIRMWARE / "web/app.js"
EFFECTS_YAML = FIRMWARE / "pages/effects.yaml"
FX_PLAYLISTS = REPO / "components/gameday/fx_playlists.h"
MOCK = REPO / "tests/web/mock_device.py"

# The wled_fx the Effect Palette options in the fixture were read from.
WLED_FX = "github://bharvey88/esphome-wled-fx@v0.7.1"

# ESPHome's entity domains, the blocks a `name:` can sit under.
DOMAINS = {"alarm_control_panel", "binary_sensor", "button", "climate", "cover", "datetime", "event", "fan",
           "light", "lock", "number", "select", "sensor", "switch", "text", "text_sensor", "update", "valve"}
LOG_LEVELS = ["NONE", "ERROR", "WARN", "INFO", "DEBUG", "VERBOSE", "VERY_VERBOSE"]
LIGHT = "light/*"

KEY = re.compile(r"^(\s*)(- )?([A-Za-z_][\w-]*):\s*(.*?)\s*$")


def unquote(v):
    """A YAML scalar's text: inside its quotes, or up to a trailing comment."""
    v = v.strip()
    if v[:1] in ("\"", "'"):
        end = v.find(v[0], 1)
        return v[1:end] if end > 0 else v[1:]
    return re.sub(r"\s+#.*$", "", v)


def yaml_files(root):
    return sorted(p for p in root.rglob("*.yaml") if ".esphome" not in p.parts)


def yaml_entities(text):
    """(domain, name, internal) for every named entity in one YAML file.

    A line reader, not a YAML parser: it keeps the stack of keys above each
    line by indent, takes the nearest one that is an entity domain, and reads
    `internal:` from the same mapping as the name."""
    lines = text.splitlines()
    out = []
    stack = []  # (key column, key)
    for i, line in enumerate(lines):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        m = KEY.match(line)
        if not m:
            continue
        col = len(m.group(1)) + (2 if m.group(2) else 0)
        while stack and stack[-1][0] >= col:
            stack.pop()
        if m.group(2):
            # A list item starts a new mapping at col; its keys sit beside it.
            stack = [s for s in stack if s[0] < col]
        key, val = m.group(3), unquote(m.group(4))
        if key == "name" and val:
            domain = next((k for c, k in reversed(stack) if k in DOMAINS), None)
            if domain:
                out.append((domain, val, mapping_internal(lines, i, col)))
        stack.append((col, key))
    return out


def mapping_internal(lines, at, col):
    """Whether the mapping holding lines[at] (keys at column col) says internal: true."""
    def key(j):
        m = KEY.match(lines[j])
        if not m or lines[j].lstrip().startswith("#"):
            return None
        return len(m.group(1)) + (2 if m.group(2) else 0), bool(m.group(2)), m.group(3), m.group(4)
    siblings = []
    for j in range(at - 1, -1, -1):  # up to the mapping's first line
        k = key(j)
        if k is None or k[0] > col:
            continue
        if k[0] < col:
            break
        siblings.append(k)
        if k[1]:
            break
    for j in range(at + 1, len(lines)):  # down to the next item or a shallower key
        k = key(j)
        if k is None or k[0] > col:
            continue
        if k[0] < col or k[1]:
            break
        siblings.append(k)
    return any(k[2] == "internal" and unquote(k[3]).lower() == "true" for k in siblings)


def firmware_entities(root=FIRMWARE):
    """name -> set of domains, for every entity the web server shows, and the number of lights."""
    names, lights = {}, 0
    for p in yaml_files(root):
        text = p.read_text(encoding="utf-8")
        for domain, name, internal in yaml_entities(text):
            if internal or "${" in name or name == "None":
                continue
            names.setdefault(name, set()).add(domain)
        lights += len(re.findall(r"(?m)^light:\n(?:\s*#.*\n)*  - platform:", text))
    return names, lights


def page_names(root=FIRMWARE):
    """The Showing select's pages, from every lvgl_page_manager page and the Clock package."""
    out = []
    for p in yaml_files(root):
        text = p.read_text(encoding="utf-8")
        out += [unquote(v) for v in re.findall(r"(?m)^\s+- page: \w+\n\s+friendly_name: (.+)$", text)]
        out += [unquote(v) for v in re.findall(r"(?m)^\s+page_friendly_name: (.+)$", text)]
    return out


def effect_names(text):
    m = re.search(r"(?ms)^wled_fx:\n.*?^  effects:\n((?:    - [^\n]*\n|[ \t]*#[^\n]*\n)+)", text)
    return [unquote(v) for v in re.findall(r"(?m)^    - (.+)$", m.group(1))] if m else []


def wled_fx_source(text):
    m = re.search(r"(?m)^\s+- source: (github://bharvey88/esphome-wled-fx@\S+)", text)
    return m.group(1) if m else ""


def log_levels(root=FIRMWARE):
    text = (root / "gameday-common.yaml").read_text(encoding="utf-8")
    m = re.search(r"(?m)^logger:\n(?:  .*\n)*?  level: (\w+)", text)
    level = m.group(1).upper() if m else "DEBUG"
    return LOG_LEVELS[:LOG_LEVELS.index(level) + 1]


def playlist_stop():
    m = re.search(r'kFxListStop = "([^"]+)"', FX_PLAYLISTS.read_text(encoding="utf-8"))
    return m.group(1) if m else ""


def block(src, start, end):
    a = src.find(start)
    if a < 0:
        return ""
    b = src.find(end, a + len(start))
    return src[a:b if b > 0 else len(src)]


def page_uses(src):
    """What app.js uses: (names, name prefixes, by-domain lights, {name: option literals})."""
    names, prefixes, options = set(), set(), {}
    defs = block(src, "const controlDefs = [", "\n  ];")
    lights = len(re.findall(r'\{\s*domain:\s*"light"', defs))
    # The controls, and the options each one's onValue compares its value with.
    parts = re.split(r'(?=\{\s*(?:name|domain):\s*")', defs)
    for part in parts:
        m = re.match(r'\{\s*name:\s*"([^"]+)"', part)
        if not m:
            continue
        names.add(m.group(1))
        for o in re.findall(r'\bv\s*[!=]==\s*"([^"]+)"', part):
            options.setdefault(m.group(1), set()).add(o)
    # The event stream's handler: case "Name": and name === "Name".
    handler = block(src, "const onState = ", "const connect = ")
    names.update(re.findall(r'\bcase\s+"([^"]+)"\s*:', handler))
    names.update(re.findall(r'(?<![.\w])name\s*===\s*"([^"]+)"', src))
    # The lookups by name, with any option the value is compared with or
    # falls back to.
    for fn in ("entValue", "entOptions", "fxOptions"):
        for n, rest in re.findall(fn + r'\("([^"]+)"\)(\s*(?:===|!==|\|\|)\s*"[^"]*")?', src):
            names.add(n)
            o = re.search(r'"([^"]*)"', rest) if rest else None
            if o:
                options.setdefault(n, set()).add(o.group(1))
        prefixes.update(re.findall(fn + r'\("([^"]+)"\s*\+', src))
    names.update(re.findall(r'byName\["([^"]+)"\]', src))
    # Direct URLs: fetch("/update/Firmware?...").
    names.update(urllib.parse.unquote(n) for _, n in re.findall(r'"/(' + "|".join(sorted(DOMAINS)) + r')/([^/?"]+)', src))
    return names, prefixes, lights, options


def expected(fw_names, src):
    """The fixture's keys from what app.js uses, and the problems on the way."""
    names, prefixes, lights, options = page_uses(src)
    keys, bad = set(), []
    for n in sorted(names):
        doms = fw_names.get(n, set())
        if not doms:
            bad.append(f'app.js uses "{n}", which no firmware YAML names (or it is internal)')
        elif len(doms) > 1:
            bad.append(f'app.js uses "{n}", which the firmware names in {sorted(doms)}; the page looks entities up by name')
        else:
            keys.add(f"{next(iter(doms))}/{n}")
    for p in sorted(prefixes):
        if not any(k.split("/", 1)[1].startswith(p) for k in keys):
            bad.append(f'app.js builds a name from "{p}", and no entity it lists starts with it')
    if lights:
        keys.add(LIGHT)
    return keys, options, bad


def firmware_options(root=FIRMWARE):
    """The options the firmware fixes, by fixture key (Effect Palette's comes from the fixture)."""
    fx = (root / "pages/effects.yaml").read_text(encoding="utf-8")
    return {"select/Select Page": page_names(root), "select/Effect": effect_names(fx),
            "select/Log Level": log_levels(root), "select/Effect playlist": [playlist_stop()]}


def check(fixture=None, src=None, root=FIRMWARE, mock_entities=None):
    fixture = json.loads(FIXTURE.read_text(encoding="utf-8")) if fixture is None else fixture
    src = APP_JS.read_text(encoding="utf-8") if src is None else src
    fw_names, lights = firmware_entities(root)
    keys, used_options, bad = expected(fw_names, src)
    if LIGHT in keys and lights != 1:
        bad.append(f"the page finds the panel's light by its domain, and the firmware has {lights} lights")
    for k in sorted(keys - fixture.keys()):
        bad.append(f"app.js uses {k}; add it to entities.json")
    for k in sorted(fixture.keys() - keys):
        name = k.split("/", 1)[1]
        why = "the firmware no longer has it" if k != LIGHT and name not in fw_names else "the device page no longer uses it"
        bad.append(f"entities.json lists {k}, and {why}")
    for k, v in fixture.items():
        if not isinstance(v, list) or not all(isinstance(o, str) for o in v):
            bad.append(f"entities.json: {k} isn't a list of options")
        elif len(set(v)) != len(v):
            bad.append(f"entities.json: {k} lists an option twice")
        elif v and not k.startswith("select/"):
            bad.append(f"entities.json: {k} isn't a select, so it has no options")
    # The selects the firmware fixes the options of.
    for k, want in firmware_options(root).items():
        if k not in fixture:
            continue
        have = fixture[k]
        for o in [o for o in want if o not in have]:
            bad.append(f'entities.json: {k} lacks "{o}", which the firmware offers')
        for o in [o for o in have if o not in want]:
            bad.append(f'entities.json: {k} lists "{o}", which the firmware no longer offers')
    fx_src = wled_fx_source((root / "pages/effects.yaml").read_text(encoding="utf-8"))
    if "select/Effect Palette" in fixture and fx_src != WLED_FX:
        bad.append(f"effects.yaml moved wled_fx to {fx_src or '(none)'}; read Effect Palette's options from a panel on "
                   f"that build (scripts/entity_fixture.py panel <ip>), put them in entities.json, and set WLED_FX")
    # The options app.js compares a select's value with.
    for name, opts in sorted(used_options.items()):
        k = next((k for k in fixture if k.split("/", 1)[1] == name), None)
        for o in sorted(opts):
            if k and o not in fixture[k]:
                bad.append(f'app.js compares {k} with "{o}", which entities.json doesn\'t list')
    # The Playwright mock offers only what a panel has.
    for e in mock_entities if mock_entities is not None else load_mock():
        k = LIGHT if e["domain"] == "light" else f'{e["domain"]}/{e["name"]}'
        if k not in fixture:
            bad.append(f"mock_device.py offers {k}, which entities.json doesn't list")
            continue
        for o in e.get("option", []):
            if o not in fixture[k]:
                bad.append(f'mock_device.py offers "{o}" on {k}, which entities.json doesn\'t list')
    return bad


def load_mock():
    import importlib.util
    sys.path.insert(0, str(MOCK.parent))
    spec = importlib.util.spec_from_file_location("mock_device", MOCK)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.ENTITIES_INITIAL


def seed():
    """The fixture from the firmware and app.js: Effect Palette's options and any
    option order a panel gave are kept from the fixture there now."""
    fw_names, _ = firmware_entities()
    keys, _, bad = expected(fw_names, APP_JS.read_text(encoding="utf-8"))
    for b in bad:
        print("WARN", b, file=sys.stderr)
    old = json.loads(FIXTURE.read_text(encoding="utf-8")) if FIXTURE.exists() else {}
    fixed = firmware_options()
    out = {}
    for k in sorted(keys):
        want = fixed.get(k)
        if want is None:
            out[k] = old.get(k, []) if k.startswith("select/") else []
        else:
            kept = [o for o in old.get(k, []) if o in want]
            out[k] = kept + [o for o in want if o not in kept]
    return out


def panel(ip):
    """Each fixture entity on a live panel: there, and with the fixture's options in its order."""
    fixture = json.loads(FIXTURE.read_text(encoding="utf-8"))
    bad = []
    for k, want in fixture.items():
        if k == LIGHT:
            continue
        url = f"http://{ip}/{k.split('/', 1)[0]}/{urllib.parse.quote(k.split('/', 1)[1])}?detail=all"
        try:
            with urllib.request.urlopen(url, timeout=10) as r:
                e = json.loads(r.read())
        except Exception as ex:
            bad.append(f"{k}: {ex}")
            continue
        got = e.get("option")
        if not k.startswith("select/"):
            continue
        if k == "select/Effect playlist":
            got = got[:len(want)]
        if got != want:
            bad.append(f"{k}: the panel lists {got}, entities.json {want}")
    for b in bad:
        print("FAIL", b)
    print(f"{ip}: {len(bad)} problems")
    return not bad


def selftest():
    bad = []
    yaml = """\
select:
  - platform: gameday
    name: "Mode"
  - platform: logger
    internal: true
    name: "Hidden"
text_sensor:
  - platform: wifi_info
    ip_address:
      name: "IP"
lvgl_page_manager:
  select:
    name: "Select Page"
  pages:
    - page: p1
      friendly_name: "One"
sensor:
  - internal: true
    name: Quiet
  - platform: wifi_signal
    name: RSSI # dBm
"""
    got = yaml_entities(yaml)
    want = [("select", "Mode", False), ("select", "Hidden", True), ("text_sensor", "IP", False),
            ("select", "Select Page", False), ("sensor", "Quiet", True), ("sensor", "RSSI", False)]
    if got != want:
        bad.append(f"yaml_entities: {got}")
    src = """
  const controlDefs = [
    { domain: "light", into: "#q", label: "Panel on" },
    { name: "Select Page", into: "#s", label: "Showing", onValue: (v) => {
      $("#a").hidden = v !== "Effects";
    } },
    { name: "Reboot", into: "#r" },
  ];
  const x = entValue("Effect") || "Matrix";
  const y = entValue("Row " + 1);
  const e = err.name === "AbortError";
  fetch("/update/Firmware?detail=all");
  const onState = (e) => {
    switch (name) { case "Game Status": break; }
  };
  const connect = () => {};
"""
    names, prefixes, lights, options = page_uses(src)
    if names != {"Select Page", "Reboot", "Effect", "Firmware", "Game Status"}:
        bad.append(f"page_uses names: {sorted(names)}")
    if prefixes != {"Row "} or lights != 1 or options != {"Select Page": {"Effects"}, "Effect": {"Matrix"}}:
        bad.append(f"page_uses: {prefixes} {lights} {options}")
    if effect_names("wled_fx:\n  id: f\n  effects:\n    - Matrix\n    # x\n    - DNA\n  effect: Matrix\n") != ["Matrix", "DNA"]:
        bad.append("effect_names")
    # The real tree: the check passes, and each kind of drift fails it.
    fixture = json.loads(FIXTURE.read_text(encoding="utf-8"))
    src = APP_JS.read_text(encoding="utf-8")
    mock = load_mock()
    if check(fixture, src, mock_entities=mock):
        bad.append("the check fails on the tree as it is")
    probes = {
        "a new entity in app.js": (fixture, src + '\nentValue("Scroll Speed");entValue("Mode");', None,
                                   "app.js uses select/Mode"),
        "a stale fixture entity": (dict(fixture, **{"button/Gone": []}), src, None, "entities.json lists button/Gone"),
        "a missing page": (dict(fixture, **{"select/Select Page": fixture["select/Select Page"][:-1]}), src, None,
                           "lacks"),
        "a page the firmware dropped": (dict(fixture, **{"select/Select Page": fixture["select/Select Page"] + ["Old"]}),
                                        src, None, '"Old", which the firmware no longer offers'),
        "an option app.js compares": (fixture, src.replace('entValue("Select Page") === "Weather"', 'entValue("Select Page") === "Weather 2"'),
                                      None, '"Weather 2"'),
        "a mock option": (fixture, src, mock + [{"domain": "select", "name": "Effect", "option": ["Nope"]}],
                          'mock_device.py offers "Nope"'),
    }
    for what, (f, s, m, expect) in probes.items():
        got = check(f, s, mock_entities=m if m is not None else mock)
        if not any(expect in g for g in got):
            bad.append(f"the check missed {what}: {got}")
    for b in bad:
        print("FAIL", b)
    print(f"entity fixture selftest: {len(bad)} failures")
    return not bad


if __name__ == "__main__":
    args = sys.argv[1:]
    if args == ["seed"]:
        print(json.dumps(seed(), indent=2))
    elif len(args) == 2 and args[0] == "panel":
        sys.exit(0 if panel(args[1]) else 1)
    elif args == ["--selftest"]:
        sys.exit(0 if selftest() else 1)
    elif not args:
        problems = check()
        for p in problems:
            print("FAIL", p, "(the companion apps' tests read entities.json)")
        print(f"entity fixture: {len(problems)} problems")
        sys.exit(1 if problems else 0)
    else:
        print(__doc__)
        sys.exit(2)
