#!/usr/bin/env python3
"""Play into the unit's AUX IN: the audio interface's outputs 1-2 are cabled to it (the user,
2026-11-23), so a WAV or a tone played here is what Shuttle's AUX hears (looper, aux). The
counterpart of listen.py (which records the unit on inputs 1-2). Outputs 3-4 stay silent.

    aux_play.py FILE.WAV [--gain DB]               the file, converted by sox to the device's form
    aux_play.py --tone HZ --seconds S [--db DB]    a sine (default -20 dBFS)
    aux_play.py --tone HZ_L,HZ_R ...               a sine on each side: a fault in one channel, or
                                                   a channel swap, shows (looper_aux, 2026-11-24)

A test tone's period should never divide the 64-frame block (750, 375, 1500 Hz do): every block
would then begin at the same point of the wave, and a fault tied to the block grid would look
constant or vanish. Odd frequencies (543.2109 Hz) drift through every phase.
    aux_play.py ... --delay S                      start after S seconds (the caller arms first)

AUX is heard through the unit (the looper's `input`), so what is played reaches its outputs, and
a person's headphones: keep tests short and moderate (the default -20 dBFS).
Run in the background beside listen.py to record what came back: AUX -> Shuttle -> inputs 1-2."""
import argparse
import os
import subprocess
import sys
import time

DEVICE = os.environ.get("AUX_DEVICE", "hw:CARD=U192k,DEV=0")
CHANNELS = 4                                # the UMC404HD's outputs; 1-2 to AUX IN


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav", nargs="?")
    ap.add_argument("--tone", help="HZ, or HZ_L,HZ_R")
    ap.add_argument("--seconds", type=float, default=2.0)
    ap.add_argument("--db", type=float, default=-20.0)
    ap.add_argument("--gain", type=float, default=0.0)
    ap.add_argument("--delay", type=float, default=0.0)
    a = ap.parse_args()
    if not a.wav and not a.tone:
        raise SystemExit(__doc__)
    if a.tone:
        src = ["-r", "48000", "-c", "2", "-n"]
        hz = a.tone.split(",")
        fx = ["synth", str(a.seconds), "sine", hz[0], "sine", hz[-1], "gain", str(a.db)]
    else:
        src, fx = [a.wav], ["gain", str(a.gain)]
    # to 48 kHz, 32-bit, channels 1 2 of the file (mono: on both) and silence on 3-4
    sox = ["sox", "-q"] + src + ["-t", "raw", "-e", "signed", "-b", "32", "-L", "-r", "48000", "-"] + fx
    sox += ["remix", "1", "2" if a.tone or _channels(a.wav) > 1 else "1", "0", "0"]
    if a.delay:
        time.sleep(a.delay)
    p = subprocess.Popen(sox, stdout=subprocess.PIPE)
    r = subprocess.run(["aplay", "-q", "-D", DEVICE, "-t", "raw", "-f", "S32_LE", "-r", "48000",
                        "-c", str(CHANNELS)], stdin=p.stdout)
    p.wait()
    sys.exit(r.returncode or p.returncode)


def _channels(path):
    out = subprocess.run(["soxi", "-c", path], capture_output=True, text=True).stdout
    return int(out) if out.strip().isdigit() else 1


if __name__ == "__main__":
    main()
