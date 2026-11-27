#!/usr/bin/env python3
"""Put a sample in the running Shuttle's pool over USB MIDI SysEx, for testing the sample modules
when the stick can't be in the unit (it is out while the computer is on USB). A lab tool, not a
player's feature: nothing is written to a disk, and the sample goes when the unit is turned off
(or with a song that doesn't use it).

    sendsample.py FILE.WAV [NAME]

sox converts it to 48 kHz 16-bit first (mono stays mono, more than two channels become two).
Then it is on SOURCE's list as "NAME xx" (NAME up to 8 letters, the file's name by default).
Shuttle's side: app/labsample.h."""
import os
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sendapp

RAM, BEGIN, END = 9, 0x19, 0x1A
WINDOW = 2                                  # chunks on the way, as sendfont.py


def convert(path):
    """(channels, frames, the frames as 16-bit little-endian)"""
    info = subprocess.run(["soxi", "-c", path], capture_output=True, text=True)
    if info.returncode:
        raise SystemExit("sox can't read %s: %s" % (path, info.stderr.strip()))
    ch = 1 if int(info.stdout) == 1 else 2
    raw = subprocess.run(["sox", path, "-t", "raw", "-e", "signed", "-b", "16", "-L", "-r", "48000",
                          "-c", str(ch), "-"], capture_output=True, check=True).stdout
    return ch, len(raw) // (2 * ch), raw


def chunk(seq, data):
    return sendapp.message(RAM, bytes([seq & 0x7F, seq >> 7 & 0x7F]) + sendapp.encode7(data))


def send(port, path, name, quiet=False):
    """the WAV at path into Shuttle's pool over port, as name: its name on SOURCE's list"""
    name = "".join(c for c in name if 32 <= ord(c) < 127 and c != " ")[:8] or "lab"
    ch, frames, raw = convert(path)
    n = (len(raw) + 511) // 512
    if n >= 1 << 14:
        raise SystemExit("too long: %.1f s, 87 s mono or 43 s stereo is the most" % (frames / 48000))
    f = [frames >> s & 0x7F for s in (0, 7, 14, 21)]
    port.send(sendapp.message(BEGIN, bytes([ch] + f) + name.encode()))
    r = port.reply(2.0)
    if not r or r[0] != sendapp.ACK:
        raise SystemExit("refused: %s" % (bytes(r[1:]).decode(errors="replace") if r else "no answer (Shuttle running?)"))
    t0 = time.time()
    sent = done = 0
    while done < n:
        while sent < n and sent - done < WINDOW:
            port.send(chunk(sent, raw[sent * 512:(sent + 1) * 512]))
            sent += 1
        r = port.reply(3.0)
        if not r or r[0] != sendapp.ACK or len(r) < 3 or (r[1] | r[2] << 7) != done:
            raise SystemExit("lost at chunk %d: send it again" % done)
        done += 1
        if done % 256 == 0 and not quiet:
            print("\r%d / %d KB" % (done >> 1, n >> 1), end="", flush=True)
    port.send(sendapp.message(END))
    r = port.reply(2.0)
    if not r or r[0] != sendapp.HELLO:
        raise SystemExit("not taken: %s" % (bytes(r[1:]).decode(errors="replace") if r else "no answer"))
    pool = bytes(r[1:]).decode(errors="replace")
    if not quiet:
        print("\n%s: %d frames, %s, %.1f s to send; on SOURCE's list as \"%s\""
              % (os.path.basename(path), frames, "stereo" if ch == 2 else "mono", time.time() - t0, pool))
    return pool


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    path = sys.argv[1]
    name = sys.argv[2] if len(sys.argv) == 3 else os.path.splitext(os.path.basename(path))[0]
    send(sendapp.Port(sendapp.find_device()), path, name)


if __name__ == "__main__":
    main()
