"""A firmware image trusts the roots in firmware/certs/trusted-roots.pem.

A panel reads scores and updates only from servers whose certificate leads to
a root in its own list, which ESP-IDF builds in. The file adds two of Let's
Encrypt's roots to that list (firmware/gameday-common.yaml says why). If the
option that adds them stopped working, the build would stay green, and panels
would find out on the day a server needs them, when no update can reach them.

The list keeps each root as its name and its public key, as plain bytes, so
this looks for both in the image and fails when:
  not the root  the file doesn't hold exactly the certificates below
  missing       the image's list lacks one of them

CI's Build job runs it for every board. It needs no network.

  python3 scripts/trusted_roots_check.py <image.bin>
      e.g. firmware/.esphome/build/gameday-waveshare/build/firmware.bin
  python3 scripts/trusted_roots_check.py --selftest
"""

import base64
import hashlib
import re
import struct
import sys
from pathlib import Path

PEM = Path(__file__).resolve().parent.parent / "firmware" / "certs" / "trusted-roots.pem"
# SHA-256 fingerprints, from Let's Encrypt's CP/CPS (v6.3).
ROOTS = {
    "e57b7e6f150c419102e8d5c055729ff967b9d1a829bf00cec89ca604ebf4a86f": "ISRG Root YR",
    "e14ffcad5b0025731006caa43a121a22d8e9700f4fb9cf852f02a708aa5d5666": "ISRG Root YE",
}
BLOCK = re.compile(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----", re.S)


def parts(der, at=0, end=None):
    """The pieces of a DER structure: [(tag, start, start of content, end)]."""
    out = []
    end = len(der) if end is None else end
    while at < end:
        body, n = at + 2, der[at + 1]
        if n & 0x80:
            body += n & 0x7F
            n = int.from_bytes(der[at + 2:body], "big")
        out.append((der[at], at, body, body + n))
        at = body + n
    return out


def entry(der):
    """A certificate as ESP-IDF's list keeps it (gen_crt_bundle.py): the two
    lengths, its subject and its public key."""
    cert = parts(der)[0]
    tbs = parts(der, cert[2], cert[3])[0]
    fields = [f for f in parts(der, tbs[2], tbs[3]) if f[0] != 0xA0]  # [0] is the version
    name, key = (der[f[1]:f[3]] for f in fields[4:6])  # after serial, algorithm, issuer, dates
    return struct.pack("<HH", len(name), len(key)) + name + key


def check(pem, image):
    """(names found, problems) for the file's text and an image's bytes."""
    ders = [base64.b64decode(b) for b in BLOCK.findall(pem)]
    have = {hashlib.sha256(d).hexdigest(): d for d in ders}
    problems = [f"not the root: firmware/certs/trusted-roots.pem lacks {name} (SHA-256 {sha})"
                for sha, name in ROOTS.items() if sha not in have]
    problems += [f"not the root: firmware/certs/trusted-roots.pem holds a certificate this check doesn't know, SHA-256 {sha}"
                 for sha in have if sha not in ROOTS]
    found = []
    for sha, name in ROOTS.items():
        if sha in have:
            if entry(have[sha]) in image:
                found.append(name)
            else:
                problems.append(f"missing: the image doesn't trust {name} (CONFIG_MBEDTLS_CUSTOM_CERTIFICATE_BUNDLE "
                                "in firmware/gameday-common.yaml)")
    return found, problems


def selftest():
    pem = PEM.read_text(encoding="utf-8")
    yr, ye = (entry(base64.b64decode(b)) for b in BLOCK.findall(pem))
    one = pem[:pem.index("-----END CERTIFICATE-----") + 25]
    changed = yr[:-9] + bytes([yr[-9] ^ 1]) + yr[-8:]
    cases = {  # name: (file, image, want problems that each start with these words)
        "both roots in the image pass": (pem, b"\xe9" + ye + yr + b"\x00", []),
        "an image without them fails twice": (pem, b"\xe9ISRG Root X1", ["missing", "missing"]),
        "an image with one fails": (pem, b"\xe9" + yr, ["missing"]),
        "a root with another key fails": (pem, b"\xe9" + ye + changed, ["missing"]),
        "a file that lost a root fails": (one, b"\xe9" + ye + yr, ["not the root"]),
        "a file with a certificate swapped fails": (
            one + "\n-----BEGIN CERTIFICATE-----\nMAA=\n-----END CERTIFICATE-----\n", b"\xe9" + ye + yr,
            ["not the root", "not the root"]),
    }
    bad = 0
    for name, (text, image, want) in cases.items():
        got = check(text, image)[1]
        ok = len(got) == len(want) and all(g.startswith(w) for g, w in zip(got, want))
        print(f"{'ok ' if ok else 'BAD'}  {name}: {got or 'no problems'}")
        bad += not ok
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    found, problems = check(PEM.read_text(encoding="utf-8"), Path(sys.argv[1]).read_bytes())
    for p in problems:
        print(f"::error::{sys.argv[1]}: {p}")
    if problems:
        return 1
    print(f"The image trusts {' and '.join(found)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
