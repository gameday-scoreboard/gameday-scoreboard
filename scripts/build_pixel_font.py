#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""Writes components/gameday/pixel_font.h: the printable ASCII glyphs of the
panel's Spleen 5x8, 6x12 and 8x16 fonts as bits, for a page that paints its
text into a canvas (the golf and UFC pages) instead of putting labels over it.

    python3 scripts/build_pixel_font.py firmware/fonts/spleen-5x8.bdf spleen-6x12.bdf spleen-8x16.bdf

The 5x8 font is the repo's own (firmware/fonts/spleen-5x8.bdf); the 6x12 and
8x16 are Spleen 2.1.0's,
https://github.com/fcambus/spleen/raw/refs/tags/2.1.0/spleen-6x12.bdf and
.../spleen-8x16.bdf, the ones ESPHome builds the panel's spleen_12 and
spleen_16 from.
"""
import sys
from pathlib import Path

FIRST, LAST = 32, 126


def glyphs(path, w, h):
    """Each glyph from FIRST to LAST as h rows, the left pixel in bit 7."""
    out = {}
    code = None
    rows = None
    for line in Path(path).read_text(encoding="latin-1").splitlines():
        if line.startswith("ENCODING "):
            code = int(line.split()[1])
        elif line.startswith("BBX "):
            bw, bh = int(line.split()[1]), int(line.split()[2])
            if (bw, bh) != (w, h):
                raise SystemExit(f"{path}: glyph {code} is {bw}x{bh}, not {w}x{h}")
        elif line == "BITMAP":
            rows = []
        elif line == "ENDCHAR":
            if code is not None and FIRST <= code <= LAST:
                out[code] = rows
            rows = None
        elif rows is not None:
            rows.append(int(line, 16) & 0xFF)
    missing = [c for c in range(FIRST, LAST + 1) if c not in out]
    if missing:
        raise SystemExit(f"{path}: no glyph for {missing}")
    return [out[c] for c in range(FIRST, LAST + 1)]


def table(name, rows_per, gl):
    lines = [f"inline constexpr uint8_t {name}[{LAST - FIRST + 1}][{rows_per}] = {{"]
    for i, g in enumerate(gl):
        ch = chr(FIRST + i)
        shown = {" ": "space", "\\": "backslash", "'": "quote"}.get(ch, ch)
        lines.append("    {" + ", ".join(f"0x{b:02X}" for b in g) + f"}},  // {shown}")
    lines.append("};")
    return "\n".join(lines)


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    f8 = glyphs(sys.argv[1], 5, 8)
    f12 = glyphs(sys.argv[2], 6, 12)
    f16 = glyphs(sys.argv[3], 8, 16)
    head = """// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Written by scripts/build_pixel_font.py; don't edit by hand.
//
// The printable ASCII glyphs (32 to 126) of the panel's Spleen 5x8, 6x12 and
// 8x16 fonts as bits, one byte a row with the left pixel in bit 7, for a page
// that paints its text into its canvas (golf_page.h, ufc_page.h) instead of
// putting labels over it. Spleen: Copyright (c) 2018-2024, Frederic Cambus, BSD
// 2-Clause (firmware/fonts/spleen-5x8.bdf carries the full licence).
#pragma once

#include <cstdint>

namespace espn {

constexpr char kPixelFontFirst = 32;
constexpr char kPixelFontLast = 126;
"""
    body = table("kSpleen5x8", 8, f8) + "\n\n" + table("kSpleen6x12", 12, f12) + "\n\n" + table("kSpleen8x16", 16, f16)
    out = Path(__file__).resolve().parent.parent / "components" / "gameday" / "pixel_font.h"
    out.write_text(head + "\n" + body + "\n\n}  // namespace espn\n")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
