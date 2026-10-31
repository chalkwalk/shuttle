# gm: a General MIDI sound source

**The font is a file, `SHUTTLE/GM.FNT`, beside the rack (since 2026-11-19); gm has none of its own.**
A release ships ours: `make tinyfont` computes it (`tools/tinygm.py`, MIT, 100 KB: every GM
program and the kit, keys 35-81). For better sounds a player makes a bigger one from a font they
choose, TimGM6mb for example (2.30 MB, GPL, so not shipped): `python3 tools/makefont.py FONT.sf2
GM.FNT` and copy it over ours. With no GM.FNT gm still loads (a song keeps its gm track), plays
nothing, and its header says "no GM.FNT". On the computer the host programs read the same file
(`tools/hostfont.h`: `$ELZ_GM_FNT`, else `work/gm/tiny/GM.FNT`; `none` for none), and the host
rack reads it from its disk image with the rack's own loader (`app/modfiles.h`).

128 programs and a drum kit from a soundfont, played by TinySoundFont (`tsf.h`, Bernhard Schelling,
MIT, v0.9, changed where marked `ELZ`: float filter state and a fixed-point position in the stereo
loop, which took 7 % a voice to 4 % with the sound unchanged to 72 dB; samples read in place).

2026-11-05, measured with the probe build (`GMOD_OPT_gm=-DGM_PROBE`, `tools/scenarios/archive/gm_probe.py`)
and then made cheaper again, four held notes 7.1 -> 4.3 % (Grand Piano), 19.0 -> 8.9 (Strings),
11.6 -> 8.0 (Square), their tails 16.8 -> 7.7 (`tools/scenarios/archive/gm_cost.py`):
- GCC doesn't pipeline loops for the C674x, so the interpolation does four samples at a time
  (13 cycles a sample, from 33); the mix and the filter are functions of their own, as GCC keeps
  `restrict` only on parameters (a local one let each load wait for the stores: 37 cycles);
- the edge of a run found in one test when it is beyond the block (it took 64 steps, 650 cycles);
- the block-rate maths (a cutoff, a gain, a moving pitch) in float, 2^x straight, not as a pow
  (a log and a division in software); slope^64 once a segment; a held note's pitch ratio kept;
