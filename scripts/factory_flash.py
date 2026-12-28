#!/usr/bin/env python3
"""Flash a batch of Game Day Scoreboard controllers and label each one.

For every controller plugged in over USB it erases the whole flash, so no
Wi-Fi network or setting from testing survives, then writes the release
factory image and reads the MAC address. The MAC gives the name the panel
uses on the network, gameday- plus the MAC's last six hex digits, the same
name ESPHome builds at boot. Each unit gets a row in factory/log.csv and a
label in factory/labels/<name>.svg, 50 x 25 mm, ready to print.

The same write also leaves the QC flag in the panel's NVS, so its first boot
goes straight into QC mode (firmware/pages/qc.yaml), and the size the panel is
built as (--shape, 128x64 unless told otherwise), which Factory Reset comes
back to. QC's first log line says that size, and a unit that says another
gets no label. One press of the button there passes the button test and clears
the flag. On a Waveshare board that is the top button: a press of BOOT shows
"Wrong button" and passes nothing. Until then the panel runs QC on every boot.
With a test panel on the ribbon, the script waits for that press in the log,
asks whether the colors looked right, and only writes the label for a unit that
passed. --print-cmd sends each label to a printer.

Run it with the ESPHome venv's python, which has esptool and pyserial:

    python scripts/factory_flash.py --release v1.5.5
    python scripts/factory_flash.py --image path/to/firmware.factory.bin
    python scripts/factory_flash.py --release v1.5.5 --dry-run
    python scripts/factory_flash.py --release v1.5.5 --print-cmd "lp {label}"
    python scripts/factory_flash.py --selftest

--release downloads the factory image from the GitHub release once and keeps
it in factory/firmware/. The version and pinout are read from the image
itself, and an image built for another pinout is refused, as is a Waveshare
image built before the storage area (--old-map flashes one anyway, but firmware
that old doesn't report its size, so the boot check refuses it a label).
--dry-run prints the esptool commands with a made-up MAC instead of talking to
a board.

Leave out --port for a batch. Each controller has its own USB serial number,
so Windows gives every one a new COM port, and the script finds it each time.
"""

import argparse
import contextlib
import csv
import datetime
import hashlib
import io
import re
import struct
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import zipfile
import zlib
from pathlib import Path

REPO = "gameday-scoreboard/gameday-scoreboard"
CHIP = "esp32s3"
ESPRESSIF_VID = 0x303A
LOG_FIELDS = ["time", "name", "mac", "variant", "version", "image", "sha256", "result", "boot_log"]
LABEL_W_MM = 50
LABEL_H_MM = 25
# ESPHome logs this at boot: "Project Game Day.Scoreboard version 1.5.5"
BOOT_VERSION_RE = re.compile(r"Project Game Day\.Scoreboard version (\d+\.\d+\.\d+)")
# And this as the flag starts QC mode (firmware/pages/qc.yaml):
# "QC mode on (factory flag), built as 128x64". Firmware from before the
# built-as shape logs the line without it. The lookahead waits for the end of
# the line (a color code or a line break), so a line read in two pieces
# isn't taken for one without the size.
BOOT_QC_RE = re.compile(r"QC mode on \(factory flag\)(?:, built as (\d+x\d+))?(?=[\x1b\r\n])")
# And this when the QC press clears the flag
QC_PRESS_RE = re.compile(r"Factory flag cleared")
# And this when the press wasn't the button the check needs
QC_WRONG_RE = re.compile(r"Wrong button")
# The button the operator presses, by variant (qc_button in firmware/)
QC_BUTTON = {"waveshare": "top button", "moonhub75": "button"}
# The flag the firmware reads (components/gameday/qc.h). Change both together.
QC_FLAG_NAMESPACE = "gameday"
QC_FLAG_KEY = "qc_pending"
# The size the panel is built as, one byte: modules across << 4 | modules down
# (components/panel_layout, BUILT_KEY and panel_shape::shape_byte). Change both together.
BUILT_SHAPE_KEY = "built_shape"
# The sizes the firmware drives, in 64x64 modules: (across, down).
SHAPES = {"64x64": (1, 1), "128x64": (2, 1), "192x64": (3, 1), "256x64": (4, 1),
          "128x128": (2, 2)}
NVS_PAGE_SIZE = 0x1000


def release_asset(tag, variant):
    """Local file name for a release's factory image."""
    return f"gameday-scoreboard-{tag}-{variant}.factory.bin"


def release_zip(variant):
    """The release asset that holds a variant's factory image (see build.yml)."""
    return f"firmware-{variant}.zip"


def old_release_assets(tag, variant):
    """Releases up to v2026.10.2 also carried factory images on their own: MoonHub75's
    with no board in its name (renamed with -moonhub75 on v2026.10.2), other boards' with it."""
    names = [f"gameday-scoreboard-{tag}-{variant}.factory.bin"]
    if variant == "moonhub75":
        names.append(f"gameday-scoreboard-{tag}.factory.bin")
    return names


