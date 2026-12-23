"""A firmware build's rodata doesn't end where it stops the panel booting.

With rodata in PSRAM (CONFIG_SPIRAM_RODATA, CONFIG_SPIRAM_FETCH_INSTRUCTIONS)
and CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION, ESP-IDF's startup adds the
slack between _rodata_reserved_end and the next 64 KiB MMU page to the heap as
a region of its own (esp_psram_extram_add_to_heap_allocator). How that goes
depends only on the slack's size:

  refused  too small for the heap's header or TLSF's control block, so
           multi_heap_register gives up quietly and the panel boots
  crash    big enough for the control block but not for a pool, so
           tlsf_add_pool calls printf to complain; that early in boot
           newlib's locks aren't set up, the printf faults
           (LoadProhibited) and an updated panel rolls back
  heap     a working region; the panel boots

The crash sizes are a band a few bytes wide, and which build lands in it is
down to the image's layout alone, so any change can. This reads the ELF,
works the slack through the same steps as ESP-IDF 5.5's multi_heap_register,
tlsf_create and tlsf_add_pool (heap/multi_heap.c, heap/tlsf/tlsf.c), and
fails a build that would crash. Moving rodata by a few bytes (any change to
strings or tables) clears it.

The ESP32-S3 has separate instruction and data address spaces
(SOC_MMU_DI_VADDR_SHARED is unset), so ESP-IDF never adds the instruction
slack; it's printed, not checked.

The steps are ESP-IDF 5.5's. ESP-IDF 6.1.1 (ESPHome 2026.12) has the same
heap/multi_heap.c, heap/tlsf/tlsf.c, TLSF and multi_heap headers and PSRAM
gap code (mmu_psram_flash.c, esp_psram_extram_add_to_heap_allocator), byte
for byte, and the ESP32-S3 doesn't use the ROM's TLSF, so 6.1 follows the
same steps. 6.1 builds use picolibc, not newlib; the crash band still fails,
since tlsf_add_pool makes the same early printf, though no panel has booted
a build in the band on picolibc to show what it does. A build on another
ESP-IDF fails until someone reads those three functions in it and adds the
version to CHECKED.

CI's Build job runs it for every board.

  python3 scripts/psram_gap_check.py <firmware.elf>
      e.g. firmware/.esphome/build/gameday-waveshare/.pioenvs/gameday-waveshare/firmware.elf
  python3 scripts/psram_gap_check.py --selftest
"""

import re
import struct
import sys
from pathlib import Path

PAGE = 0x10000                      # CONFIG_MMU_PAGE_SIZE
CHECKED = ("5.5", "6.1")           # ESP-IDF major.minor whose heap code this follows

# 32-bit ESP-IDF 5.5 and 6.1, heap poisoning off (our sdkconfig).
HEAP_T = 20                         # multi_heap.c heap_t: lock, three size_t, heap_data
CONTROL_T = 36                      # tlsf control_t: block_null (16), bitfields, size, fl_bitmap, two pointers
BLOCK_SIZE_MIN = 12                 # sizeof(block_header_t) - sizeof(block_header_t *)
POOL_OVERHEAD = 8                   # tlsf_pool_overhead(): 2 * block_header_overhead
ALIGN = 4                           # ALIGN_SIZE


def region(gap):
    """What ESP-IDF's startup does with `gap` bytes of slack: (outcome, detail).

    gap counts from _rodata_reserved_end to the page edge; the region itself
    starts at that address rounded up to 4 (mmu_psram_flash.c)."""
    if gap == 0:
        return "none", "rodata ends on a page edge, so there is no region"
    size = gap - gap % ALIGN
    if size < HEAP_T:
        return "refused", f"{size} B region is smaller than the heap header"
    tlsf = size - HEAP_T
    if tlsf < CONTROL_T:
        return "refused", f"{tlsf} B left after the heap header is smaller than TLSF's control_t"
    # control_construct(): the first and second level lists TLSF sizes for this pool.
    fl_index_max = tlsf.bit_length()
    sl_log2 = 3 if tlsf <= 16 * 1024 else 4 if tlsf <= 256 * 1024 else 5
    fl_count = fl_index_max - (sl_log2 + 2) + 1
    control = CONTROL_T + 4 * fl_count + 4 * fl_count * (1 << sl_log2)
    if tlsf < control + BLOCK_SIZE_MIN:
        return "refused", f"{tlsf} B is under TLSF's {control} B control block plus a minimum block"
    # tlsf_add_pool() on what's left after the control block.
    pool = tlsf - control - POOL_OVERHEAD
    pool -= pool % ALIGN
    if pool < BLOCK_SIZE_MIN:
        return "crash", (f"{tlsf} B passes TLSF's {control} B control block but leaves a {pool} B pool, "
                         f"under the {BLOCK_SIZE_MIN} B minimum, so tlsf_add_pool calls printf at boot")
    return "heap", f"{pool} B pool"