- a cutoff set up again when it has moved 3 cents (an envelope's sweep: 400 cycles a setup);
- 13500 cents, the SF2 default, is the filter open (it was a 20 kHz one, costing a voice its time
  and changing nothing below 14 kHz).
On the host, against the old over all programs: the loops the same to 2e-7; the float maths
-57 dB away (rounding in a gain or a pitch); the open filter changes what is above 14 kHz. On the
unit the levels and pitches of three programs as before to 0.7 dB.

Levels are the font's. TimGM6mb's Piano 1 at C5 (velocity 100) is about 10 dB under its Square
in the first half-second, and 30 dB down a second later: its samples decay that fast. FluidSynth
gives the same (-27.3 / -58.3 dB RMS against gm's -27.0 / -57.6; 2026-11-06). So this is how
the font is voiced, not a bug in gm: raise a quiet program with the track's level, or use a fuller font.

A larger font can be sent into the running rack, 350 KB/s, nothing written to the disk (6 MB room,
gone at power-off): `python3 tools/sendfont.py FONT.sf2`, then choose gm. TimGM6mb goes in 16 s. The
samples are read in place, 16-bit, so it takes 0.6 MB beyond the font. `tools/perform.py --gm`
plays the performance on gm alone.

A font can also live on the disk. **One step, our way:** `python3 tools/makefont.py FONT.sf2` levels it
(levelfont.py, below) and packs it (packfont.py, 48 dB) into GM.FNT; copy that to the disk's root.
No font ships with a release (its licence is its maker's), so this is how a player makes one: TimGM6mb's
5.97 MB `.sf2` becomes 2.30 MB, the disk's GM.FNT byte for byte, in 15 s. (Or by hand:
`python3 tools/packfont.py FONT.sf2 GM.FNT`, 48 dB by default.) At start-up, on the splash, the rack expands it into the same memory
(sdk/flac.h), whatever the set is: 4 s of silence must not fall in a performance. TimGM6mb is
2.30 MB there (2.93 before 2026-11-06, at 60 dB); at 2.93 MB it read in 2.7 s and decoded in 1.4 s on the unit. RAM keeps it until power-off,
so coming back from the launcher doesn't wait, and a file copied later waits for the next power-on.
A font sent over SysEx takes the place of the file.

The font's tables (0.6 MB for TimGM6mb) are parsed once, at start-up, into 1 MB every instance
shares; an instance keeps only its voices. A gm load is 3 ms, whatever the font's size. A font sent
while the rack runs is parsed at the next gm load, 76 ms.

Its size on the disk (2026-11-06): TimGM6mb plays 99 % of its samples, so nothing can be cut out
losslessly. The noise floor is what is left: GM.FNT is 2.93 MB at `--snr 60`, 2.61 at 54 and 2.30
at 48. In a blind round (gm-snr-1, `tools/scenarios/archive/gm_snr_round.py`) no difference was heard
between any of them and the font as it was, so 48 is now packfont's default.

**Levels** (2026-11-06): a font's programs come as its maker set them (TimGM6mb's spread over
21 dB). `python3 tools/levelfont.py FONT.sf2 OUT.sf2` measures each program on the host and
writes one gain for it, and one for the kit, into the font: a chunk "ELZg" in its INFO list
(`gmlevel.h`), which other players skip. The samples are untouched; gm applies its program's gain
with its volume. Then send OUT.sf2, or pack it. TimGM6mb levelled: every program within 0.8 dB
of the target (`docs/LEVELS.md`). On the unit, each program moved by its gain to 0.5 dB
(`tools/scenarios/archive/gm_levels.py`). The disk's GM.FNT is TimGM6mb, levelled, at 48 dB:

    python3 tools/levelfont.py /usr/share/sounds/sf2/TimGM6mb.sf2 work/gm/TimGM6mb-lev.sf2
    python3 tools/packfont.py work/gm/TimGM6mb-lev.sf2 work/gm/GM.FNT
    tools/scenarios/install_mods.sh TAG font        # at the next power-on

**A backup font** (2026-11-16), for whoever hasn't TimGM6mb or would rather not have a GPL font:
`make backupfont` cuts Fluid R3 GM (Frank Wen, MIT; Debian's `fluid-soundfont-gm`, 148 MB) down to a
2.1 MB GM.FNT (`work/gm/backup/GM.FNT`) with `tools/shrinkfont.py`: bank 0 and the standard kit, one
velocity layer, mono, 16 kHz (the kit 22 kHz), key splits 8 semitones apart at least, at most 0.35 s
before a loop and 0.2 s of loop (a loop made where the cut falls is crossfaded, and a sound that dies
away by itself is given its own rate of decay). Every program and the kit sound, levelled within 0.4 dB.
Its notice goes with it: `docs/licenses/fluid-r3.txt`. Why Fluid: of the small and free GM fonts
looked at, it is the one whose licence is the author's own, in the file and checked by Debian
(MIT); TimGM6mb is GPL; NitroShoe's is CC BY 4.0 from Microsoft's samples; csound's `sf_GMbank.sf2`
says "Public Domain" with no author or origin. How it sounds next to TimGM6mb and next to Fluid
whole: the blind round `gm-backup-1` (`tools/scenarios/archive/gm_backup_round.py`).

**The tiny font** (2026-11-17), ours: `make tinyfont` computes every sample (`tools/tinygm.py`, MIT)
and levels and packs it into a 99.8 KB GM.FNT (`work/gm/tiny/GM.FNT`). It took over from the Fluid
cut, whose 0.2 s loops of recordings wobbled audibly (round `gm-backup-2`: lost 10 of 11 pairs to
Fluid whole); a loop of steady partials repeats exactly, so it holds a note as long as asked. Each
program has its own voice: waves of partials (harmonic, or a bell's on a multiple of a quarter of the
fundamental, still looping cleanly) at two or three roots, a short head for a pluck or a hammer, two
layers where the colour changes (a piano's bright head and mellow body), tsf's filter, LFOs and
envelopes; the kit from falling sines, noise bursts and steady inharmonic clusters. Its tables
(28 KB) would not fit an instance's 64 KB, which is one reason it is a file, not linked in. Synthetic,
as a 1990s sound card was; the blind rounds `gm-tiny-1` and `-2` heard it against TimGM6mb. It is now
the font a release ships (2026-11-19): it will be worse than the big fonts by its size, and the
work is to tune how much worse and where (the user, after gm-tiny-2).

Until 2026-11-19 gm also linked a font in: first NitroShoe's Super Small 'Font v1.1 (15 KB, CC BY
4.0, its samples shortened from the Microsoft GS Wavetable Synth, so whether its author could
licence them is an open question; it never went in git), then from 2026-11-16 one of ours (29 KB,
`tools/gmfont.py`, sine, saw, square and noise). Both are gone: one font, on the disk, is the one
way (PRINCIPLES 13), and the shipped GM.FNT is ours.

Parameters: program (0-127, the General MIDI numbers from 0; 128 the drum kit), volume. The
header and the knob name the program ("39 Synth Bass 1", numbered 1-128 as players know them). tsf has no modulators and no chorus or reverb sends.
No heap in a module: `gm_alloc` serves tsf from the state, 8-aligned, and everything is allocated
in `create()`. Its maths is its own, as newlib's libm can't be linked into a module.