def factory_from_zip(data, variant):
    """The factory image inside a variant zip (<variant>/<name>.factory.bin)."""
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = sorted(n for n in z.namelist() if n.startswith(f"{variant}/") and n.endswith(".factory.bin"))
        if not names:
            raise SystemExit(f"{release_zip(variant)} has no factory image for {variant}")
        return z.read(names[0])


def download(url):
    print(f"Downloading {url}")
    with urllib.request.urlopen(url, timeout=120) as r:
        return r.read()


def version_from(text):
    m = re.search(r"v?(\d+\.\d+\.\d+)", text)
    return m.group(1) if m else ""


def image_info(data):
    """(variant, version) the firmware in an image was built for, "" if not found.

    The update manifest URL names the variant, and the boot log line holds the
    project version, both as plain strings in the app.
    """
    # The Follow beta folders (<variant>-beta/) never match.
    variant = re.search(rb"/firmware/([a-z0-9]+)/manifest\.json", data)
    version = re.search(rb"Project Game Day\.Scoreboard version (\d+\.\d+\.\d+)", data)
    return (variant.group(1).decode() if variant else "", version.group(1).decode() if version else "")


def save(what, write):
    """Run a file write, asking the operator to close the file while it's locked."""
    while True:
        try:
            write()
            return
        except PermissionError:
            input(f"  Can't write {what}. Close it if it's open (Excel locks it) and press Enter: ")


def check_image(data):
    """Return a problem with a factory image, or None if it looks right.

    A factory image starts with the bootloader at 0x0 and has the partition
    table at 0x8000. An OTA image is the app alone and would leave the board
    with no bootloader.
    """
    if len(data) < 0x10000:
        return f"only {len(data)} bytes, too small for a factory image"
    if data[0] != 0xE9:
        return "no ESP image header at 0x0"
    if data[0x8000:0x8002] != b"\xaa\x50":
        return "no partition table at 0x8000 (an OTA .bin, not the .factory.bin?)"
    return None


def nvs_offset(data):
    """Flash offset of the NVS partition, from the image's partition table at 0x8000.

    Each entry is 32 bytes: magic AA 50, type, subtype, offset, size, label.
    NVS is type 1 (data), subtype 2. Returns None if there isn't one.
    """
    for pos in range(0x8000, 0x8000 + 0xC00, 32):
        entry = data[pos:pos + 32]
        if entry[:2] != b"\xaa\x50":
            break
        ptype, subtype, offset = struct.unpack_from("<BBI", entry, 2)
        if ptype == 0x01 and subtype == 0x02:
            return offset
    return None


def has_storage(data):
    """True when the image's partition table has a LittleFS data partition (subtype 0x83), the
    storage area of the Waveshare map (firmware/partitions-waveshare.csv)."""
    for pos in range(0x8000, 0x8000 + 0xC00, 32):
        entry = data[pos:pos + 32]
        if entry[:2] != b"\xaa\x50":
            break
        ptype, subtype = struct.unpack_from("<BB", entry, 2)
        if ptype == 0x01 and subtype == 0x83:
            return True
    return False


def nvs_entry(ns_index, key, value):
    """One 32-byte NVS entry holding a u8: the header, its CRC, the key, the value."""
    head = struct.pack("<BBBB", ns_index, 0x01, 1, 0xFF)  # u8, one entry, no chunk
    rest = key.encode().ljust(16, b"\x00") + bytes([value]) + b"\xff" * 7
    crc = zlib.crc32(head + rest, 0xFFFFFFFF) & 0xFFFFFFFF
    return head + struct.pack("<I", crc) + rest


def qc_flag_page(shape="128x64"):
    """The first NVS page with the QC flag set and the built-as shape, as ESP-IDF's
    nvs_partition_gen writes it.

    The rest of the partition stays erased, so this only goes on after a full
    erase. The firmware's own settings (namespace "esphome") join it at boot.
    """
    across, down = SHAPES[shape]
    header = struct.pack("<II", 0xFFFFFFFE, 0) + b"\xfe" + b"\xff" * 19  # active, seq 0, NVS v2
    header += struct.pack("<I", zlib.crc32(header[4:28], 0xFFFFFFFF) & 0xFFFFFFFF)
    # Two bits per entry: 10 is written. Entries 0, 1 and 2 are.
    bitmap = b"\xea" + b"\xff" * 31
    # Namespace entries live in namespace 0, their value is the namespace's index.
    entries = (nvs_entry(0, QC_FLAG_NAMESPACE, 1) + nvs_entry(1, QC_FLAG_KEY, 1)
               + nvs_entry(1, BUILT_SHAPE_KEY, across << 4 | down))
    page = header + bitmap + entries
    return page + b"\xff" * (NVS_PAGE_SIZE - len(page))


def parse_mac(output):
    """MAC address from esptool read-mac output, lower case with colons.

    Chips with an EUI-64 print MAC, BASE MAC and MAC_EXT. The base MAC is the
    one the Wi-Fi station uses, so prefer it.
    """
    macs = {}
    for label, mac in re.findall(r"^\s*(MAC|BASE MAC):\s*([0-9A-Fa-f:]+)\s*$", output, re.M):
        macs.setdefault(label, mac.lower())
    mac = macs.get("BASE MAC") or macs.get("MAC")
    if mac is None or len(mac.split(":")) != 6:
        return None
    return mac


