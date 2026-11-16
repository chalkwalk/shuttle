"""A SoundFont 2 read whole into lists, and written back (tools/shrinkfont.py). Modulators are
kept as read; tsf (modules/gm) ignores them."""
import struct

import numpy as np

GEN_INSTRUMENT, GEN_KEYRANGE, GEN_VELRANGE, GEN_SAMPLEID, GEN_MODES = 41, 43, 44, 53, 54
GEN_PAN = 17
# sample offsets (in sample points), fine and coarse (x 32768)
OFFSETS = {0: 4, 1: 12, 2: 45, 3: 50}   # fine: its coarse


class Zone:
    def __init__(self, gens, mods):
        self.gens = gens                    # [(op, raw 16-bit amount)], in order
        self.mods = mods                    # [10-byte records]

    def get(self, op, default=None):
        for o, a in self.gens:
            if o == op:
                return a
        return default

    def set(self, op, amount):
        for i, (o, a) in enumerate(self.gens):
            if o == op:
                self.gens[i] = (op, amount)
                return
        # keyRange first, velRange next, sampleID/instrument last (the spec's order)
        if op == GEN_KEYRANGE:
            self.gens.insert(0, (op, amount))
        elif op == GEN_VELRANGE:
            self.gens.insert(1 if self.gens and self.gens[0][0] == GEN_KEYRANGE else 0, (op, amount))
        elif self.gens and self.gens[-1][0] in (GEN_SAMPLEID, GEN_INSTRUMENT):
            self.gens.insert(len(self.gens) - 1, (op, amount))
        else:
            self.gens.append((op, amount))

    def drop(self, op):
        self.gens = [(o, a) for o, a in self.gens if o != op]


class Item:                                 # a preset or an instrument
    def __init__(self, name, zones, preset=0, bank=0, extra=b""):
        self.name, self.zones, self.preset, self.bank, self.extra = name, zones, preset, bank, extra


class Sample:
    def __init__(self, name, data, ls, le, rate, pitch, corr, link, typ):
        self.name, self.data, self.ls, self.le = name, data, ls, le
        self.rate, self.pitch, self.corr, self.link, self.type = rate, pitch, corr, link, typ


def lo_hi(amount):
    return amount & 0xFF, amount >> 8


def chunks(b, off, end):
    while off + 8 <= end:
        cid, n = b[off:off + 4], struct.unpack_from("<I", b, off + 4)[0]
        yield cid, off + 8, n
        off += 8 + n + (n & 1)


def read(path):
    b = open(path, "rb").read()
    info, smpl, pd = [], None, {}
    for cid, o, n in chunks(b, 12, len(b)):
        if cid != b"LIST":
            continue
        kind = b[o:o + 4]
        for c2, o2, n2 in chunks(b, o + 4, o + n):
            if kind == b"INFO":
                info.append((c2, b[o2:o2 + n2]))
            elif kind == b"sdta" and c2 == b"smpl":
                smpl = np.frombuffer(b, "<i2", n2 // 2, o2)
            elif kind == b"pdta":
                pd[c2.decode()] = b[o2:o2 + n2]

    def recs(name, size):
        d = pd[name]
        return [d[i:i + size] for i in range(0, len(d), size)]

    def items(hdr, hsize, bag, gen, mod, is_preset):
        hs, bags = recs(hdr, hsize), [struct.unpack("<HH", r) for r in recs(bag, 4)]
        gens = [struct.unpack("<Hh", r) for r in recs(gen, 4)]
        gens = [(o, a & 0xFFFF) for o, a in gens]
        mods = recs(mod, 10)
        out = []
        for i in range(len(hs) - 1):
            name = hs[i][:20].split(b"\0")[0]
            if is_preset:
                preset, bank, bi = struct.unpack_from("<HHH", hs[i], 20)
                bj = struct.unpack_from("<H", hs[i + 1], 24)[0]
                extra = hs[i][26:38]
            else:
                bi = struct.unpack_from("<H", hs[i], 20)[0]
                bj = struct.unpack_from("<H", hs[i + 1], 20)[0]
                preset = bank = 0
                extra = b""
            zones = [Zone(list(gens[bags[z][0]:bags[z + 1][0]]), mods[bags[z][1]:bags[z + 1][1]])
                     for z in range(bi, bj)]
            out.append(Item(name, zones, preset, bank, extra))
        return out

    presets = items("phdr", 38, "pbag", "pgen", "pmod", True)
    insts = items("inst", 22, "ibag", "igen", "imod", False)
    samples = []
    for r in recs("shdr", 46)[:-1]:
        name = r[:20].split(b"\0")[0]
        s, e, ls, le, rate, pitch, corr, link, typ = struct.unpack_from("<IIIIIBbHH", r, 20)
        samples.append(Sample(name, smpl[s:e].copy(), ls - s, le - s, rate, pitch, corr, link, typ))
    return info, presets, insts, samples


def _chunk(cid, data):
    return cid + struct.pack("<I", len(data)) + data + (b"\0" if len(data) & 1 else b"")


def write(path, info, presets, insts, samples):
    def hydra(items, is_preset):
        hdr, bag, gen, mod = b"", b"", b"", b""
        nb = ng = nm = 0
        for it in items:
            name = it.name[:19].ljust(20, b"\0")
            hdr += name + (struct.pack("<HHH", it.preset, it.bank, nb) + it.extra if is_preset
                           else struct.pack("<H", nb))
            for z in it.zones:
                bag += struct.pack("<HH", ng, nm)
                for o, a in z.gens:
                    gen += struct.pack("<HH", o, a & 0xFFFF)
                for m in z.mods:
                    mod += m
                nb += 1
                ng += len(z.gens)
                nm += len(z.mods)
        end = (b"EOP" if is_preset else b"EOI").ljust(20, b"\0")
        hdr += end + (struct.pack("<HHH", 0, 0, nb) + b"\0" * 12 if is_preset else struct.pack("<H", nb))
        bag += struct.pack("<HH", ng, nm)
        gen += b"\0" * 4
        mod += b"\0" * 10
        return hdr, bag, mod, gen

    data, shdr, at = [], b"", 0
    for s in samples:
        d = np.asarray(s.data, "<i2")
        data.append(d)
        data.append(np.zeros(46, "<i2"))
        shdr += s.name[:19].ljust(20, b"\0") + struct.pack(
            "<IIIIIBbHH", at, at + len(d), at + s.ls, at + s.le, s.rate, s.pitch, s.corr, s.link, s.type)
        at += len(d) + 46
    shdr += b"EOS".ljust(20, b"\0") + b"\0" * 26
    smpl = np.concatenate(data).tobytes() if data else b""
    ph, pb, pm, pg = hydra(presets, True)
    ih, ib, im, ig = hydra(insts, False)
    body = b"sfbk"
    body += _chunk(b"LIST", b"INFO" + b"".join(_chunk(c, d) for c, d in info))
    body += _chunk(b"LIST", b"sdta" + _chunk(b"smpl", smpl))
    body += _chunk(b"LIST", b"pdta" + _chunk(b"phdr", ph) + _chunk(b"pbag", pb) + _chunk(b"pmod", pm) +
                   _chunk(b"pgen", pg) + _chunk(b"inst", ih) + _chunk(b"ibag", ib) + _chunk(b"imod", im) +
                   _chunk(b"igen", ig) + _chunk(b"shdr", shdr))
    open(path, "wb").write(_chunk(b"RIFF", body))
