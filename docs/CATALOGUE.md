# Module catalogue

Every module in `modules/`, by the stage it goes in: what it does (the text Shuttle
shows while choosing it) and its parameters, in the order of the encoder pages (four a page;
a module's own page map where it has one, "-" a knob with nothing on it).
Made by `make catalogue` (`deskrack -C`) from the modules themselves; do not edit.

## SOURCE and MIDI FX (MIDI modules)

### accent

Velocity from the music: the beat, the melody's shape, runs, repeats, chords, a swell, a human drift.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 accent, 5-8 more, 9-12 centre

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | amount | 0..100 % | 60 |  |
| 2 | metre | 0..100 % | 70 |  |
| 3 | phrase | 0..100 % | 40 |  |
| 4 | human | 0..100 % | 25 |  |
| 5 | runs | 0..100 % | 40 |  |
| 6 | hands | 0..100 % | 30 |  |
| 7 | chord | 0..100 % | 30 |  |
| 8 | swell | 0..100 % | 0 |  |
| 9 | keep | 0..100 % | 100 |  |
| 10 | base | 1..127 | 100 |  |
| 11 | range | 0..63 | 40 |  |
| 12 | bars | 1..16 bar | 4 |  |

### arp

Arpeggiator: the held notes one at a time, up, down, up-down or as played, over 1-3 octaves.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..4 | 1 |  |
| 2 | steps | -2..4 /bt | 4 |  |
| 3 | octaves | 1..3 | 1 |  |
| 4 | gate | 10..100 % | 50 |  |

### chord

Makes each note a chord: one shape on every note, or the key's own chord on each degree.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..2 | 2 | 0 off, 1 shape, 2 key |
| 2 | shape | 0..11 | 0 | 0 maj, 1 min, 2 7, 3 m7, 4 maj7, 5 sus2, 6 sus4, 7 5, 8 6, 9 dim, 10 aug, 11 add9 |
| 3 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 4 | bright | -1..6 | -1 | -1 key, 0 Lydian, 1 Ionian, 2 Mixo, 3 Dorian, 4 Aeol, 5 Phryg, 6 Locr |
| 5 | notes | 2..5 | 3 |  |
| 6 | inversion | 0..4 | 0 |  |
| 7 | spread | 0..2 | 0 | 0 close, 1 open, 2 wide |
| 8 | strum | -100..100 ms | 0 |  |

### euclid

Euclidean arpeggiator: one even rhythm says when to play, another which held notes.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..10 | 1 | 0 off, 1 up, 2 down, 3 u-d, 4 u-d+, 5 conv, 6 div, 7 played, 8 rand, 9 chord, 10 chordN |
| 2 | octaves | 1..4 | 1 |  |
| 3 | pat steps | 1..32 | 8 |  |
| 4 | pat beats | 0..32 | 8 |  |
| 5 | pat offset | 0..31 | 0 |  |
| 6 | rhy steps | 1..32 | 8 |  |
| 7 | rhy beats | 0..32 | 5 |  |
| 8 | rhy offset | 0..31 | 0 |  |
| 9 | rate | -2..8 /bt | 4 |  |
| 10 | gate | 5..100 % | 80 |  |
| 11 | notes | 1..16 | 2 |  |
| 12 | order | 0..5 | 0 | 0 up, 1 down, 2 u-d, 3 u-d+, 4 conv, 5 div |

### lanes

Euclidean drum lanes: up to five, each a note with its own steps, beats and offset.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 rhythm, 5-8 notes, 9-12 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rhythm of | 0..5 | 0 | 0 lane 1, 1 lane 2, 2 lane 3, 3 lane 4, 4 lane 5, 5 all |
| 2 | 1 steps | 1..32 | 16 |  |
| 3 | 1 beats | 0..32 | 4 |  |
| 4 | 1 offset | 0..31 | 0 |  |
| 5 | note of | 0..5 | 0 | 0 lane 1, 1 lane 2, 2 lane 3, 3 lane 4, 4 lane 5, 5 all |
| 6 | 1 note | 0..127 | 36 |  |
| 7 | 1 vel | 1..127 | 110 |  |
| 8 | 1 chance | 0..100 % | 100 |  |
| 9 | rate | -2..8 /bt | 4 |  |
| 10 | gate | 5..100 % | 50 |  |
| 11 | accent | 0..100 % | 20 |  |
| - | 2 note | 0..127 | 38 | off the pages  |
| - | 2 steps | 1..32 | 16 | off the pages  |
| - | 2 beats | 0..32 | 2 | off the pages  |
| - | 2 offset | 0..31 | 4 | off the pages  |
| - | 2 vel | 1..127 | 100 | off the pages  |
| - | 2 chance | 0..100 % | 100 | off the pages  |
| - | 3 note | 0..127 | 42 | off the pages  |
| - | 3 steps | 1..32 | 16 | off the pages  |
| - | 3 beats | 0..32 | 4 | off the pages  |
| - | 3 offset | 0..31 | 2 | off the pages  |
| - | 3 vel | 1..127 | 80 | off the pages  |
| - | 3 chance | 0..100 % | 100 | off the pages  |
| - | 4 note | 0..127 | 39 | off the pages  |
| - | 4 steps | 1..32 | 16 | off the pages  |
| - | 4 beats | 0..32 | 0 | off the pages  |
| - | 4 offset | 0..31 | 0 | off the pages  |
| - | 4 vel | 1..127 | 100 | off the pages  |
| - | 4 chance | 0..100 % | 100 | off the pages  |
| - | 5 note | 0..127 | 46 | off the pages  |
| - | 5 steps | 1..32 | 16 | off the pages  |
| - | 5 beats | 0..32 | 0 | off the pages  |
| - | 5 offset | 0..31 | 2 | off the pages  |
| - | 5 vel | 1..127 | 90 | off the pages  |
| - | 5 chance | 0..100 % | 100 | off the pages  |

### melody

Writes a melody in a key along a phrase shape, chord tones on the strong beats; plays the chords too, or alone.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 chords, 9-12 key, 13-16 shape, 17-20 notes

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..3 | 1 | 0 off, 1 melody, 2 chords, 3 both |
| 2 | density | 0..100 % | 80 |  |
| 3 | rate | -4..5 | 3 | -4 4/1, -3 2/1, -2 1/1, -1 1/2, 0 1/4, 1 1/8, 2 1/8T, 3 1/16, 4 1/16T, 5 1/32 |
| 4 | contour | 0..4 | 3 | 0 walk, 1 rise, 2 fall, 3 arch, 4 wave |
| 5 | chords | 0..7 | 2 | 0 off, 1 held, 2 1564, 3 1645, 4 2511, 5 6415, 6 1415, 7 1765 |
| 6 | chord len | 1..4 bar | 1 |  |
| 7 | notes | 1..5 | 3 |  |
| 8 | hits | 0..7 | 0 | 0 held, 1 1/bar, 2 2/bar, 3 3/bar, 4 4/bar, 5 6/bar, 6 8/bar, 7 16/bar |
| 9 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 10 | scale | 0..5 | 0 | 0 Diaton, 1 Penta, 2 Triad, 3 Whole, 4 Dimin, 5 Chroma |
| 11 | bright | -1..6 | -1 | -1 key, 0 Lydian, 1 Ionian, 2 Mixo, 3 Dorian, 4 Aeol, 5 Phryg, 6 Locr |
| 12 | variant | 0..99 | 1 |  |
| 13 | centre | 36..96 | 67 |  |
| 14 | range | 5..24 st | 12 |  |
| 15 | smooth | 0..4 | 2 |  |
| 16 | phrase | 0..16 bar | 4 |  |
| 17 | gate | 5..100 % | 70 |  |
| 18 | velocity | 1..127 | 96 |  |

### metric

Accents and thins notes by their place in the bar: strong beats louder, weak ones dropped.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | meter | 0..16 | 0 |  |
| 2 | unit | 0..1 | 0 | 0 /4, 1 /8 |
| 3 | density | 1..100 % | 100 |  |
| 4 | musical | 0..2 | 2 | 0 unif, 1 mixed, 2 metric |
| 5 | select | 0..1 | 0 | 0 scrub, 1 reroll |
| 6 | loop | 1..8 bar | 1 |  |
| 7 | accent | 0..100 % | 50 |  |
| 8 | velocity | 0..2 | 2 | 0 off, 1 set, 2 mix |
| 9 | centre | 1..127 | 80 |  |

### scale

Scale quantiser: moves notes into a key (or drops the others), then shifts by degrees.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..2 | 1 | 0 off, 1 snap, 2 filter |
| 2 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 3 | scale | 0..5 | 0 | 0 Diaton, 1 Penta, 2 Triad, 3 Whole, 4 Dimin, 5 Chroma |
| 4 | bright | -1..6 | -1 | -1 key, 0 Lydian, 1 Ionian, 2 Mixo, 3 Dorian, 4 Aeol, 5 Phryg, 6 Locr |
| 5 | modifier | 0..6 | 0 | 0 none, 1 Harm, 2 Neap, 3 HarMaj, 4 Melod, 5 DblHar, 6 Blues |
| 6 | shift | -7..7 deg | 0 |  |

### seq

Up to 64 steps: REC records in time as it plays (length rec: the take sets it), the step page writes them.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..1 | 1 | 0 off, 1 run |
| 2 | length | 0..64 | 0 |  |
| 3 | rate | -4..5 | 3 | -4 4/1, -3 2/1, -2 1/1, -1 1/2, 0 1/4, 1 1/8, 2 1/8T, 3 1/16, 4 1/16T, 5 1/32 |
| 4 | gate | 10..100 % | 100 |  |
| 5 | rec gate | 0..31 | 1 |  |
| 6 | rec acc | 0..1 | 0 | 0 off, 1 accent |
| 7 | rec slide | 0..1 | 0 | 0 off, 1 slide |
| 8 | velocity | 1..127 | 90 |  |
| 9 | step 1 | 0..1.67772e+07 | 2236 |  |
| 10 | step 2 | 0..1.67772e+07 | 2236 |  |
| 11 | step 3 | 0..1.67772e+07 | 2236 |  |
| 12 | step 4 | 0..1.67772e+07 | 2236 |  |
| 13 | step 5 | 0..1.67772e+07 | 2236 |  |
| 14 | step 6 | 0..1.67772e+07 | 2236 |  |
| 15 | step 7 | 0..1.67772e+07 | 2236 |  |
| 16 | step 8 | 0..1.67772e+07 | 2236 |  |
| 17 | step 9 | 0..1.67772e+07 | 2236 |  |
| 18 | step 10 | 0..1.67772e+07 | 2236 |  |
| 19 | step 11 | 0..1.67772e+07 | 2236 |  |
| 20 | step 12 | 0..1.67772e+07 | 2236 |  |
| 21 | step 13 | 0..1.67772e+07 | 2236 |  |
| 22 | step 14 | 0..1.67772e+07 | 2236 |  |
| 23 | step 15 | 0..1.67772e+07 | 2236 |  |
| 24 | step 16 | 0..1.67772e+07 | 2236 |  |
| 25 | step 17 | 0..1.67772e+07 | 2236 |  |
| 26 | step 18 | 0..1.67772e+07 | 2236 |  |
| 27 | step 19 | 0..1.67772e+07 | 2236 |  |
| 28 | step 20 | 0..1.67772e+07 | 2236 |  |
| 29 | step 21 | 0..1.67772e+07 | 2236 |  |
| 30 | step 22 | 0..1.67772e+07 | 2236 |  |
| 31 | step 23 | 0..1.67772e+07 | 2236 |  |
| 32 | step 24 | 0..1.67772e+07 | 2236 |  |
| 33 | step 25 | 0..1.67772e+07 | 2236 |  |
| 34 | step 26 | 0..1.67772e+07 | 2236 |  |
| 35 | step 27 | 0..1.67772e+07 | 2236 |  |
| 36 | step 28 | 0..1.67772e+07 | 2236 |  |
| 37 | step 29 | 0..1.67772e+07 | 2236 |  |
| 38 | step 30 | 0..1.67772e+07 | 2236 |  |
| 39 | step 31 | 0..1.67772e+07 | 2236 |  |
| 40 | step 32 | 0..1.67772e+07 | 2236 |  |
| 41 | step 33 | 0..1.67772e+07 | 2236 |  |
| 42 | step 34 | 0..1.67772e+07 | 2236 |  |
| 43 | step 35 | 0..1.67772e+07 | 2236 |  |
| 44 | step 36 | 0..1.67772e+07 | 2236 |  |
| 45 | step 37 | 0..1.67772e+07 | 2236 |  |
| 46 | step 38 | 0..1.67772e+07 | 2236 |  |
| 47 | step 39 | 0..1.67772e+07 | 2236 |  |
| 48 | step 40 | 0..1.67772e+07 | 2236 |  |
| 49 | step 41 | 0..1.67772e+07 | 2236 |  |
| 50 | step 42 | 0..1.67772e+07 | 2236 |  |
| 51 | step 43 | 0..1.67772e+07 | 2236 |  |
| 52 | step 44 | 0..1.67772e+07 | 2236 |  |
| 53 | step 45 | 0..1.67772e+07 | 2236 |  |
| 54 | step 46 | 0..1.67772e+07 | 2236 |  |
| 55 | step 47 | 0..1.67772e+07 | 2236 |  |
| 56 | step 48 | 0..1.67772e+07 | 2236 |  |
| 57 | step 49 | 0..1.67772e+07 | 2236 |  |
| 58 | step 50 | 0..1.67772e+07 | 2236 |  |
| 59 | step 51 | 0..1.67772e+07 | 2236 |  |
| 60 | step 52 | 0..1.67772e+07 | 2236 |  |
| 61 | step 53 | 0..1.67772e+07 | 2236 |  |
| 62 | step 54 | 0..1.67772e+07 | 2236 |  |
| 63 | step 55 | 0..1.67772e+07 | 2236 |  |
| 64 | step 56 | 0..1.67772e+07 | 2236 |  |
| 65 | step 57 | 0..1.67772e+07 | 2236 |  |
| 66 | step 58 | 0..1.67772e+07 | 2236 |  |
| 67 | step 59 | 0..1.67772e+07 | 2236 |  |
| 68 | step 60 | 0..1.67772e+07 | 2236 |  |
| 69 | step 61 | 0..1.67772e+07 | 2236 |  |
| 70 | step 62 | 0..1.67772e+07 | 2236 |  |
| 71 | step 63 | 0..1.67772e+07 | 2236 |  |
| 72 | step 64 | 0..1.67772e+07 | 2236 |  |
| 73 | chord 1 | 0..1.67772e+07 | 0 |  |
| 74 | chord 2 | 0..1.67772e+07 | 0 |  |
| 75 | chord 3 | 0..1.67772e+07 | 0 |  |
| 76 | chord 4 | 0..1.67772e+07 | 0 |  |
| 77 | chord 5 | 0..1.67772e+07 | 0 |  |
| 78 | chord 6 | 0..1.67772e+07 | 0 |  |
| 79 | chord 7 | 0..1.67772e+07 | 0 |  |
| 80 | chord 8 | 0..1.67772e+07 | 0 |  |
| 81 | chord 9 | 0..1.67772e+07 | 0 |  |
| 82 | chord 10 | 0..1.67772e+07 | 0 |  |
| 83 | chord 11 | 0..1.67772e+07 | 0 |  |
| 84 | chord 12 | 0..1.67772e+07 | 0 |  |
| 85 | chord 13 | 0..1.67772e+07 | 0 |  |
| 86 | chord 14 | 0..1.67772e+07 | 0 |  |
| 87 | chord 15 | 0..1.67772e+07 | 0 |  |
| 88 | chord 16 | 0..1.67772e+07 | 0 |  |
| 89 | chord 17 | 0..1.67772e+07 | 0 |  |
| 90 | chord 18 | 0..1.67772e+07 | 0 |  |
| 91 | chord 19 | 0..1.67772e+07 | 0 |  |
| 92 | chord 20 | 0..1.67772e+07 | 0 |  |
| 93 | chord 21 | 0..1.67772e+07 | 0 |  |
| 94 | chord 22 | 0..1.67772e+07 | 0 |  |
| 95 | chord 23 | 0..1.67772e+07 | 0 |  |
| 96 | chord 24 | 0..1.67772e+07 | 0 |  |
| 97 | chord 25 | 0..1.67772e+07 | 0 |  |
| 98 | chord 26 | 0..1.67772e+07 | 0 |  |
| 99 | chord 27 | 0..1.67772e+07 | 0 |  |
| 100 | chord 28 | 0..1.67772e+07 | 0 |  |
| 101 | chord 29 | 0..1.67772e+07 | 0 |  |
| 102 | chord 30 | 0..1.67772e+07 | 0 |  |
| 103 | chord 31 | 0..1.67772e+07 | 0 |  |
| 104 | chord 32 | 0..1.67772e+07 | 0 |  |
| 105 | chord 33 | 0..1.67772e+07 | 0 |  |
| 106 | chord 34 | 0..1.67772e+07 | 0 |  |
| 107 | chord 35 | 0..1.67772e+07 | 0 |  |
| 108 | chord 36 | 0..1.67772e+07 | 0 |  |
| 109 | chord 37 | 0..1.67772e+07 | 0 |  |
| 110 | chord 38 | 0..1.67772e+07 | 0 |  |
| 111 | chord 39 | 0..1.67772e+07 | 0 |  |
| 112 | chord 40 | 0..1.67772e+07 | 0 |  |
| 113 | chord 41 | 0..1.67772e+07 | 0 |  |
| 114 | chord 42 | 0..1.67772e+07 | 0 |  |
| 115 | chord 43 | 0..1.67772e+07 | 0 |  |
| 116 | chord 44 | 0..1.67772e+07 | 0 |  |
| 117 | chord 45 | 0..1.67772e+07 | 0 |  |
| 118 | chord 46 | 0..1.67772e+07 | 0 |  |
| 119 | chord 47 | 0..1.67772e+07 | 0 |  |
| 120 | chord 48 | 0..1.67772e+07 | 0 |  |
| 121 | chord 49 | 0..1.67772e+07 | 0 |  |
| 122 | chord 50 | 0..1.67772e+07 | 0 |  |
| 123 | chord 51 | 0..1.67772e+07 | 0 |  |
| 124 | chord 52 | 0..1.67772e+07 | 0 |  |
| 125 | chord 53 | 0..1.67772e+07 | 0 |  |
| 126 | chord 54 | 0..1.67772e+07 | 0 |  |
| 127 | chord 55 | 0..1.67772e+07 | 0 |  |
| 128 | chord 56 | 0..1.67772e+07 | 0 |  |
| - | mode | 0..1 | 1 | off the pages 0 off, 1 run |
| - | length | 0..64 | 0 | off the pages  |
| - | rate | -4..5 | 3 | off the pages -4 4/1, -3 2/1, -2 1/1, -1 1/2, 0 1/4, 1 1/8, 2 1/8T, 3 1/16, 4 1/16T, 5 1/32 |
| - | gate | 10..100 % | 100 | off the pages  |
| - | rec gate | 0..31 | 1 | off the pages  |
| - | rec acc | 0..1 | 0 | off the pages 0 off, 1 accent |
| - | rec slide | 0..1 | 0 | off the pages 0 off, 1 slide |
| - | velocity | 1..127 | 90 | off the pages  |
| - | step 1 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 2 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 3 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 4 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 5 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 6 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 7 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 8 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 9 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 10 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 11 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 12 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 13 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 14 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 15 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 16 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 17 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 18 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 19 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 20 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 21 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 22 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 23 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 24 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 25 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 26 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 27 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 28 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 29 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 30 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 31 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 32 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 33 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 34 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 35 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 36 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 37 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 38 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 39 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 40 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 41 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 42 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 43 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 44 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 45 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 46 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 47 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 48 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 49 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 50 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 51 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 52 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 53 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 54 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 55 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 56 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 57 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 58 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 59 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 60 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 61 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 62 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 63 | 0..1.67772e+07 | 2236 | off the pages  |
| - | step 64 | 0..1.67772e+07 | 2236 | off the pages  |
| - | chord 1 | 0..1.67772e+07 | 0 | off the pages  |
| - | chord 2 | 0..1.67772e+07 | 0 | off the pages  |
| - | chord 3 | 0..1.67772e+07 | 0 | off the pages  |

### turing

Looping random notes from the held keys; change sets how often the loop mutates.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..2 | 1 | 0 off, 1 held, 2 free |
| 2 | length | 2..16 | 8 |  |
| 3 | change | 0..100 % | 10 |  |
| 4 | range | 1..4 oct | 2 |  |
| 5 | density | 0..100 % | 75 |  |
| 6 | accent | 0..100 % | 40 |  |
| 7 | rate | -2..8 /bt | 4 |  |
| 8 | gate | 5..100 % | 60 |  |
| 9 | stopped | 0..1 | 0 | 0 plays, 1 waits |

### vary

Variation: notes dropped, ratcheted, an octave off or softer by chance, free or the same each loop.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | chance | 0..100 % | 100 |  |
| 2 | skip | 0..8 | 0 |  |
| 3 | repeat | 0..100 % | 0 |  |
| 4 | hits | 2..8 | 3 |  |
| 5 | rate | 2..8 /bt | 4 |  |
| 6 | octave | -100..100 % | 0 |  |
| 7 | soften | 0..100 % | 0 |  |
| 8 | loop | 0..8 bar | 0 |  |

## VOICE (engines)

### acid

Mono bass: saw or square into a resonant 4-pole filter; accent on loud notes, slide on overlapping ones.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 tone, 9-12 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 30..8000 Hz | 350 |  |
| 2 | reso | 0..100 % | 70 |  |
| 3 | env mod | 0..100 % | 60 |  |
| 4 | decay | 30..3000 ms | 300 |  |
| 5 | accent | 0..100 % | 60 |  |
| 6 | slide | 5..500 ms | 60 |  |
| 7 | drive | 0..100 % | 20 |  |
| 8 | wave | 0..1 | 0 |  |
| 9 | tune | -12..12 st | 0 |  |
| 10 | volume | 0..100 % | 60 |  |

### blow

Blown pipes: sax, trumpet, penny whistle, recorder, pan pipes; a player that shapes each note.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 feel

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | model | 0..4 | 0 | 0 sax, 1 trumpet, 2 whistle, 3 recorder, 4 panpipe |
| 2 | breath | 0..100 % | 70 |  |
| 3 | tone | 0..100 % | 50 |  |
| 4 | noise | 0..100 % | 30 |  |
| 5 | vibrato | 0..100 % | 40 |  |
| 6 | expr | 0..100 % | 70 |  |
| 7 | glide | 0..400 ms | 60 |  |
| 8 | scoop | 0..100 % | 50 |  |

### chiptune

Chiptune, poly: a square arpeggiating a chord over a triangle bass, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 amp, 9-12 env, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | chord | 0..100 % | 50 |  |
| 2 | arp | 0..100 % | 0 |  |
| 3 | pulse | 0..100 % | 50 |  |
| 4 | decay | 0..100 % | 50 |  |
| 5 | attack | 0..4000 ms | 0 |  |
| 6 | sustain | 0..100 % | 0 |  |
| 7 | colour | 0..100 % | 50 |  |
| 8 | - | | | |
| 9 | e.pitch | -100..100 % | 0 |  |
| 10 | e.arp | -100..100 % | 0 |  |
| 11 | e.pulse | -100..100 % | 0 |  |
| 12 | - | | | |
| 13 | bass | 0..100 % | 0 |  |
| 14 | voices | 1..6 | 4 |  |
| 15 | glide | 0..100 % | 0 |  |
| - | volume | 0..100 % | 70 | off the pages  |

### drone

Sounds with no notes: slow partials on the set's key. A key moves the root; a mute swells away.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape, 9-12 key, 13-16 time

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | tone | 0..100 % | 50 |  |
| 2 | motion | 0..100 % | 40 |  |
| 3 | choir | 0..100 % | 0 |  |
| 4 | breath | 0..100 % | 0 |  |
| 5 | spread | 0..100 % | 50 |  |
| 6 | air | 0..100 % | 10 |  |
| 7 | vowel | 0..100 % | 50 |  |
| 8 | stack | 0..100 % | 0 |  |
| 9 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 10 | octave | 1..4 | 2 |  |
| 11 | degree | 1..7 | 1 | 1 1, 2 2, 3 3, 4 4, 5 5, 6 6, 7 7 |
| 12 | chart | 0..6 | 0 | 0 off, 1 1564, 2 1645, 3 2511, 4 6415, 5 1415, 6 1765 |
| 13 | chord len | 1..4 bar | 1 |  |
| 14 | swell | 0..10 s | 3 |  |

### drums

Drum kit: each note a drum by its place in the octave, as the General MIDI kit.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 kick+sn, 9-12 tom+hat

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | kick decay | 0..100 % | 50 |  |
| 2 | snappy | 0..100 % | 60 |  |
| 3 | hat decay | 0..100 % | 60 |  |
| 4 | kick tune | 30..120 Hz | 50 |  |
| 5 | kick tone | 0..100 % | 40 |  |
| 6 | punch | 0..100 % | 30 |  |
| 7 | snare tune | 100..400 Hz | 200 |  |
| 8 | snare decay | 0..100 % | 40 |  |
| 9 | tom tune | 60..240 Hz | 100 |  |
| 10 | hat tune | 150..1200 Hz | 400 |  |
| 11 | hat tone | 0..100 % | 60 |  |
| 12 | volume | 0..100 % | 70 |  |

### fire

A fire with no notes: a low roar, crackles in runs, now and then a deep pop. Low and high cut. A key stokes it.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | crackle | 0..100 % | 50 |  |
| 2 | pops | 0..100 % | 50 |  |
| 3 | roar | 0..100 % | 50 |  |
| 4 | low cut | 20..4000 Hz | 20 |  |
| 5 | high cut | 300..20000 Hz | 20000 |  |
| 6 | width | 0..100 % | 100 |  |
| 7 | swell | 0..10 s | 3 |  |

### fm

Matrix FM, 6 voices, up to four operators: any into any, either way, an envelope each; only those in use cost. Bells, keys, basses, brass.

- MIT, ELZ_1 platform
- pages: 1-4 overall, 5-8 matrix, 9-12 ops, 13-16 env, 17-20 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | depth | 0..200 % | 100 |  |
| 2 | time | 25..400 % | 100 |  |
| 3 | velocity | 0..100 % | 50 |  |
| 4 | volume | 0..100 % | 60 |  |
| 5 | cell | 0..19 | 1 | 0 fb 1, 1 2>1, 2 3>1, 3 4>1, 4 1>2, 5 fb 2, 6 3>2, 7 4>2, 8 1>3, 9 2>3, 10 fb 3, 11 4>3, 12 1>4, 13 2>4, 14 3>4, 15 fb 4, 16 out 1, 17 out 2, 18 out 3, 19 out 4 |
| 6 | 2>1 | -100..100 % | 50 |  |
| 7 | sus 2 | 0..100 % | 20 |  |
| 8 | - | | | |
| 9 | op | 0..3 | 0 | 0 op 1, 1 op 2, 2 op 3, 3 op 4 |
| 10 | ratio 1 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 11 | fine 1 | 0.5..1.5 x | 1 |  |
| 12 | detune 1 | -50..50 ct | 0 |  |
| 13 | env op | 0..4 | 0 | 0 op 1, 1 op 2, 2 op 3, 3 op 4, 4 all |
| 14 | atk 1 | 1..5000 ms | 2 |  |
| 15 | dec 1 | 10..10000 ms | 1500 |  |
| 16 | rel 1 | 5..5000 ms | 300 |  |
| 17 | spread | 0..100 % | 50 |  |
| 18 | glide | 0..100 % | 0 |  |
| - | fb 1 | -100..100 % | 0 | off the pages  |
| - | 3>1 | -100..100 % | 0 | off the pages  |
| - | 4>1 | -100..100 % | 0 | off the pages  |
| - | 1>2 | -100..100 % | 0 | off the pages  |
| - | fb 2 | -100..100 % | 0 | off the pages  |
| - | 3>2 | -100..100 % | 0 | off the pages  |
| - | 4>2 | -100..100 % | 0 | off the pages  |
| - | 1>3 | -100..100 % | 0 | off the pages  |
| - | 2>3 | -100..100 % | 0 | off the pages  |
| - | fb 3 | -100..100 % | 0 | off the pages  |
| - | 4>3 | -100..100 % | 30 | off the pages  |
| - | 1>4 | -100..100 % | 0 | off the pages  |
| - | 2>4 | -100..100 % | 0 | off the pages  |
| - | 3>4 | -100..100 % | 0 | off the pages  |
| - | fb 4 | -100..100 % | 0 | off the pages  |
| - | out 1 | -100..100 % | 100 | off the pages  |
| - | out 2 | -100..100 % | 0 | off the pages  |
| - | out 3 | -100..100 % | 60 | off the pages  |
| - | out 4 | -100..100 % | 0 | off the pages  |
| - | ratio 2 | 0..19 | 1 | off the pages 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| - | ratio 3 | 0..19 | 1 | off the pages 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| - | ratio 4 | 0..19 | 17 | off the pages 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| - | fine 2 | 0.5..1.5 x | 1 | off the pages  |
| - | fine 3 | 0.5..1.5 x | 1 | off the pages  |
| - | fine 4 | 0.5..1.5 x | 1 | off the pages  |
| - | detune 2 | -50..50 ct | 0 | off the pages  |
| - | detune 3 | -50..50 ct | 0 | off the pages  |
| - | detune 4 | -50..50 ct | 0 | off the pages  |
| - | sus 1 | 0..100 % | 30 | off the pages  |
| - | atk 2 | 1..5000 ms | 2 | off the pages  |
| - | dec 2 | 10..10000 ms | 600 | off the pages  |
| - | rel 2 | 5..5000 ms | 300 | off the pages  |
| - | atk 3 | 1..5000 ms | 2 | off the pages  |
| - | dec 3 | 10..10000 ms | 1500 | off the pages  |
| - | sus 3 | 0..100 % | 30 | off the pages  |
| - | rel 3 | 5..5000 ms | 300 | off the pages  |
| - | atk 4 | 1..5000 ms | 2 | off the pages  |
| - | dec 4 | 10..10000 ms | 600 | off the pages  |
| - | sus 4 | 0..100 % | 20 | off the pages  |
| - | rel 4 | 5..5000 ms | 300 | off the pages  |

### fm2

Two-operator matrix FM, 6 voices: each into the other and itself, an envelope each. Shelved: fm with two operators in use costs the same.

- MIT, ELZ_1 platform
- pages: 1-4 overall, 5-8 matrix, 9-12 ops, 13-16 env, 17-20 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | depth | 0..200 % | 100 |  |
| 2 | time | 25..400 % | 100 |  |
| 3 | velocity | 0..100 % | 50 |  |
| 4 | volume | 0..100 % | 60 |  |
| 5 | cell | 0..5 | 1 | 0 fb 1, 1 2>1, 2 1>2, 3 fb 2, 4 out 1, 5 out 2 |
| 6 | 2>1 | -100..100 % | 45 |  |
| 7 | sus 2 | 0..100 % | 0 |  |
| 8 | - | | | |
| 9 | op | 0..1 | 0 | 0 op 1, 1 op 2 |
| 10 | ratio 1 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 11 | fine 1 | 0.5..1.5 x | 1 |  |
| 12 | detune 1 | -50..50 ct | 0 |  |
| 13 | env op | 0..2 | 0 | 0 op 1, 1 op 2, 2 all |
| 14 | atk 1 | 1..5000 ms | 2 |  |
| 15 | dec 1 | 10..10000 ms | 800 |  |
| 16 | rel 1 | 5..5000 ms | 200 |  |
| 17 | spread | 0..100 % | 50 |  |
| 18 | glide | 0..100 % | 0 |  |
| - | fb 1 | -100..100 % | 0 | off the pages  |
| - | 1>2 | -100..100 % | 0 | off the pages  |
| - | fb 2 | -100..100 % | 0 | off the pages  |
| - | out 1 | -100..100 % | 100 | off the pages  |
| - | out 2 | -100..100 % | 0 | off the pages  |
| - | ratio 2 | 0..19 | 3 | off the pages 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| - | fine 2 | 0.5..1.5 x | 1 | off the pages  |
| - | detune 2 | -50..50 ct | 0 | off the pages  |
| - | sus 1 | 0..100 % | 0 | off the pages  |
| - | atk 2 | 1..5000 ms | 2 | off the pages  |
| - | dec 2 | 10..10000 ms | 500 | off the pages  |
| - | rel 2 | 5..5000 ms | 200 | off the pages  |

### fold

Waveshaper and wavefolder, poly: a slope shaped and folded, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 amp, 9-12 env, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | curve | 0..100 % | 50 |  |
| 2 | fold | 0..100 % | 50 |  |
| 3 | lean | 0..100 % | 50 |  |
| 4 | decay | 0..100 % | 50 |  |
| 5 | attack | 0..4000 ms | 0 |  |
| 6 | sustain | 0..100 % | 0 |  |
| 7 | colour | 0..100 % | 50 |  |
| 8 | - | | | |
| 9 | e.pitch | -100..100 % | 0 |  |
| 10 | e.fold | -100..100 % | 0 |  |
| 11 | e.lean | -100..100 % | 0 |  |
| 12 | - | | | |
| 13 | fold2 | 0..100 % | 0 |  |
| 14 | voices | 1..6 | 4 |  |
| 15 | glide | 0..100 % | 0 |  |
| - | volume | 0..100 % | 70 | off the pages  |

### gm

General MIDI: a soundfont's 128 programs and a drum kit.

- MIT, TinySoundFont

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | program | 0..128 | 0 |  |
| 2 | volume | 0..100 % | 70 |  |

### macro

Macro oscillator, mono: 24 models, from analogue and FM to speech, strings and drums.

- mono: Shuttle runs it as several voices (MIX voices)
- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 env, 9-12 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | model | 0..23 | 8 | 0 VA filter, 1 phase dist, 2 6-op FM 1, 3 6-op FM 2, 4 6-op FM 3, 5 terrain, 6 strings mc, 7 chiptune, 8 VA, 9 waveshape, 10 FM, 11 grain, 12 additive, 13 wavetable, 14 chords, 15 speech, 16 swarm, 17 noise, 18 particles, 19 string, 20 modal, 21 bass drum, 22 snare, 23 hi-hat |
| 2 | harmonics | 0..100 % | 50 |  |
| 3 | timbre | 0..100 % | 50 |  |
| 4 | morph | 0..100 % | 50 |  |
| 5 | decay | 0..100 % | 50 |  |
| 6 | lpg colour | 0..100 % | 50 |  |
| 7 | fm env | -100..100 % | 0 |  |
| 8 | timbre env | -100..100 % | 0 |  |
| 9 | morph env | -100..100 % | 0 |  |
| 10 | aux | 0..100 % | 0 |  |
| 11 | volume | 0..100 % | 70 |  |

### mallet

Modal resonator, poly: struck strings, bars and bells, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 env, 9-12 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | body | 0..100 % | 90 |  |
| 2 | hard | 0..100 % | 30 |  |
| 3 | ring | 0..100 % | 40 |  |
| 4 | bow | 0..100 % | 0 |  |
| 5 | e.time | 0..100 % | 50 |  |
| 6 | e.pitch | -100..100 % | 0 |  |
| 7 | e.hard | -100..100 % | 0 |  |
| 8 | e.ring | -100..100 % | 0 |  |
| 9 | voices | 1..6 | 4 |  |
| 10 | glide | 0..100 % | 0 |  |
| 11 | swell | 30..4000 ms | 800 |  |
| - | colour | 0..100 % | 50 | off the pages  |
| - | aux | 0..100 % | 0 | off the pages  |
| - | volume | 0..100 % | 70 | off the pages  |
| - | attack | 0..4000 ms | 0 | off the pages  |
| - | sustain | 0..100 % | 0 | off the pages  |

### modal

Modal resonator: struck or bowed bars, plates, strings and bells; bow: the keys bow it.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | structure | 0..100 % | 25 |  |
| 2 | brightness | 0..100 % | 50 |  |
| 3 | damping | 0..100 % | 50 |  |
| 4 | position | 0..100 % | 70 |  |
| 5 | exciter | 0..100 % | 20 |  |
| 6 | voices | 1..4 | 2 |  |
| 7 | volume | 0..100 % | 70 |  |
| 8 | bow | 0..100 % | 0 |  |

### organism

Eight sines in pairs on the set's key, each pair modulating the next round a ring; a hyper LFO. A key moves the root.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape, 9-12 key

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cross | 0..100 % | 30 |  |
| 2 | self | 0..100 % | 15 |  |
| 3 | hyper | 0..100 % | 50 |  |
| 4 | rate | 0.05..12 Hz | 0.7 |  |
| 5 | beat | 0..100 % | 30 |  |
| 6 | motion | 0..100 % | 50 |  |
| 7 | grit | 0..100 % | 0 |  |
| 8 | mode | 0..2 | 0 | 0 and, 1 or, 2 xor |
| 9 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 10 | octave | 1..4 | 2 |  |
| 11 | pairs | 1..4 | 4 |  |
| 12 | swell | 0..10 s | 3 |  |

### pd

Phase distortion, poly: a sine bent by a second oscillator, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 amp, 9-12 env, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | ratio | 0..100 % | 50 |  |
| 2 | depth | 0..100 % | 50 |  |
| 3 | width | 0..100 % | 50 |  |
| 4 | decay | 0..100 % | 50 |  |
| 5 | attack | 0..4000 ms | 0 |  |
| 6 | sustain | 0..100 % | 0 |  |
| 7 | colour | 0..100 % | 50 |  |
| 8 | - | | | |
| 9 | e.pitch | -100..100 % | 0 |  |
| 10 | e.depth | -100..100 % | 0 |  |
| 11 | e.width | -100..100 % | 0 |  |
| 12 | - | | | |
| 13 | free | 0..100 % | 0 |  |
| 14 | voices | 1..6 | 4 |  |
| 15 | glide | 0..100 % | 0 |  |
| - | volume | 0..100 % | 70 | off the pages  |

### pluck

Plucked string, poly: a sitar's buzz to a stiff wire, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 env, 9-12 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | bridge | 0..100 % | 25 |  |
| 2 | pick | 0..100 % | 50 |  |
| 3 | ring | 0..100 % | 50 |  |
| 4 | e.time | 0..100 % | 50 |  |
| 5 | e.pitch | -100..100 % | 0 |  |
| 6 | e.pick | -100..100 % | 0 |  |
| 7 | e.ring | -100..100 % | 0 |  |
| 8 | - | | | |
| 9 | voices | 1..6 | 4 |  |
| 10 | glide | 0..100 % | 0 |  |
| - | colour | 0..100 % | 50 | off the pages  |
| - | aux | 0..100 % | 0 | off the pages  |
| - | volume | 0..100 % | 70 | off the pages  |
| - | attack | 0..4000 ms | 0 | off the pages  |
| - | sustain | 0..100 % | 0 | off the pages  |

### polysaw

Virtual analogue, 8 voices: saw or pulse into a resonant filter with its own envelope.

- MIT, ELZ_1 platform
- pages: 1-4 filter, 5-8 env, 9-12 osc

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 40..16000 Hz | 2000 |  |
| 2 | reso | 0..95 % | 20 |  |
| 3 | env amt | 0..6 oct | 2 |  |
| 4 | width | 5..95 % | 50 |  |
| 5 | attack | 1..5000 ms | 5 |  |
| 6 | decay | 1..5000 ms | 300 |  |
| 7 | sustain | 0..100 % | 60 |  |
| 8 | release | 1..5000 ms | 300 |  |
| 9 | wave | 0..1 | 0 |  |
| 10 | spread | 0..100 % | 50 |  |
| 11 | volume | 0..100 % | 60 |  |

### rain

Rain with no notes: a bed of far drops, near ones pattering, a few on water. Low and high cut. A key brings a shower.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | amount | 0..100 % | 50 |  |
| 2 | drops | 0..100 % | 50 |  |
| 3 | water | 0..100 % | 7 |  |
| 4 | low cut | 20..4000 Hz | 20 |  |
| 5 | high cut | 300..20000 Hz | 20000 |  |
| 6 | width | 0..100 % | 100 |  |
| 7 | swell | 0..10 s | 3 |  |

### sampler

Slices of samples on keys: a kit, a chop, or one slice played chromatically.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 slice, 9-12 more, 13-16 pitch

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..1 | 0 | 0 keys, 1 chromatic |
| 2 | slice | -1..47 | 0 |  |
| 3 | level | 0..100 % | 100 |  |
| 4 | speed | 0.25..4 x | 1 |  |
| 5 | start | 0..100 % | 0 |  |
| 6 | end | 0..100 % | 100 |  |
| 7 | attack | 0..100 % | 0 |  |
| 8 | decay | 0..100 % | 100 |  |
| 9 | reverse | 0..1 | 0 | 0 forward, 1 reverse |
| 10 | choke | 0..4 | 0 |  |
| 11 | loop | 0..1 | 0 | 0 off, 1 on |
| 12 | gate | 0..1 | 0 | 0 off, 1 on |
| 13 | root | 0..127 | 60 |  |
| 14 | fine | -100..100 ct | 0 |  |
| 15 | tune | -24..24 st | 0 |  |
| 16 | beats | 0..64 | 0 |  |
| - | tempo | 0..300 BPM | 0 | off the pages  |
| - | follow | 0..1 | 0 | off the pages 0 off, 1 on |

### speech

Speech, poly: formants, SAM and LPC words, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 amp, 9-12 env, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | bank | 0..100 % | 50 |  |
| 2 | tract | 0..100 % | 50 |  |
| 3 | word | 0..100 % | 50 |  |
| 4 | decay | 0..100 % | 50 |  |
| 5 | attack | 0..4000 ms | 0 |  |
| 6 | sustain | 0..100 % | 0 |  |
| 7 | colour | 0..100 % | 50 |  |
| 8 | - | | | |
| 9 | prosody | -100..100 % | 0 |  |
| 10 | e.tract | -100..100 % | 0 |  |
| 11 | speed | -100..100 % | 0 |  |
| 12 | - | | | |
| 13 | buzz | 0..100 % | 0 |  |
| 14 | voices | 1..6 | 4 |  |
| 15 | glide | 0..100 % | 0 |  |
| - | volume | 0..100 % | 70 | off the pages  |

### surf

Waves on a shore with no notes: swell, crash, foam, the sea between. Low and high cut. A key brings a wave.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | waves | 4..30 s | 9.5 |  |
| 2 | sea | 0..100 % | 32 |  |
| 3 | foam | 0..100 % | 50 |  |
| 4 | low cut | 20..4000 Hz | 20 |  |
| 5 | high cut | 300..20000 Hz | 20000 |  |
| 6 | width | 0..100 % | 100 |  |
| 7 | swell | 0..10 s | 3 |  |

### terrain

Wave terrain, poly: a circle read across a surface, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 sound, 5-8 amp, 9-12 env, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | surface | 0..100 % | 50 |  |
| 2 | orbit | 0..100 % | 50 |  |
| 3 | shift | 0..100 % | 50 |  |
| 4 | decay | 0..100 % | 50 |  |
| 5 | attack | 0..4000 ms | 0 |  |
| 6 | sustain | 0..100 % | 0 |  |
| 7 | colour | 0..100 % | 50 |  |
| 8 | - | | | |
| 9 | e.pitch | -100..100 % | 0 |  |
| 10 | e.orbit | -100..100 % | 0 |  |
| 11 | e.shift | -100..100 % | 0 |  |
| 12 | - | | | |
| 13 | height | 0..100 % | 0 |  |
| 14 | voices | 1..6 | 4 |  |
| 15 | glide | 0..100 % | 0 |  |
| - | volume | 0..100 % | 70 | off the pages  |

### wavedrum

A drum kit of wavetable sweeps, noise and clicks, a drum a key as drums'. A prototype.

- MIT, ELZ_1 platform
- pages: 1-4 kit, 5-8 wave, 9-12 motion, 13-16 body, 17-20 noise, 21-24 shape

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | tone | -100..100 % | 0 |  |
| 2 | decay | -100..100 % | 0 |  |
| 3 | crunch | 0..100 % | 10 |  |
| 4 | volume | 0..100 % | 70 |  |
| 5 | wave of | 0..7 | 0 | 0 kick, 1 zap, 2 snare, 3 clap, 4 metal, 5 tom, 6 hat, 7 all |
| 6 | kick bank | 0..11 | 0 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 7 | kick start | 0..100 % | 25 |  |
| 8 | kick end | 0..100 % | 0 |  |
| 9 | motion of | 0..7 | 0 | 0 kick, 1 zap, 2 snare, 3 clap, 4 metal, 5 tom, 6 hat, 7 all |
| 10 | kick sweep | 1..2000 ms | 70 |  |
| 11 | kick curve | -100..100 % | 60 |  |
| 12 | kick drop | -48..48 st | 26 |  |
| 13 | body of | 0..7 | 0 | 0 kick, 1 zap, 2 snare, 3 clap, 4 metal, 5 tom, 6 hat, 7 all |
| 14 | kick tune | 20..4000 Hz | 48 |  |
| 15 | kick decay | 5..3000 ms | 420 |  |
| 16 | kick level | 0..100 % | 80 |  |
| 17 | noise of | 0..7 | 0 | 0 kick, 1 zap, 2 snare, 3 clap, 4 metal, 5 tom, 6 hat, 7 all |
| 18 | kick noise | 0..100 % | 0 |  |
| 19 | kick band | 100..20000 Hz | 2000 |  |
| 20 | kick click | 0..100 % | 20 |  |
| 21 | shape of | 0..6 | 0 | 0 kick, 1 zap, 2 snare, 3 clap, 4 metal, 5 tom, 6 hat |
| 22 | kick tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 23 | kick scan | 0..4 | 0 | 0 once, 1 back, 2 loop, 3 swing, 4 random |
| 24 | kick fm | 0..100 % | 0 |  |
| - | zap bank | 0..11 | 3 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | zap start | 0..100 % | 100 | off the pages  |
| - | zap end | 0..100 % | 0 | off the pages  |
| - | zap sweep | 1..2000 ms | 140 | off the pages  |
| - | zap curve | -100..100 % | 50 | off the pages  |
| - | zap drop | -48..48 st | 36 | off the pages  |
| - | zap tune | 20..4000 Hz | 140 | off the pages  |
| - | zap decay | 5..3000 ms | 180 | off the pages  |
| - | zap level | 0..100 % | 70 | off the pages  |
| - | zap noise | 0..100 % | 0 | off the pages  |
| - | zap band | 100..20000 Hz | 4000 | off the pages  |
| - | zap click | 0..100 % | 0 | off the pages  |
| - | snare bank | 0..11 | 4 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | snare start | 0..100 % | 55 | off the pages  |
| - | snare end | 0..100 % | 15 | off the pages  |
| - | snare sweep | 1..2000 ms | 90 | off the pages  |
| - | snare curve | -100..100 % | 30 | off the pages  |
| - | snare drop | -48..48 st | 10 | off the pages  |
| - | snare tune | 20..4000 Hz | 190 | off the pages  |
| - | snare decay | 5..3000 ms | 230 | off the pages  |
| - | snare level | 0..100 % | 85 | off the pages  |
| - | snare noise | 0..100 % | 65 | off the pages  |
| - | snare band | 100..20000 Hz | 3800 | off the pages  |
| - | snare click | 0..100 % | 25 | off the pages  |
| - | clap bank | 0..11 | 2 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | clap start | 0..100 % | 40 | off the pages  |
| - | clap end | 0..100 % | 40 | off the pages  |
| - | clap sweep | 1..2000 ms | 10 | off the pages  |
| - | clap curve | -100..100 % | 0 | off the pages  |
| - | clap drop | -48..48 st | 0 | off the pages  |
| - | clap tune | 20..4000 Hz | 900 | off the pages  |
| - | clap decay | 5..3000 ms | 240 | off the pages  |
| - | clap level | 0..100 % | 80 | off the pages  |
| - | clap noise | 0..100 % | 90 | off the pages  |
| - | clap band | 100..20000 Hz | 1300 | off the pages  |
| - | clap click | 0..100 % | 0 | off the pages  |
| - | metal bank | 0..11 | 5 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | metal start | 0..100 % | 60 | off the pages  |
| - | metal end | 0..100 % | 15 | off the pages  |
| - | metal sweep | 1..2000 ms | 300 | off the pages  |
| - | metal curve | -100..100 % | 0 | off the pages  |
| - | metal drop | -48..48 st | 0 | off the pages  |
| - | metal tune | 20..4000 Hz | 540 | off the pages  |
| - | metal decay | 5..3000 ms | 520 | off the pages  |
| - | metal level | 0..100 % | 70 | off the pages  |
| - | metal noise | 0..100 % | 10 | off the pages  |
| - | metal band | 100..20000 Hz | 8000 | off the pages  |
| - | metal click | 0..100 % | 20 | off the pages  |
| - | tom bank | 0..11 | 0 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | tom start | 0..100 % | 45 | off the pages  |
| - | tom end | 0..100 % | 5 | off the pages  |
| - | tom sweep | 1..2000 ms | 110 | off the pages  |
| - | tom curve | -100..100 % | 40 | off the pages  |
| - | tom drop | -48..48 st | 7 | off the pages  |
| - | tom tune | 20..4000 Hz | 105 | off the pages  |
| - | tom decay | 5..3000 ms | 360 | off the pages  |
| - | tom level | 0..100 % | 55 | off the pages  |
| - | tom noise | 0..100 % | 10 | off the pages  |
| - | tom band | 100..20000 Hz | 1500 | off the pages  |
| - | tom click | 0..100 % | 25 | off the pages  |
| - | hat bank | 0..11 | 5 | off the pages 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| - | hat start | 0..100 % | 55 | off the pages  |
| - | hat end | 0..100 % | 30 | off the pages  |
| - | hat sweep | 1..2000 ms | 60 | off the pages  |
| - | hat curve | -100..100 % | 0 | off the pages  |
| - | hat drop | -48..48 st | 0 | off the pages  |
| - | hat tune | 20..4000 Hz | 850 | off the pages  |
| - | hat decay | 5..3000 ms | 110 | off the pages  |
| - | hat level | 0..100 % | 65 | off the pages  |
| - | hat noise | 0..100 % | 70 | off the pages  |
| - | hat band | 100..20000 Hz | 6000 | off the pages  |
| - | hat click | 0..100 % | 10 | off the pages  |
| - | zap tick | 0..4 | 0 | off the pages 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| - | zap scan | 0..4 | 0 | off the pages 0 once, 1 back, 2 loop, 3 swing, 4 random |
| - | zap fm | 0..100 % | 0 | off the pages  |
| - | snare tick | 0..4 | 0 | off the pages 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| - | snare scan | 0..4 | 0 | off the pages 0 once, 1 back, 2 loop, 3 swing, 4 random |
| - | snare fm | 0..100 % | 0 | off the pages  |
| - | clap claps | 1..8 | 3 | off the pages  |
| - | clap spread | 3..40 ms | 11 | off the pages  |
| - | clap random | 0..100 % | 0 | off the pages  |
| - | metal tick | 0..4 | 0 | off the pages 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| - | metal ring | 0..100 % | 0 | off the pages  |
| - | metal ratio | 0..7 | 0 | off the pages 0 root2, 1 root3, 2 fifth, 3 bell, 4 near, 5 pi, 6 octave, 7 wide |
| - | tom tick | 0..4 | 0 | off the pages 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| - | tom scan | 0..4 | 0 | off the pages 0 once, 1 back, 2 loop, 3 swing, 4 random |
| - | tom fm | 0..100 % | 0 | off the pages  |
| - | hat tick | 0..4 | 0 | off the pages 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| - | hat ring | 0..100 % | 0 | off the pages  |
| - | hat ratio | 0..7 | 1 | off the pages 0 root2, 1 root3, 2 fifth, 3 bell, 4 near, 5 pi, 6 octave, 7 wide |

### wavetable

Wavetable, 8 voices: 7 drawn banks of 16 frames and 5 of 64 from the GM font, scanned by position, an envelope and an LFO, into a filter.

- MIT, ELZ_1 platform
- pages: 1-4 sound, 5-8 scan, 9-12 env, 13-16 osc, 17-20 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | position | 0..100 % | 0 |  |
| 2 | scan env | -100..100 % | 40 |  |
| 3 | cutoff | 40..16000 Hz | 8000 |  |
| 4 | reso | 0..95 % | 10 |  |
| 5 | scan lfo | 0..100 % | 0 |  |
| 6 | lfo rate | 0.05..20 Hz | 0.5 |  |
| 7 | lfo sync | 0..8 | 0 | 0 off, 1 4 bar, 2 2 bar, 3 1 bar, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/32 |
| 8 | scan dec | 1..5000 ms | 600 |  |
| 9 | attack | 1..5000 ms | 5 |  |
| 10 | decay | 1..5000 ms | 400 |  |
| 11 | sustain | 0..100 % | 70 |  |
| 12 | release | 1..5000 ms | 300 |  |
| 13 | bank | 0..11 | 0 | 0 basic, 1 pwm, 2 sync, 3 fold, 4 formnt, 5 organ, 6 steps, 7 piano, 8 string, 9 choir, 10 reed, 11 brass |
| 14 | sub | 0..100 % | 0 |  |
| 15 | volume | 0..100 % | 60 |  |
| 16 | spread | 0..100 % | 50 |  |
| 17 | glide | 0..100 % | 0 |  |

### weather

Weather with no notes: wind, rain, surf and fire, each its own level (0 is off and costs nothing). A key stirs them.

- MIT, ELZ_1 platform
- pages: 1-4 mix, 5-8 wind, 9-12 water & fire, 13-16 out

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | wind | 0..100 % | 0 |  |
| 2 | rain | 0..100 % | 100 |  |
| 3 | surf | 0..100 % | 0 |  |
| 4 | fire | 0..100 % | 0 |  |
| 5 | strength | 0..100 % | 50 |  |
| 6 | gusts | 0..100 % | 100 |  |
| 7 | whistle | 0..100 % | 50 |  |
| 8 | rumble | 0..100 % | 50 |  |
| 9 | element | 0..2 | 0 | 0 rain, 1 surf, 2 fire |
| 10 | amount | 0..100 % | 50 |  |
| 11 | drops | 0..100 % | 50 |  |
| 12 | water | 0..100 % | 7 |  |
| 13 | low cut | 20..4000 Hz | 20 |  |
| 14 | high cut | 300..20000 Hz | 20000 |  |
| 15 | width | 0..100 % | 100 |  |
| 16 | swell | 0..10 s | 3 |  |
| - | waves | 4..30 s | 9.5 | off the pages  |
| - | sea | 0..100 % | 32 | off the pages  |
| - | foam | 0..100 % | 50 | off the pages  |
| - | crackle | 0..100 % | 50 | off the pages  |
| - | pops | 0..100 % | 50 | off the pages  |
| - | roar | 0..100 % | 50 | off the pages  |

### wind

Wind with no notes: gusts, a rumble, whistles in the strong ones. A key tunes the whistle and pushes a gust.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | strength | 0..100 % | 50 |  |
| 2 | gusts | 0..100 % | 100 |  |
| 3 | whistle | 0..100 % | 50 |  |
| 4 | tone | 0..100 % | 50 |  |
| 5 | rumble | 0..100 % | 50 |  |
| 6 | width | 0..100 % | 70 |  |
| 7 | swell | 0..10 s | 3 |  |

## INSERT and the sends (effects)

### chorus

Stereo chorus, ensemble or flanger: delayed copies moved by slow LFOs, free or synced to the beat.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 mode

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rate | 0.05..8 Hz | 0.6 |  |
| 2 | depth | 0..100 % | 50 |  |
| 3 | feedback | -95..95 % | 50 |  |
| 4 | mix | 0..100 % | 50 |  |
| 5 | mode | 0..2 | 1 | 0 chorus, 1 ensmbl, 2 flange |
| 6 | sync | 0..8 | 0 | 0 off, 1 4 bar, 2 2 bar, 3 1 bar, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/32 |

### delay

Stereo delay up to 1.5 s: ping-pong from left or right, stereo or mono; darker each repeat; sync sets it in note values; hold keeps the repeats; warp bends them by their own sound.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | time | 10..1500 ms | 375 |  |
| 2 | feedback | 0..95 % | 45 |  |
| 3 | tone | 0..100 % | 60 |  |
| 4 | mix | 0..100 % | 30 |  |
| 5 | sync | 0..9 | 0 | 0 off, 1 1/32, 2 1/16T, 3 1/16, 4 1/8T, 5 1/8, 6 1/8., 7 1/4, 8 1/4., 9 1/2 |
| 6 | hold | 0..1 | 0 |  |
| 7 | warp | 0..100 % | 0 |  |
| 8 | mode | 0..3 | 0 | 0 ping L, 1 ping R, 2 stereo, 3 mono |

### drive

Drive into a soft clipper, a resonant filter, then a bit and sample-rate crusher.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 crush

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | drive | 0..36 dB | 6 |  |
| 2 | cutoff | 40..12000 Hz | 12000 |  |
| 3 | reso | 0..100 % | 10 |  |
| 4 | mix | 0..100 % | 100 |  |
| 5 | type | 0..2 | 0 | 0 low, 1 band, 2 high |
| 6 | bits | 2..16 | 16 |  |
| 7 | rate | 1..32 / | 1 |  |

### filter

A filter to sweep: low, band or high pass, resonance to a ring, a little drive, and the level moving the cutoff.

- MIT, ELZ_1 platform
- pages: 1-4 filter, 5-8 follow

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 30..20000 Hz | 20000 |  |
| 2 | reso | 0..100 % | 0 |  |
| 3 | drive | 0..100 % | 0 |  |
| 4 | type | 0..2 | 0 | 0 low, 1 band, 2 high |
| 5 | follow | -100..100 % | 0 |  |
| 6 | speed | 5..1000 ms | 120 |  |

### grains

Granular: pieces of the last 3 s, layered, moved, pitched, free or on the beat; freeze holds them.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | position | 0..100 % | 20 |  |
| 2 | size | 10..1000 ms | 120 |  |
| 3 | pitch | -24..24 st | 0 |  |
| 4 | density | 0.5..100 /s | 12 |  |
| 5 | spread | 0..100 % | 20 |  |
| 6 | texture | 0..100 % | 30 |  |
| 7 | stereo | 0..100 % | 60 |  |
| 8 | feedback | 0..95 % | 0 |  |
| 9 | freeze | 0..1 | 0 | 0 live, 1 frozen |
| 10 | mix | 0..100 % | 50 |  |
| 11 | sync | 0..8 | 0 | 0 off, 1 4 bar, 2 2 bar, 3 1 bar, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/32 |
| 12 | pitches | 0..3 | 0 | 0 off, 1 8ves, 2 5ths, 3 scale |

### resonator

Six strings tuned to the set's chord: whatever you send rings in key.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 key, 9-12 chord

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | decay | 0.2..20 s | 4 |  |
| 2 | tone | 0..100 % | 60 |  |
| 3 | chord | 0..6 | 2 | 0 octave, 1 fifths, 2 triad, 3 wide, 4 scale, 5 harmon, 6 harm key |
| 4 | mix | 0..100 % | 40 |  |
| 5 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 6 | octave | 1..5 | 3 |  |
| 7 | degree | 1..7 | 1 | 1 1, 2 2, 3 3, 4 4, 5 5, 6 6, 7 7 |
| 8 | chart | 0..6 | 0 | 0 off, 1 1564, 2 1645, 3 2511, 4 6415, 5 1415, 6 1765 |
| 9 | chord len | 1..4 bar | 1 |  |

### reverb

Stereo plate reverb: a dense, smooth, slowly moving tail; shimmer climbs in octaves, freeze holds it.

- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 shape

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | time | 0..100 % | 25 |  |
| 2 | damping | 0..100 % | 50 |  |
| 3 | shimmer | 0..100 % | 0 |  |
| 4 | mix | 0..100 % | 30 |  |
| 5 | diffusion | 0..100 % | 62 |  |
| 6 | drive | 0..100 % | 40 |  |
| 7 | freeze | 0..1 | 0 | 0 live, 1 frozen |
| 8 | predelay | 0..100 ms | 25 |  |

### tape

Worn tape: wow and flutter, saturation, hiss and dulled highs.

- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | wow | 0..100 % | 30 |  |
| 2 | flutter | 0..100 % | 20 |  |
| 3 | sat | 0..100 % | 40 |  |
| 4 | tone | 1000..16000 Hz | 7000 |  |
| 5 | hiss | 0..100 % | 10 |  |
| 6 | mix | 0..100 % | 100 |  |

### tremolo

The volume swung by an LFO: rate and depth. The template to copy (modules/tremolo).

- MIT, your name

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rate | 0.1..20 Hz | 5 |  |
| 2 | depth | 0..100 % | 50 |  |
