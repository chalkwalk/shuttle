#!/usr/bin/env python3
"""Send a soundfont into the running Shuttle's memory over USB MIDI SysEx, for modules/gm. Nothing
is written to the disk, and the font goes when the unit is turned off.

    sendfont.py FONT.sf2

Then choose gm on a VOICE (again, if it was already there): it takes the font as it loads.
The header goes last, so a font half sent is never used."""
import os
import struct
import sys
import time
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sendapp

RAM = 9
SIZE = 6 << 20
WINDOW = 2                                  # chunks on the way: 350 KB/s, 200 with one
MAGIC = 0x31464D47


def chunk(seq, data):
    return sendapp.message(RAM, bytes([seq & 0x7F, seq >> 7 & 0x7F]) + sendapp.encode7(data))


def put(port, seq, data):
    for _ in range(4):
        port.send(chunk(seq, data))
        r = port.reply(2.0)
        if r and r[0] == sendapp.ACK and len(r) >= 3 and (r[1] | r[2] << 7) == seq:
            return
    raise SystemExit("no answer at chunk %d: is Shuttle running?" % seq)


def main():
    font = open(sys.argv[1], "rb").read()
    if len(font) + 512 > SIZE:
        raise SystemExit("too big: %d bytes, %d is the room" % (len(font), SIZE - 512))
    port = sendapp.Port(sendapp.find_device())
    put(port, 0, bytes(512))                # no header until it is all there
    t0 = time.time()
    n = (len(font) + 511) // 512
    sent = done = 0
    while done < n:
        while sent < n and sent - done < WINDOW:
            port.send(chunk(sent + 1, font[sent * 512:(sent + 1) * 512]))
            sent += 1
        r = port.reply(3.0)
        if not r or r[0] != sendapp.ACK or len(r) < 3 or (r[1] | r[2] << 7) != done + 1:
            raise SystemExit("lost at chunk %d: send it again" % done)
        done += 1
        if done % 256 == 0:
            print("\r%d / %d KB" % (done >> 1, n >> 1), end="", flush=True)
    put(port, 0, struct.pack("<III", MAGIC, len(font), zlib.crc32(font)) + bytes(500))
    print("\nsent %d bytes in %.1f s" % (len(font), time.time() - t0))


if __name__ == "__main__":
    main()