def panel_name(mac):
    return "gameday-" + mac.replace(":", "")[-6:]


def label_svg(name, mac, version):
    detail = f"MAC {mac}" + (f"   v{version}" if version else "")
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{LABEL_W_MM}mm" height="{LABEL_H_MM}mm" '
        f'viewBox="0 0 {LABEL_W_MM} {LABEL_H_MM}">\n'
        f'  <rect width="{LABEL_W_MM}" height="{LABEL_H_MM}" fill="#fff"/>\n'
        '  <text x="25" y="7" font-family="Helvetica, Arial, sans-serif" font-size="3.6" '
        'text-anchor="middle">Game Day Scoreboard</text>\n'
        '  <text x="25" y="15.5" font-family="Menlo, Consolas, monospace" font-size="5.4" '
        f'font-weight="bold" text-anchor="middle">{name}</text>\n'
        '  <text x="25" y="21.5" font-family="Menlo, Consolas, monospace" font-size="2.4" '
        f'text-anchor="middle" xml:space="preserve">{detail}</text>\n'
        "</svg>\n"
    )


def read_log(path):
    if not path.exists():
        return []
    with path.open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def append_log(path, row):
    new = not path.exists()
    with path.open("a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=LOG_FIELDS)
        if new:
            w.writeheader()
        w.writerow(row)


def esptool_cmd(port, baud, *args):
    return [sys.executable, "-m", "esptool", "--chip", CHIP, "--port", port, "--baud", str(baud), *args]


def run(cmd, dry_run):
    print("  $ " + " ".join(cmd))
    if dry_run:
        return ""
    proc = subprocess.run(cmd, capture_output=True, text=True)
    out = proc.stdout + proc.stderr
    if proc.returncode != 0:
        raise RuntimeError(f"esptool failed (exit {proc.returncode}):\n{out.strip()}")
    return out


def pick_port():
    """The one Espressif USB device, or the only serial port there is."""
    from serial.tools import list_ports

    ports = list(list_ports.comports())
    espressif = [p for p in ports if p.vid == ESPRESSIF_VID]
    if len(espressif) == 1:
        return espressif[0].device
    if len(ports) == 1:
        return ports[0].device
    listed = ", ".join(f"{p.device} ({p.description})" for p in ports) or "none"
    raise RuntimeError(f"can't tell which port is the controller; pass --port. Ports: {listed}")


# How long to keep waiting for QC to start once the version line is in.
QC_START_GRACE_S = 10


def watch_boot(port, seconds, want_qc, press_wait=0, button="button", want_shape=None):
    """(version, qc, pressed, shape) from the boot log: the version the firmware
    logs, or None if it isn't seen in time, whether QC mode started from the
    flag, whether the QC button press cleared it, and the built-as shape QC
    logged ("128x64"), or None if its line had none.

    Native USB drops off the bus while the chip resets, so keep trying to open
    the port until the time runs out. The two lines can come in either order:
    QC starts from on_boot inside setup, and ESPHome logs the version when it
    dumps the config after setup, so on real boards QC is usually first. If
    the version comes first, wait up to QC_START_GRACE_S more for QC. With
    press_wait, keep reading that long after QC starts for the operator's press.
    A size other than want_shape can't pass, so it ends that wait at once.
    """
    import serial

    deadline = time.monotonic() + seconds
    buf = ""
    version = None
    qc = False
    pressed = False
    shape = None
    wrong = False
    while time.monotonic() < deadline:
        try:
            with serial.Serial(port, 115200, timeout=0.5) as ser:
                while time.monotonic() < deadline:
                    buf += ser.read(512).decode("utf-8", "replace")
                    m = BOOT_VERSION_RE.search(buf)
                    if m and version is None:
                        version = m.group(1)
                        # Once QC is on, its press_wait deadline stands.
                        if not qc:
                            deadline = min(deadline, time.monotonic() + QC_START_GRACE_S)
                    m = None if qc else BOOT_QC_RE.search(buf)
                    if m:
                        qc = True
                        shape = m.group(1)
                        if want_shape and shape != want_shape:
                            press_wait = 0
                            deadline = min(deadline, time.monotonic() + QC_START_GRACE_S)
                        if press_wait:
                            print(f"  QC is on the panel. Check red, green, blue and white, then press the "
                                  f"{button} (waiting {press_wait} s).")
                            deadline = time.monotonic() + press_wait
                    if qc and not wrong and QC_WRONG_RE.search(buf):
                        wrong = True
                        print(f"  That press wasn't the {button}. If the {button} does nothing, it's dead or "
                              "not wired.")
                    pressed = pressed or (qc and bool(QC_PRESS_RE.search(buf)))
                    if version is not None and (not want_qc or (qc and (pressed or not press_wait))):
                        return version, qc, pressed, shape
                    buf = buf[-200:]
        except (OSError, serial.SerialException):
            time.sleep(0.5)
    return version, qc, pressed, shape


def ask_colors():
    """The operator's verdict on the QC pattern: True for a pass."""
    while True:
        reply = input("  Did the panel show red, green, blue and white, with no dead rows or columns? [y/n]: ")
        if reply.strip().lower() in ("y", "n"):
            return reply.strip().lower() == "y"


def print_line(cmd, label):
    """The operator's print command with {label} replaced by the label's path, or the path added at the end."""
    return cmd.replace("{label}", f'"{label}"') if "{label}" in cmd else f'{cmd} "{label}"'


def print_label(cmd, label):
    line = print_line(cmd, label)
    print(f"  $ {line}")
    proc = subprocess.run(line, shell=True)
    if proc.returncode != 0:
        print(f"  Print command failed (exit {proc.returncode}). The label is at {label}.")


def fetch_release(tag, variant, folder):
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / release_asset(tag, variant)
    if not path.exists():
        base = f"https://github.com/{REPO}/releases/download/{tag}"
        try:
            data = factory_from_zip(download(f"{base}/{release_zip(variant)}"), variant)
        except urllib.error.HTTPError as e:
            if e.code != 404:
                raise
            data = None
            for name in old_release_assets(tag, variant):
                try:
                    data = download(f"{base}/{name}")
                    break
                except urllib.error.HTTPError as e2:
                    if e2.code != 404:
                        raise
            if data is None:
                raise SystemExit(f"{tag} has no factory image for {variant}")
        tmp = path.with_suffix(".part")
        tmp.write_bytes(data)
        tmp.replace(path)
    return path


def flash_one(args, image, image_sha, version, out, qc_flag):
    port = "COM?" if args.dry_run and not args.port else (args.port or pick_port())
    print(f"Port {port}")
    # esptool prints the MAC when it connects, so one write-flash call does it all
    erase = [] if args.no_erase else ["--erase-all"]
    # (offset, file) of the QC flag page, or None
    extra = [hex(qc_flag[0]), str(qc_flag[1])] if qc_flag else []
    row = {
        "time": datetime.datetime.now().isoformat(timespec="seconds"),
        "name": "",
        "mac": "",
        "variant": args.variant,
        "version": version,
        "image": image.name,
        "sha256": image_sha[:16],
        "result": "failed",
        "boot_log": "",
    }
    log_path = out / "log.csv"
    try:
        output = run(esptool_cmd(port, args.baud, "write-flash", *erase, "0x0", str(image), *extra),
                     args.dry_run)
    except RuntimeError as e:
        mac = parse_mac(str(e))
        if mac:
            row.update(name=panel_name(mac), mac=mac)
        save(log_path, lambda: append_log(log_path, row))
        raise
    mac = "aa:bb:cc:12:34:56" if args.dry_run else parse_mac(output)
    if mac is None:
        raise RuntimeError(f"flashed, but no MAC in the esptool output:\n{output.strip()}")
    name = panel_name(mac)
    row.update(name=name, mac=mac, result="ok")
    print(f"MAC {mac} -> {name}")
    earlier = [r for r in read_log(log_path) if r["mac"] == mac and r["result"] == "ok"]
    if earlier:
        print(f"  Flashed before, at {earlier[-1]['time']}. Use the label from this run.")

    if args.boot_check > 0 and not args.dry_run:
        press_wait = args.qc_wait if qc_flag else 0
        seen, qc, pressed, shape = watch_boot(port, args.boot_check, bool(qc_flag), press_wait,
                                              QC_BUTTON[args.variant], args.shape)
        size = f", built as {shape}" if shape else ""
        if seen is None:
            row["boot_log"] = "not seen" + (" QC" if qc else "") + (f" {shape}" if shape else "")
            print("  Boot log: no version line seen" + (", QC mode on" if qc else "") + size
                  + ". Check the panel lights up.")
        else:
            row["boot_log"] = seen + (" QC" if qc else "") + (f" {shape}" if shape else "")
            print(f"  Boot log: firmware {seen}" + (", QC mode on" if qc else "") + size)
            if qc_flag and not qc:
                print("  No QC line in the boot log. Check the panel is cycling red, green, blue, white.")
            if version and seen != version:
                row["result"] = "wrong version"
                save(log_path, lambda: append_log(log_path, row))
                raise RuntimeError(f"{name} runs firmware {seen}, expected {version}. No label printed.")
        # Outside the version check: a missed version line must not let a wrong size through.
        if qc and shape != args.shape:
            row["result"] = "wrong shape"
            save(log_path, lambda: append_log(log_path, row))
            if shape:
                raise RuntimeError(f"{name} says it is built as {shape}, expected {args.shape}. Factory Reset "
                                   "would bring it back at the wrong size. Flash it again. No label printed.")
            raise RuntimeError(f"{name} doesn't say what size it is built as: this firmware is too old to. "
                               "Flash it with a newer release. No label printed.")
        if press_wait and not qc:
            row["result"] = "no QC"
            save(log_path, lambda: append_log(log_path, row))
            raise RuntimeError(f"QC never started on {name}, so it wasn't checked. Run it again, or pass "
                               "--qc-wait 0 to label without the check, its size not read back. No label printed.")
        if press_wait:
            if not pressed:
                row["result"] = "no QC press"
                save(log_path, lambda: append_log(log_path, row))
                raise RuntimeError(f"no button press in {press_wait} s. {name} keeps its QC flag and runs QC "
                                   "again on its next boot. No label printed.")
            row["boot_log"] += " pressed"
            if not ask_colors():
                row["result"] = "QC failed"
                save(log_path, lambda: append_log(log_path, row))
                raise RuntimeError(f"{name} failed the QC pattern. Set it aside. No label printed.")

    label = out / "labels" / f"{name}.svg"
    if not args.dry_run:
        label.parent.mkdir(parents=True, exist_ok=True)
        save(label, lambda: label.write_text(label_svg(name, mac, version), encoding="utf-8"))
        save(log_path, lambda: append_log(log_path, row))
        if args.print_cmd:
            print_label(args.print_cmd, label)
    print(f"OK {name}  label {label}")


# Page hashes from ESP-IDF's nvs_partition_gen (esp-idf-nvs-partition-gen 0.3.0, NVS v2)
# for gameday/qc_pending = u8 1 and gameday/built_shape = u8 0x21 (128x64), and for the
# QC flag alone (the page before built_shape, kept to show the tool is unchanged).
QC_FLAG_PAGE_SHA256 = "70df5df53c422e7f8f4ed99fd835f2cd457a4dd880dcfe71f19e065c3342658e"
QC_FLAG_ONLY_PAGE_SHA256 = "78a1f6ce5bc6b96148acda0fec3819e4cd89d838d94f5781d0b3845a26141450"


def selftest():
    s3 = "esptool v5.3.1\nConnected to ESP32-S3 on COM7:\nMAC:                34:85:18:2f:6a:70\nHard resetting...\n"
    assert parse_mac(s3) == "34:85:18:2f:6a:70"
    eui = "MAC:                60:55:f9:ff:fe:12:34:56\nBASE MAC:           60:55:f9:12:34:56\nMAC_EXT:            ff:fe\n"
    assert parse_mac(eui) == "60:55:f9:12:34:56"
    assert parse_mac("A fatal error occurred: Failed to connect") is None
    assert parse_mac("MAC: 34:85:18:2F:6A:70") == "34:85:18:2f:6a:70"
    assert panel_name("34:85:18:2f:6a:70") == "gameday-2f6a70"

    assert release_asset("v1.5.5", "waveshare") == "gameday-scoreboard-v1.5.5-waveshare.factory.bin"
    assert release_asset("v2026.10.3", "moonhub75") == "gameday-scoreboard-v2026.10.3-moonhub75.factory.bin"
    assert release_zip("moonhub75") == "firmware-moonhub75.zip"
    assert old_release_assets("v1.5.5", "moonhub75") == ["gameday-scoreboard-v1.5.5-moonhub75.factory.bin",
                                                         "gameday-scoreboard-v1.5.5.factory.bin"]
    assert old_release_assets("v1.5.5", "waveshare") == ["gameday-scoreboard-v1.5.5-waveshare.factory.bin"]
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("moonhub75/manifest.json", "{}")
        z.writestr("moonhub75/gameday-esp32s3.factory.bin", b"image")
    assert factory_from_zip(buf.getvalue(), "moonhub75") == b"image"
    assert version_from("gameday-scoreboard-v1.5.5-waveshare.factory.bin") == "1.5.5"
    assert version_from("firmware.factory.bin") == ""
    home = b"\0https://install.gameday-scoreboard.com/firmware/waveshare-beta/manifest.json\0" \
           b"https://install.gameday-scoreboard.com/firmware/waveshare/manifest.json\0"
    assert image_info(home)[0] == "waveshare"

    good = bytearray(b"\xff" * 0x20000)
    good[0] = 0xE9
    good[0x8000:0x8002] = b"\xaa\x50"
    assert check_image(bytes(good)) is None
    ota = bytearray(good)
    ota[0x8000:0x8002] = b"\xff\xff"
    assert "partition table" in check_image(bytes(ota))
    assert "header" in check_image(b"\x00" * 0x20000)
    assert "too small" in check_image(b"\xe9")

    built = bytes(good) + (b"https://install.gameday-scoreboard.com/firmware/moonhub75/manifest.json\x00"
                           b"Project Game Day.Scoreboard version 1.5.5\x00")
    assert image_info(built) == ("moonhub75", "1.5.5")
    assert image_info(bytes(good)) == ("", "")

    table = bytearray(good)
    rows = [(0x01, 0x00, 0x9000, b"otadata"), (0x00, 0x10, 0x10000, b"app0"), (0x01, 0x02, 0xF90000, b"nvs")]
    for i, (ptype, subtype, offset, label) in enumerate(rows):
        struct.pack_into("<2sBBII16sI", table, 0x8000 + 32 * i, b"\xaa\x50", ptype, subtype, offset, 0x1000,
                         label, 0)
    assert nvs_offset(bytes(table)) == 0xF90000
    assert nvs_offset(bytes(good)) is None
    # The storage area: a littlefs data row after the others, as in firmware/partitions-waveshare.csv.
    assert not has_storage(bytes(table))
    struct.pack_into("<2sBBII16sI", table, 0x8000 + 32 * len(rows), b"\xaa\x50", 0x01, 0x83, 0x1410000,
                     0xB80000, b"storage", 0)
    assert has_storage(bytes(table))
    assert not has_storage(bytes(good))

    # Byte for byte what ESP-IDF's nvs_partition_gen writes, checked when this was written.
    page = qc_flag_page()
    assert len(page) == NVS_PAGE_SIZE
    assert hashlib.sha256(page).hexdigest() == QC_FLAG_PAGE_SHA256, hashlib.sha256(page).hexdigest()
    assert page[:4] == b"\xfe\xff\xff\xff" and page[0x48:0x50] == b"gameday\x00"
    # The third entry is built_shape; its value byte sits 24 bytes in.
    assert page[0x80 + 8:0x80 + 19] == b"built_shape" and page[0x80 + 24] == 0x21
    assert qc_flag_page("64x64")[0x80 + 24] == 0x11
    assert qc_flag_page("192x64")[0x80 + 24] == 0x31
    assert qc_flag_page("256x64")[0x80 + 24] == 0x41
    assert qc_flag_page("128x128")[0x80 + 24] == 0x22
    # Without the third entry, the same code gives the page nvs_partition_gen wrote for the flag alone.
    only = bytearray(page)
    only[0x20] = 0xFA  # the bitmap, after the 32-byte header
    only[0x80:0xA0] = b"\xff" * 32
    assert hashlib.sha256(bytes(only)).hexdigest() == QC_FLAG_ONLY_PAGE_SHA256

    assert BOOT_QC_RE.search("[I][qc:066]: QC mode on (factory flag)\n")
    assert not BOOT_QC_RE.search("[I][qc:066]: QC mode on\n")
    assert not BOOT_QC_RE.search("[I][qc:066]: QC mode on (factory flag)")  # the rest of the line not read yet
    assert QC_PRESS_RE.search("[I][qc:193]: Factory flag cleared")

    assert print_line("lp {label}", "factory/labels/gameday-2f6a70.svg") == 'lp "factory/labels/gameday-2f6a70.svg"'
    assert print_line("lp -d dymo", "a.svg") == 'lp -d dymo "a.svg"'

    # The boot watch against a scripted log, through a stand-in for pyserial
    import types

    class FakeSerial:
        script = []

        def __init__(self, *a, **k):
            pass

        def __enter__(self):
            return self

        def __exit__(self, *a):
            return False

        def read(self, n):
            # "" in the script is a read that times out with nothing.
            if FakeSerial.script:
                s = FakeSerial.script.pop(0)
                if s:
                    return s.encode()
            time.sleep(0.01)
            return b""

    fake = types.ModuleType("serial")
    fake.Serial = FakeSerial
    fake.SerialException = OSError
    real_serial = sys.modules.get("serial")
    sys.modules["serial"] = fake

    def flash_unit(script, qc_wait=1):
        """(result, boot log column, label written) of flash_one on a board whose boot log is script."""
        global run, ask_colors
        real_run, real_ask = run, ask_colors
        run, ask_colors = (lambda cmd, dry_run: s3), (lambda: True)
        FakeSerial.script = list(script)
        try:
            with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
                out = Path(d)
                args = argparse.Namespace(dry_run=False, port="COM7", no_erase=False, variant="waveshare",
                                          baud=460800, boot_check=1, qc_wait=qc_wait, shape="128x64", print_cmd=None)
                try:
                    flash_one(args, Path("x.factory.bin"), "0" * 64, "1.5.5", out, (0xF90000, out / "qc_flag.bin"))
                    failed = False
                except RuntimeError:
                    failed = True
                row = read_log(out / "log.csv")[-1]
                label = (out / "labels" / "gameday-2f6a70.svg").exists()
                assert failed != label
                return row["result"], row["boot_log"], label
        finally:
            run, ask_colors = real_run, real_ask

    boot = ["[I][app:100]: Project Game Day.Scoreboard version 1.5.5\n",
            "\x1b[0;32m[I][qc:058]: QC mode on (factory flag), built as 128x64\x1b[0m\n"]
    try:
        FakeSerial.script = boot + ["[I][qc:189]: Button OK\n[I][qc:193]: Factory flag cleared\n"]
        assert watch_boot("COM7", 5, True, press_wait=5) == ("1.5.5", True, True, "128x64")
        # A press of the wrong key passes nothing
        FakeSerial.script = boot + ["[W][qc:201]: Wrong button: the factory check needs top_key\n"]
        assert watch_boot("COM7", 5, True, press_wait=1) == ("1.5.5", True, False, "128x64")
        FakeSerial.script = list(boot)
        assert watch_boot("COM7", 5, True) == ("1.5.5", True, False, "128x64")
        FakeSerial.script = list(boot)
        assert watch_boot("COM7", 5, True, press_wait=1) == ("1.5.5", True, False, "128x64")
        FakeSerial.script = boot[:1] + ["[I][qc:193]: Factory flag cleared\n"]
        assert watch_boot("COM7", 1, True, press_wait=5) == ("1.5.5", False, False, None)
        # The QC line read in two pieces: the size is only taken with the whole line.
        FakeSerial.script = [boot[0], "[I][qc:058]: QC mode on (factory flag), built as 6", "4x64\r\n"]
        assert watch_boot("COM7", 5, True) == ("1.5.5", True, False, "64x64")
        # Firmware from before the built-as shape: QC starts, no size.
        FakeSerial.script = [boot[0], "[I][qc:066]: QC mode on (factory flag)\n"]
        assert watch_boot("COM7", 5, True) == ("1.5.5", True, False, None)
        # Real boards log QC first and the version after setup. The press then
        # still gets press_wait, not the short wait for QC to start.
        global QC_START_GRACE_S
        grace, QC_START_GRACE_S = QC_START_GRACE_S, 0.1
        try:
            FakeSerial.script = [boot[1], boot[0]] + [""] * 30 + ["[I][qc:193]: Factory flag cleared\n"]
            assert watch_boot("COM7", 5, True, press_wait=5) == ("1.5.5", True, True, "128x64")

            # Whole units, from the flash to the label, against scripted logs.
            press = "[I][qc:193]: Factory flag cleared\n"
            assert flash_unit([boot[1], boot[0], press]) == ("ok", "1.5.5 QC 128x64 pressed", True)
            assert flash_unit([boot[1], press]) == ("ok", "not seen QC 128x64 pressed", True)
            wrong = boot[1].replace("128x64", "64x64")
            assert flash_unit([wrong, boot[0], press]) == ("wrong shape", "1.5.5 QC 64x64", False)
            # The version line missed, the size still counts, with or without the wait for the press.
            assert flash_unit([wrong, press]) == ("wrong shape", "not seen QC 64x64", False)
            assert flash_unit([wrong], qc_wait=0) == ("wrong shape", "not seen QC 64x64", False)
            # Firmware that logs no size: refused at once, not after the two minutes for the press.
            none = "[I][qc:066]: QC mode on (factory flag)\n"
            began = time.monotonic()
            assert flash_unit([none, boot[0]], qc_wait=120) == ("wrong shape", "1.5.5 QC", False)
            assert time.monotonic() - began < 60
            assert flash_unit([boot[0], press]) == ("no QC", "1.5.5", False)
            assert flash_unit(["[I][app:100]: Project Game Day.Scoreboard version 1.5.4\n", boot[1], press]) == (
                "wrong version", "1.5.4 QC 128x64", False)
        finally:
            QC_START_GRACE_S = grace
    finally:
        if real_serial is None:
            del sys.modules["serial"]
        else:
            sys.modules["serial"] = real_serial

    attempts = []

    def locked_once():
        attempts.append(1)
        if len(attempts) == 1:
            raise PermissionError("log.csv is open in Excel")

    import builtins

    real_input = builtins.input
    builtins.input = lambda prompt="": ""
    try:
        save("log.csv", locked_once)
    finally:
        builtins.input = real_input
    assert len(attempts) == 2

    svg = label_svg("gameday-2f6a70", "34:85:18:2f:6a:70", "1.5.5")
    assert ">gameday-2f6a70<" in svg and "v1.5.5" in svg and 'width="50mm"' in svg
    assert "v" not in label_svg("gameday-2f6a70", "34:85:18:2f:6a:70", "").split("MAC")[1].split("<")[0]

    assert BOOT_VERSION_RE.search("[I][app:100]: Project Game Day.Scoreboard version 1.5.5").group(1) == "1.5.5"
    assert BOOT_VERSION_RE.search("[I][app:100]: Project bharvey88.gameday-scoreboard version 1.5.5") is None
    assert BOOT_QC_RE.search("[I][qc:058]: QC mode on, built as 128x64\n") is None  # started from the button
    assert BOOT_QC_RE.search("[I][qc:058]: QC mode on (factory flag), built as 128x128\n").group(1) == "128x128"

    with tempfile.TemporaryDirectory() as d:
        log = Path(d) / "log.csv"
        row = dict.fromkeys(LOG_FIELDS, "")
        append_log(log, {**row, "mac": "34:85:18:2f:6a:70", "result": "ok"})
        append_log(log, {**row, "mac": "34:85:18:00:00:01", "result": "failed"})
        rows = read_log(log)
        assert [r["mac"] for r in rows] == ["34:85:18:2f:6a:70", "34:85:18:00:00:01"]
        assert log.read_text(encoding="utf-8").count("time,name,mac") == 1

    cmd = esptool_cmd("COM7", 460800, "write-flash", "--erase-all", "0x0", "x.bin")
    assert cmd[1:] == ["-m", "esptool", "--chip", "esp32s3", "--port", "COM7", "--baud", "460800",
                       "write-flash", "--erase-all", "0x0", "x.bin"]
    print("selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    src = ap.add_mutually_exclusive_group()
    src.add_argument("--release", help="release tag to download the factory image from, e.g. v1.5.5")
    src.add_argument("--image", type=Path, help="local .factory.bin to flash")
    # Ready-made scoreboards ship on the Waveshare ESP32-S3-RGB-Matrix. moonhub75 is the
    # DIY pinout.
    ap.add_argument("--variant", default="waveshare",
                    choices=["waveshare", "moonhub75"])
    ap.add_argument("--port", help="serial port, for one board only (default: find the Espressif USB device "
                    "for each unit)")
    ap.add_argument("--baud", type=int, default=460800)
    ap.add_argument("--out", type=Path, default=Path("factory"), help="log, labels and downloads (default: factory/)")
    ap.add_argument("--count", type=int, default=0, help="stop after this many units (default: until you quit)")
    ap.add_argument("--shape", default="128x64", choices=list(SHAPES),
                    help="the panels each unit drives, saved as the size Factory Reset comes back to "
                    "(default 128x64, one 128x64 panel or two 64x64 side by side)")
    ap.add_argument("--no-erase", action="store_true", help="skip the full erase (keeps old settings)")
    ap.add_argument("--old-map", action="store_true",
                    help="flash a Waveshare image built before the storage area (refused without this). "
                    "Firmware that old doesn't report its size, so the unit gets no label")
    ap.add_argument("--boot-check", type=int, default=20, metavar="SECONDS",
                    help="watch the boot log this long for the firmware version, 0 to skip")
    ap.add_argument("--qc-wait", type=int, default=120, metavar="SECONDS",
                    help="after QC starts, wait this long for the button press and then ask about the colors; "
                    "0 writes the label without waiting (default 120, QC's own timeout)")
    ap.add_argument("--print-cmd", metavar="CMD",
                    help='print each label with this command, {label} standing for its path, e.g. "lp {label}"')
    ap.add_argument("--dry-run", action="store_true", help="print the esptool commands, touch no board")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()

    if args.selftest:
        selftest()
        return 0
    if not args.release and not args.image:
        ap.error("pass --release or --image")

    if args.release:
        if args.dry_run:
            image = args.out / "firmware" / release_asset(args.release, args.variant)
        else:
            image = fetch_release(args.release, args.variant, args.out / "firmware")
        version = version_from(args.release)
    else:
        image = args.image
        version = version_from(image.name)

    image_sha = ""
    nvs_at = None
    if image.exists():
        data = image.read_bytes()
        problem = check_image(data)
        if problem:
            print(f"{image}: {problem}", file=sys.stderr)
            return 1
        built_for, built_version = image_info(data)
        if built_for and built_for != args.variant:
            print(f"{image}: built for {built_for}, not {args.variant}. Pass --variant {built_for} "
                  "if that's right.", file=sys.stderr)
            return 1
        version = built_version or version
        nvs_at = nvs_offset(data)
        if nvs_at is None:
            print(f"{image}: no NVS partition in its partition table", file=sys.stderr)
            return 1
        # A unit flashed over USB keeps this table for good: updates over Wi-Fi write only the app.
        if args.variant == "waveshare" and not has_storage(data) and not args.old_map:
            print(f"{image}: built before the Waveshare storage area, so this unit would ship without it. "
                  "Use a newer release, or pass --old-map to flash it anyway, with no label.", file=sys.stderr)
            return 1
        image_sha = hashlib.sha256(data).hexdigest()
        print(f"Image {image} ({len(data)} bytes, {built_for or 'unknown pinout'} "
              f"v{version or '?'}, sha256 {image_sha[:16]})")
    elif not (args.dry_run and args.release):
        print(f"{image}: not found", file=sys.stderr)
        return 1
    args.out.mkdir(parents=True, exist_ok=True)

    qc_flag = None
    if args.no_erase:
        print("No QC flag and no built-as shape: --no-erase keeps the old settings, and both only go on an "
              "erased panel.")
    else:
        if nvs_at is None:  # a dry run with no image: ESPHome's 16MB layout
            nvs_at = 0xF90000
        flag_file = args.out / "qc_flag.bin"
        flag_file.write_bytes(qc_flag_page(args.shape))
        qc_flag = (nvs_at, flag_file)
        print(f"QC flag and built-as shape {args.shape}: {flag_file} at {hex(nvs_at)}, so each panel boots "
              "into QC")

    done = 0
    while not args.count or done < args.count:
        reply = input(f"\nPlug in controller {done + 1} (or close it in the jig) and press Enter (q to stop): ")
        reply = reply.strip().lower()
        if reply == "q":
            break
        try:
            flash_one(args, image, image_sha, version, args.out, qc_flag)
            done += 1
        except (RuntimeError, OSError) as e:
            print(f"FAILED: {e}")
    verb = "would be flashed (dry run)" if args.dry_run else "flashed this run"
    print(f"\n{done} {verb}. Log: {args.out / 'log.csv'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