def sections(elf):
    """[(name, type, addr, offset, size, link)] from a little-endian ELF32."""
    if elf[:4] != b"\x7fELF" or elf[4] != 1:
        raise ValueError("not a 32-bit ELF")
    shoff, = struct.unpack_from("<I", elf, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", elf, 0x2E)
    raw = [struct.unpack_from("<IIIIIIII", elf, shoff + i * shentsize) for i in range(shnum)]
    names = raw[shstrndx][4]

    def name(at):
        return elf[names + at:elf.index(b"\x00", names + at)].decode()
    return [(name(r[0]), r[1], r[3], r[4], r[5], r[6]) for r in raw]


def symbols(elf, secs, wanted):
    """{name: value} for the wanted names, from .symtab."""
    found = {}
    for _name, kind, _addr, off, size, link in secs:
        if kind != 2:                                   # SHT_SYMTAB
            continue
        strtab = secs[link][3]
        for at in range(off, off + size, 16):
            st_name, value = struct.unpack_from("<II", elf, at)
            end = elf.index(b"\x00", strtab + st_name)
            n = elf[strtab + st_name:end].decode(errors="replace")
            if n in wanted:
                found[n] = value
    return found


def idf_version(elf, secs, app_desc):
    """esp_app_desc_t.idf_ver ("v5.5.5"), or None."""
    if app_desc is None:
        return None
    for _name, kind, addr, off, size, _link in secs:
        if kind == 1 and addr <= app_desc < addr + size:   # SHT_PROGBITS
            at = off + app_desc - addr + 112                # offsetof(esp_app_desc_t, idf_ver)
            return elf[at:at + 32].split(b"\x00")[0].decode(errors="replace") or None
    return None


def check(elf):
    """(lines to print, problems) for an ELF's bytes."""
    secs = sections(elf)
    syms = symbols(elf, secs, {"_rodata_reserved_end", "_instruction_reserved_end", "esp_app_desc"})
    if "_rodata_reserved_end" not in syms:
        return [], ["no _rodata_reserved_end symbol: not an ESP-IDF build for a PSRAM target, "
                    "or the linker script renamed it"]
    lines, problems = [], []
    idf = idf_version(elf, secs, syms.get("esp_app_desc"))
    m = re.match(r"v?(\d+\.\d+)", idf or "")
    if not m or m.group(1) not in CHECKED:
        problems.append(f"built with ESP-IDF {idf or '(version not found)'}, and this check follows "
                        f"ESP-IDF {' and '.join(CHECKED)}'s heap code. Read multi_heap_register_impl "
                        f"(heap/multi_heap.c), control_construct and tlsf_add_pool (heap/tlsf/tlsf.c) "
                        f"in the new version, update region() if they changed, and add it to CHECKED")
    end = syms["_rodata_reserved_end"]
    gap = -end % PAGE
    outcome, detail = region(gap)
    lines.append(f"ESP-IDF {idf}: rodata ends at 0x{end:08x}, {gap} B before the next 64 KiB page: "
                 f"{outcome} ({detail})")
    if "_instruction_reserved_end" in syms:
        lines.append(f"instructions end {-syms['_instruction_reserved_end'] % PAGE} B before their next "
                     "page (not added to the heap on the ESP32-S3)")
    if outcome == "crash":
        problems.append(f"this build won't boot: rodata ends {gap} B before a 64 KiB page, and {detail}. "
                        f"Move rodata by at least {ALIGN * 3} bytes (add or trim a string or table) "
                        "and build again")
    return lines, problems


def fake_elf(rodata_end, idf=b"v5.5.5", instr_end=0x42100000, app_desc=True):
    """A minimal ELF32 with the symbols and the app description check() reads."""
    desc = bytearray(256)
    desc[0:4] = struct.pack("<I", 0xABCD5432)
    desc[112:112 + len(idf)] = idf
    strtab = b"\x00_rodata_reserved_end\x00_instruction_reserved_end\x00esp_app_desc\x00"
    syms = [(0, 0), (1, rodata_end), (22, instr_end)] + ([(48, 0x3C000020)] if app_desc else [])
    symtab = b"".join(struct.pack("<IIIBBH", n, v, 0, 0, 0, 0) for n, v in syms)
    shstr = b"\x00.flash.appdesc\x00.symtab\x00.strtab\x00.shstrtab\x00"
    body = bytes(desc) + symtab + strtab + shstr
    at_desc = 52
    at_sym = at_desc + len(desc)
    at_str = at_sym + len(symtab)
    at_shstr = at_str + len(strtab)
    shoff = 52 + len(body)
    shdrs = [
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 2, 0x3C000020, at_desc, len(desc), 0, 0, 16, 0),
        (16, 2, 0, 0, at_sym, len(symtab), 3, 1, 4, 16),
        (24, 3, 0, 0, at_str, len(strtab), 0, 0, 1, 0),
        (32, 3, 0, 0, at_shstr, len(shstr), 0, 0, 1, 0),
    ]
    head = bytearray(52)
    head[0:6] = b"\x7fELF\x01\x01"
    struct.pack_into("<I", head, 0x20, shoff)
    struct.pack_into("<HHH", head, 0x2E, 40, len(shdrs), 4)
    return bytes(head) + body + b"".join(struct.pack("<10I", *s) for s in shdrs)


