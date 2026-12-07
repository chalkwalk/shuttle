# A better General MIDI font

Shuttle's `gm` VOICE plays General MIDI sounds from `SHUTTLE/GM.FNT`, and wavetable's acoustic banks
are made from the same file. The `GM.FNT` a release ships is Shuttle's own: 99,728 bytes, every
sample computed by `tools/tinygm.py`. It covers all 128 General MIDI programs and the drum kit, but
plainly, like a 1990s sound card. For recorded sounds, make a `GM.FNT` from a soundfont you choose.
None is shipped, because the good free ones are GPL and Shuttle is MIT.

## Where to get a soundfont

- **TimGM6mb** (6 MB, GPL): small, complete, and the one these numbers were measured with. Debian
  and Ubuntu package it as `timgm6mb-soundfont`, which installs
  `/usr/share/sounds/sf2/TimGM6mb.sf2`.
- Any General MIDI `.sf2`. A large font is shrunk to fit: the result is always a few MB at most.

## How to make it

On a computer with Python 3, numpy and `flac`, from a Shuttle checkout:

    python3 tools/makefont.py /usr/share/sounds/sf2/TimGM6mb.sf2 GM.FNT

It takes about 15 seconds. From TimGM6mb the result is 2,303,761 bytes.

## How to install it

Put it on the unit as `SHUTTLE/GM.FNT`, replacing the one there, in any of these ways:
- **By hand:** at the launcher's menu the unit is a USB disk. Copy `GM.FNT` into `SHUTTLE/`, then
  eject.
- **From a checkout:** `hako install GM.FNT --as SHUTTLE/GM.FNT`, with the launcher's menu showing.
- **From the browser:** Hako's sender page (`tools/web/sendapp.html` in Hako, served on
  localhost) installs a file you pick as `SHUTTLE/GM.FNT`.

Shuttle reads the font when it starts, so the new sounds come in at the next start.

## What it costs

Measured on a disk made like the unit's (8 MB, FAT16), with Hako's files and Shuttle's whole
release on it:

| | free on the disk |
|---|---|
| with Shuttle's own font | 2,866,176 bytes beside Sonicware's file in `STOCK/`; about 5.9 MB without it |
| with the TimGM6mb font | 662,528 bytes beside Sonicware's file in `STOCK/`; about 3.7 MB without it |

So the recorded font fits beside the stock synth's file, leaving about 650 KB, enough for songs
but not for many other apps. Your songs are small (a few KB each), but samples on the unit's disk
and other apps use the same room. Starting Shuttle takes a few seconds longer on the splash, while
it reads the bigger file, and wavetable makes its five banks from it (1.13 s of the splash, measured
with TimGM6mb, 2026-12-07).

**On the owner's unit (2026-12-07)** the numbers were tighter: its `STOCK/ELZ_1.BIN` takes
3,066,880 bytes, and with Shuttle's own font 1,955 KB was free, about 200 KB short of TimGM6mb's
2.30 MB. Made with `--snr 42` instead of 48, the font is 2,034,962 bytes and fits, leaving 65 KB
(42 dB has not been through a blind round as 48 dB was). With the shelved modules off the unit
(docs/CURATION.md) 549 KB more was free, and the regular 48 dB font went on instead, leaving
about 285 KB. The launcher clears the old file before
it writes the new one, so an install refused as "disk full" leaves no `GM.FNT` at all: put one
back at once (`gm` is silent without it).

**Reinstalling Shuttle puts its own font back.** Hako's Apps page and the release zip both write
`SHUTTLE/GM.FNT`. Install yours again after an update, or skip `GM.FNT` when copying by hand. From
a checkout, `make install` writes the font `GM_FNT` names: set it in `local.mk` (not tracked), say
`GM_FNT = work/gm/timgm/GM-42.FNT`, and every install keeps yours; `GM_FNT=none` leaves the
unit's font alone.

**To go back**, copy Shuttle's own `GM.FNT` from a release zip into `SHUTTLE/`. Without any
`GM.FNT`, `gm` is silent and says `no GM.FNT`.
