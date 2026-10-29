#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Pack a loadable module (msdk/module.h) from three links of it at different bases.

The module's image is position dependent only through absolute addresses of its own
code and data: 32-bit words (pointers in tables, the descriptor) and MVKL/MVKH pairs in
the code. Linked at bases A and B (both 64 KB aligned), the images differ exactly at
those places: a word that differs by B-A is an absolute word, an MVKH whose constant
differs by (B-A)>>16 the high half of an address (MVKL never differs: 64 KB alignment).
Anything else is an error (a PC-relative call out of the module, DP-relative data...).
The third link, at C, is the check: image A relocated to C must equal image C.

The file is format 2: the image and the relocations as one LZ4 block (hako/tools/hako/lz4.py; the header's
last word its length), decoded by Shuttle as it reads the disk (msdk/modpack.h), the CRC the
unpacked bytes'. MKMOD_PLAIN=1 writes format 1, as before 2026-11-11.

    mkmod.py A.out B.out C.out NAME.MOD
"""
import os
import struct
import sys
import zlib

import subprocess

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "hako", "tools"))
from hako import appfile, lz4  # noqa: E402

NM = os.path.join(os.environ.get("HAKO_GCC", os.path.join(ROOT, "hako", "third_party", "tic6x")), "bin", "tic6x-elf-nm")


def segments(elf):
    return appfile.elf_segments(elf)[1]


def symbols(elf):
    out = subprocess.run([NM, elf], capture_output=True, text=True, check=True).stdout
    return {p[2]: int(p[0], 16) for p in (l.split() for l in out.splitlines()) if len(p) == 3}

ABS32, MVKH = 0, 1
MAGIC = 0x646F6D65


def image(elf):
    segs = segments(elf)
    lo = min(s["addr"] for s in segs)
    hi = max(s["addr"] + len(s["data"]) for s in segs)
    img = bytearray(hi - lo)
    for s in segs:
        img[s["addr"] - lo:s["addr"] - lo + len(s["data"])] = s["data"]
    while len(img) % 4:
        img.append(0)
    return lo, img


def near_sections(elf):
    """Sections a module must not have: DP-relative ones (B14 would be the host's), and
    static constructors and C auto-init tables (nothing runs them: create() does the work)."""
    b = open(elf, "rb").read()
    shoff, = struct.unpack_from("<I", b, 32)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", b, 46)
    stroff = struct.unpack_from("<10I", b, shoff + shstrndx * shentsize)[4]
    bad = []
    for i in range(shnum):
        name, typ, flags, addr, off, size = struct.unpack_from("<6I", b, shoff + i * shentsize)
        n = b[stroff + name:b.index(b"\0", stroff + name)].decode()
        if n in (".bss", ".neardata", ".rodata", ".init_array", ".pinit", ".cinit") and size:
            bad.append("%s (%d bytes)" % (n, size))
    return bad


def b14_uses(elf):
    """Instructions that use B14, the host app's data page: a module's code must not. GCC's
    module.ld folds .neardata and .bss into far sections, so near_sections() can't see code
    built without -msdata=none; the code itself shows it. Needs GNU objdump for C6x
    (tools/build-gcc-tic6x.sh); without it the check is left out."""
    import re
    import subprocess
    objdump = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "third_party",
                           "tic6x", "bin", "tic6x-elf-objdump")
    if not os.path.exists(objdump):
        return []
    out = subprocess.run([objdump, "-d", elf], capture_output=True, text=True, check=True).stdout
    # B14 as a base: a load or store through it, or an address made from it (ADDAB/H/W/D).
    # Not B14 alone: TI's compiler may use it as a spare register (chiptune: a spill), which
    # is a register, not the host's data
    dp = re.compile(r"\*[+-]*b14\b|\badda[bhwd]\s+\S+\s+b14,")
    insn = re.compile(r"^\s*[0-9a-f]+:\t[0-9a-f]{8} \t(.*)")     # "addr:\tword \tthe instruction"
    return [m.group(1).strip() for m in map(insn.match, out.splitlines())
            if m and dp.search(m.group(1))]


def is_mvkh(w):
    return (w & 0x7C) == 0x68               # MVK-family (bits 5-2 = 1010), h = 1


def relocations(a, img_a, b, img_b):
    d = (b - a) & 0xFFFFFFFF
    out = []
    if len(img_a) != len(img_b):
        raise SystemExit("the two links differ in size: %d, %d" % (len(img_a), len(img_b)))
    for off in range(0, len(img_a), 4):
        wa, = struct.unpack_from("<I", img_a, off)
        wb, = struct.unpack_from("<I", img_b, off)
        if wa == wb:
            continue
        if (wb - wa) & 0xFFFFFFFF == d:
            out.append((off, ABS32))
        elif is_mvkh(wa) and (wa ^ wb) & ~(0xFFFF << 7) == 0 and \
                ((wb >> 7) - (wa >> 7)) & 0xFFFF == (d >> 16) & 0xFFFF:
            out.append((off, MVKH))
        else:
            raise SystemExit("offset 0x%x: %08x / %08x is neither an address nor an MVKH "
                             "(a call out of the module? DP-relative data?)" % (off, wa, wb))
    return out


def relocate(img, relocs, frm, to):
    img = bytearray(img)
    d = (to - frm) & 0xFFFFFFFF
    for off, typ in relocs:
        w, = struct.unpack_from("<I", img, off)
        if typ == ABS32:
            w = (w + d) & 0xFFFFFFFF
        else:
            cst = ((w >> 7) + (d >> 16)) & 0xFFFF
            w = (w & ~(0xFFFF << 7)) | cst << 7
        struct.pack_into("<I", img, off, w)
    return img


def main(argv):
    if len(argv) != 4:
        raise SystemExit(__doc__)
    ea, eb, ec, out = argv
    (a, img_a), (b, img_b), (c, img_c) = image(ea), image(eb), image(ec)
    for base in a, b, c:
        if base & 0xFFFF:
            raise SystemExit("base 0x%08x is not 64 KB aligned" % base)
    bad = near_sections(ea)
    if bad:
        raise SystemExit("not allowed in a module: %s (DP-relative data: compile with "
                         "--mem_model:data=far; static constructors: do the work in create())"
                         % ", ".join(bad))
    uses = b14_uses(ea)
    if uses:
        raise SystemExit("B14 used (the host's data page; GCC: -msdata=none): %d instructions, "
                         "the first: %s" % (len(uses), uses[0]))
    relocs = relocations(a, img_a, b, img_b)
    if relocate(img_a, relocs, a, c) != img_c:
        raise SystemExit("relocating to 0x%08x does not give the image linked there" % c)
    desc = symbols(ea)["module_desc"] - a
    magic, abi, kind = struct.unpack_from("<3I", img_a, desc)
    if magic != MAGIC:
        raise SystemExit("module_desc does not start with MOD_MAGIC")
    rel = b"".join(struct.pack("<I", off | typ << 30) for off, typ in relocs)
    crc = zlib.crc32(bytes(img_a) + rel) & 0xFFFFFFFF
    body = bytes(img_a) + rel
    if os.environ.get("MKMOD_PLAIN"):
        fmt, data = 1, body
    else:
        fmt, data = 2, lz4.compress(body)
        if lz4.decompress(data, len(body)) != body:
            raise SystemExit("lz4: the block does not come back as it went in")
    hdr = struct.pack("<8I", MAGIC, fmt, len(img_a), desc, len(relocs), crc, a, len(data) if fmt == 2 else 0)
    with open(out, "wb") as f:
        f.write(hdr + data)
    name = img_a[desc + 12:desc + 28].split(b"\0")[0].decode()
    print("wrote %s: %s, kind %d, ABI %d.%d, %d bytes, %d relocations (%d MVKH), checked at 0x%08x; %d on the disk"
          % (out, name, kind, abi >> 8, abi & 255, len(img_a), len(relocs), sum(t for _, t in relocs), c, 32 + len(data)))


if __name__ == "__main__":
    main(sys.argv[1:])