# Gaps measured on Waveshare builds of ESPHome 2026.11.2 (ESP-IDF 5.5.6), with
# what the panel did, and the edges of the band either side.
SELFTEST_REGIONS = {
    0: "none",
    56: "refused",     # booted
    208: "refused",
    211: "refused",
    212: "crash",
    216: "crash",      # crashed at boot twice, LoadProhibited in tlsf_add_pool's printf
    219: "crash",
    220: "heap",
    376: "heap",       # booted
    872: "heap",       # booted
    1512: "heap",      # booted
    2264: "heap",      # booted
    38712: "heap",
}

# name: (ELF, want problems that each start with these words)
SELFTEST = {
    "a 1,512 B gap passes": (fake_elf(0x3C31FA18), []),
    "a 216 B gap fails": (fake_elf(0x3C31FF28), ["this build won't boot"]),
    "an unaligned end in the band fails": (fake_elf(0x3C31FF2B), ["this build won't boot"]),
    "rodata ending on a page passes": (fake_elf(0x3C320000), []),
    "ESP-IDF 5.5.6 passes": (fake_elf(0x3C31FA18, idf=b"v5.5.6"), []),
    "ESP-IDF 6.0 fails until checked": (fake_elf(0x3C31FA18, idf=b"v6.0"), ["built with ESP-IDF v6.0"]),
    "ESP-IDF 6.1.1 passes": (fake_elf(0x3C31FA18, idf=b"v6.1.1"), []),
    "ESP-IDF 6.1.1 in the band fails": (fake_elf(0x3C31FF28, idf=b"v6.1.1"), ["this build won't boot"]),
    "ESP-IDF 6.2 fails until checked": (fake_elf(0x3C31FA18, idf=b"v6.2.0"), ["built with ESP-IDF v6.2.0"]),
    "no app description fails": (fake_elf(0x3C31FA18, app_desc=False), ["built with ESP-IDF (version"]),
}


def selftest():
    bad = 0
    for gap, want in SELFTEST_REGIONS.items():
        got = region(gap)[0]
        print(f"{'ok ' if got == want else 'BAD'}  {gap} B gap: {got} (want {want})")
        bad += got != want
    crash = [g for g in range(PAGE) if region(g)[0] == "crash"]
    ok = crash == list(range(212, 220))
    print(f"{'ok ' if ok else 'BAD'}  crash band over every gap: {crash}")
    bad += not ok
    for name, (elf, want) in SELFTEST.items():
        got = check(elf)[1]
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
    lines, problems = check(Path(sys.argv[1]).read_bytes())
    for line in lines:
        print(line)
    for p in problems:
        print(f"::error::{sys.argv[1]}: {p}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
