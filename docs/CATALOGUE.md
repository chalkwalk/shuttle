# Module catalogue

Every module in `modules/`, by the stage it goes in: what it does (the text Shuttle
shows while choosing it) and its parameters, in the order of the encoder pages (four a page;
a module's own page map where it has one, "-" a knob with nothing on it).
Made by `make catalogue` (`deskrack -C`) from the modules themselves; do not edit.

## SOURCE and MIDI FX (MIDI modules)

### accent

Velocity from the music: the beat, the melody's shape, runs, repeats, chords, a human drift.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 feel, 9-12 centre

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
- pages: 1-4 play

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
- pages: 1-4 play, 5-8 voicing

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
- pages: 1-4 play, 5-8 pattern, 9-12 time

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

### hold

Holds the notes you play: latches them, or freezes them so no key changes them.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | freeze | 0..1 | 0 |  |
| 2 | pass | 0..1 | 1 |  |
| 3 | restart | 0..1 | 1 |  |
| - | note 1 | 0..16383 | 0 | off the pages  |
| - | note 2 | 0..16383 | 0 | off the pages  |
| - | note 3 | 0..16383 | 0 | off the pages  |
| - | note 4 | 0..16383 | 0 | off the pages  |
| - | note 5 | 0..16383 | 0 | off the pages  |
| - | note 6 | 0..16383 | 0 | off the pages  |
| - | note 7 | 0..16383 | 0 | off the pages  |
| - | note 8 | 0..16383 | 0 | off the pages  |
| - | note 9 | 0..16383 | 0 | off the pages  |
| - | note 10 | 0..16383 | 0 | off the pages  |
| - | note 11 | 0..16383 | 0 | off the pages  |
| - | note 12 | 0..16383 | 0 | off the pages  |
| - | note 13 | 0..16383 | 0 | off the pages  |
| - | note 14 | 0..16383 | 0 | off the pages  |
| - | note 15 | 0..16383 | 0 | off the pages  |
| - | note 16 | 0..16383 | 0 | off the pages  |

### lanes

Euclidean drum lanes: up to five, each a note with its own steps, beats and offset.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 lane 1, 9-12 lane 2, 13-16 lane 3, 17-20 lane 4, 21-24 lane 5, 25-28 lane 1, 29-32 lane 2, 33-36 lane 3, 37-40 lane 4, 41-44 lane 5

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rate | -2..8 /bt | 4 |  |
| 2 | gate | 5..100 % | 50 |  |
| 3 | accent | 0..100 % | 20 |  |
| 4 | - | | | |
| 5 | 1 steps | 1..32 | 16 |  |
| 6 | 1 beats | 0..32 | 4 |  |
| 7 | 1 offset | 0..31 | 0 |  |
| 8 | 1 chance | 0..100 % | 100 |  |
| 9 | 2 steps | 1..32 | 16 |  |
| 10 | 2 beats | 0..32 | 2 |  |
| 11 | 2 offset | 0..31 | 4 |  |
| 12 | 2 chance | 0..100 % | 100 |  |
| 13 | 3 steps | 1..32 | 16 |  |
| 14 | 3 beats | 0..32 | 4 |  |
| 15 | 3 offset | 0..31 | 2 |  |
| 16 | 3 chance | 0..100 % | 100 |  |
| 17 | 4 steps | 1..32 | 16 |  |
| 18 | 4 beats | 0..32 | 0 |  |
| 19 | 4 offset | 0..31 | 0 |  |
| 20 | 4 chance | 0..100 % | 100 |  |
| 21 | 5 steps | 1..32 | 16 |  |
| 22 | 5 beats | 0..32 | 0 |  |
| 23 | 5 offset | 0..31 | 2 |  |
| 24 | 5 chance | 0..100 % | 100 |  |
| 25 | 1 note | 0..127 | 36 |  |
| 26 | 1 vel | 1..127 | 110 |  |
| 27 | - | | | |
| 28 | - | | | |
| 29 | 2 note | 0..127 | 38 |  |
| 30 | 2 vel | 1..127 | 100 |  |
| 31 | - | | | |
| 32 | - | | | |
| 33 | 3 note | 0..127 | 42 |  |
| 34 | 3 vel | 1..127 | 80 |  |
| 35 | - | | | |
| 36 | - | | | |
| 37 | 4 note | 0..127 | 39 |  |
| 38 | 4 vel | 1..127 | 100 |  |
| 39 | - | | | |
| 40 | - | | | |
| 41 | 5 note | 0..127 | 46 |  |
| 42 | 5 vel | 1..127 | 90 |  |

### melody

Writes a melody in a key along a phrase, chord tones on strong beats; the chords too, or alone.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 key, 9-12 chords, 13-16 range, 17-20 feel

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..3 | 1 | 0 off, 1 melody, 2 chords, 3 both |
| 2 | density | 0..100 % | 80 |  |
| 3 | step len | 0..15 | 13 | 0 4/1, 1 2/1, 2 1/1, 3 1/2., 4 1/2, 5 1/4., 6 1/2T, 7 1/4, 8 1/8., 9 1/4T, 10 1/8, 11 1/16., 12 1/8T, 13 1/16, 14 1/16T, 15 1/32 |
| 4 | contour | 0..4 | 3 | 0 walk, 1 rise, 2 fall, 3 arch, 4 wave |
| 5 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 6 | scale | 0..5 | 0 | 0 Diaton, 1 Penta, 2 Triad, 3 Whole, 4 Dimin, 5 Chroma |
| 7 | bright | -1..6 | -1 | -1 key, 0 Lydian, 1 Ionian, 2 Mixo, 3 Dorian, 4 Aeol, 5 Phryg, 6 Locr |
| 8 | variant | 0..99 | 1 |  |
| 9 | chords | 0..7 | 2 | 0 off, 1 held, 2 1564, 3 1645, 4 2511, 5 6415, 6 1415, 7 1765 |
| 10 | chord len | 1..4 bar | 1 |  |
| 11 | notes | 1..5 | 3 |  |
| 12 | hits | 0..7 | 0 | 0 held, 1 1/bar, 2 2/bar, 3 3/bar, 4 4/bar, 5 6/bar, 6 8/bar, 7 16/bar |
| 13 | centre | 36..96 | 67 |  |
| 14 | range | 5..24 st | 12 |  |
| 15 | smooth | 0..4 | 2 |  |
| 16 | phrase | 0..16 bar | 4 |  |
| 17 | gate | 5..100 % | 70 |  |
| 18 | velocity | 1..127 | 96 |  |

### metric

Notes by their place in the bar: strong beats louder, weak ones dropped.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 feel, 9-12 time

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | meter | 0..16 | 0 |  |
| 2 | unit | 0..1 | 0 | 0 /4, 1 /8 |
| 3 | density | 1..100 % | 100 |  |
| 4 | musical | 0..2 | 2 | 0 unif, 1 mixed, 2 metric |
| 5 | accent | 0..100 % | 50 |  |
| 6 | velocity | 0..2 | 2 | 0 off, 1 set, 2 mix |
| 7 | centre | 1..127 | 80 |  |
| 8 | - | | | |
| 9 | select | 0..1 | 0 | 0 scrub, 1 reroll |
| 10 | loop | 1..8 bar | 1 |  |

### scale

Moves notes into a key (or drops the others), then shifts them by degrees.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 key

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..2 | 1 | 0 off, 1 snap, 2 filter |
| 2 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 3 | scale | 0..5 | 0 | 0 Diaton, 1 Penta, 2 Triad, 3 Whole, 4 Dimin, 5 Chroma |
| 4 | bright | -1..6 | -1 | -1 key, 0 Lydian, 1 Ionian, 2 Mixo, 3 Dorian, 4 Aeol, 5 Phryg, 6 Locr |
| 5 | modifier | 0..6 | 0 | 0 none, 1 Harm, 2 Neap, 3 HarMaj, 4 Melod, 5 DblHar, 6 Blues |
| 6 | shift | -7..7 deg | 0 |  |

### seq

Up to 64 steps: REC records as it plays (length rec: the take's), the step page writes them.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..1 | 1 | 0 off, 1 run |
| 2 | length | 0..64 | 0 |  |
| 3 | step len | 0..15 | 13 | 0 4/1, 1 2/1, 2 1/1, 3 1/2., 4 1/2, 5 1/4., 6 1/2T, 7 1/4, 8 1/8., 9 1/4T, 10 1/8, 11 1/16., 12 1/8T, 13 1/16, 14 1/16T, 15 1/32 |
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
| - | step len | 0..15 | 13 | off the pages 0 4/1, 1 2/1, 2 1/1, 3 1/2., 4 1/2, 5 1/4., 6 1/2T, 7 1/4, 8 1/8., 9 1/4T, 10 1/8, 11 1/16., 12 1/8T, 13 1/16, 14 1/16T, 15 1/32 |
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

### seq2

A piano roll: notes fall onto the keys. REC records as played (length rec: the take sets it).

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 pattern

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | length | 0..128 | 0 |  |
| 2 | quantize | 0..4 | 0 | 0 off, 1 1/32, 2 1/16, 3 1/8, 4 1/4 |
| 3 | zoom | 4..32 | 16 |  |
| 4 | octaves | 1..3 | 3 |  |
| 5 | at | 0..127 | 0 |  |
| 6 | key | 0..127 | 60 |  |
| 7 | note len | 0..64 | 0 |  |
| 8 | note vel | 1..127 | 100 |  |
| - | low | 0..6 | 2 | off the pages 0 C0, 1 C1, 2 C2, 3 C3, 4 C4, 5 C5, 6 C6 |
| - | rec mode | 0..1 | 0 | off the pages 0 dub, 1 replace |

### turing

Looping random notes from the held keys; change sets how often the loop mutates.

- SOURCE only (it makes its own notes)
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 feel, 9-12 time

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..2 | 1 | 0 off, 1 held, 2 free |
| 2 | length | 2..16 | 8 |  |
| 3 | change | 0..100 % | 10 |  |
| 4 | range | 1..4 oct | 2 |  |
| 5 | density | 0..100 % | 75 |  |
| 6 | accent | 0..100 % | 40 |  |
| 7 | gate | 5..100 % | 60 |  |
| 8 | - | | | |
| 9 | rate | -2..8 /bt | 4 |  |
| 10 | stopped | 0..1 | 0 | 0 plays, 1 waits |

### vary

Notes dropped, ratcheted, an octave off or softer by chance, free or the same each loop.

- SOURCE or MIDI FX
- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 feel

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | chance | 0..100 % | 100 |  |
| 2 | skip | 0..8 | 0 |  |
| 3 | repeat | 0..100 % | 0 |  |
| 4 | hits | 2..8 | 3 |  |
| 5 | octave | -100..100 % | 0 |  |
| 6 | soften | 0..100 % | 0 |  |
| 7 | rate | 2..8 /bt | 4 |  |
| 8 | loop | 0..8 bar | 0 |  |

## VOICE (engines)

### acid

Mono bass: saw or square into a resonant 4-pole filter; loud notes accent, overlaps slide.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 tone, 9-12 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 30..8000 Hz | 350 |  |
| 2 | reso | 0..100 % | 70 |  |
| 3 | env mod | 0..100 % | 60 |  |
| 4 | decay | 30..3000 ms | 300 |  |
| 5 | wave | 0..1 | 0 |  |
| 6 | drive | 0..100 % | 20 |  |
| 7 | accent | 0..100 % | 60 |  |
| 8 | slide | 5..500 ms | 60 |  |
| 9 | tune | -12..12 st | 0 |  |
| 10 | volume | 0..100 % | 60 |  |

### blow

Blown pipes: sax, trumpet, whistle, recorder, pan pipes; a player shapes each note.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 motion

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | model | 0..4 | 0 | 0 sax, 1 trumpet, 2 whistle, 3 recorder, 4 panpipe |
| 2 | breath | 0..100 % | 70 |  |
| 3 | tone | 0..100 % | 50 |  |
| 4 | noise | 0..100 % | 30 |  |
| 5 | vibrato | 0..100 % | 40 |  |
| 6 | expr | 0..100 % | 70 |  |
| 7 | scoop | 0..100 % | 50 |  |
| 8 | glide | 0..400 ms | 60 |  |

### chiptune

Chiptune: a square arpeggiating a chord over a triangle bass, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 env, 9-12 motion, 13-16 voice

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

No notes: slow partials on the set's key. A key moves the root; a mute swells away.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 key, 9-12 tone, 13-16 motion

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | tone | 0..100 % | 50 |  |
| 2 | motion | 0..100 % | 40 |  |
| 3 | choir | 0..100 % | 0 |  |
| 4 | breath | 0..100 % | 0 |  |
| 5 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 6 | octave | 1..4 | 2 |  |
| 7 | degree | 1..7 | 1 | 1 1, 2 2, 3 3, 4 4, 5 5, 6 6, 7 7 |
| 8 | chart | 0..6 | 0 | 0 off, 1 1564, 2 1645, 3 2511, 4 6415, 5 1415, 6 1765 |
| 9 | spread | 0..100 % | 50 |  |
| 10 | air | 0..100 % | 10 |  |
| 11 | vowel | 0..100 % | 50 |  |
| 12 | stack | 0..100 % | 0 |  |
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

A fire, no notes: a low roar, crackles in runs, a deep pop now and then. A key stokes it.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 tone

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

Matrix FM, 6 voices: four operators, any into any, an envelope each. Bells, keys, bass.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 op 1, 9-12 op 2, 13-16 op 3, 17-20 op 4, 21-24 into 1, 25-28 into 2, 29-32 into 3, 33-36 into 4, 37-40 op 1, 41-44 op 2, 45-48 op 3, 49-52 op 4, 53-56 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | depth | 0..200 % | 100 |  |
| 2 | time | 25..400 % | 100 |  |
| 3 | velocity | 0..100 % | 50 |  |
| 4 | volume | 0..100 % | 60 |  |
| 5 | ratio 1 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 6 | fine 1 | 0.5..1.5 x | 1 |  |
| 7 | detune 1 | -50..50 ct | 0 |  |
| 8 | out 1 | -100..100 % | 100 |  |
| 9 | ratio 2 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 10 | fine 2 | 0.5..1.5 x | 1 |  |
| 11 | detune 2 | -50..50 ct | 0 |  |
| 12 | out 2 | -100..100 % | 0 |  |
| 13 | ratio 3 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 14 | fine 3 | 0.5..1.5 x | 1 |  |
| 15 | detune 3 | -50..50 ct | 0 |  |
| 16 | out 3 | -100..100 % | 60 |  |
| 17 | ratio 4 | 0..19 | 17 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 18 | fine 4 | 0.5..1.5 x | 1 |  |
| 19 | detune 4 | -50..50 ct | 0 |  |
| 20 | out 4 | -100..100 % | 0 |  |
| 21 | fb 1 | -100..100 % | 0 |  |
| 22 | 2>1 | -100..100 % | 50 |  |
| 23 | 3>1 | -100..100 % | 0 |  |
| 24 | 4>1 | -100..100 % | 0 |  |
| 25 | 1>2 | -100..100 % | 0 |  |
| 26 | fb 2 | -100..100 % | 0 |  |
| 27 | 3>2 | -100..100 % | 0 |  |
| 28 | 4>2 | -100..100 % | 0 |  |
| 29 | 1>3 | -100..100 % | 0 |  |
| 30 | 2>3 | -100..100 % | 0 |  |
| 31 | fb 3 | -100..100 % | 0 |  |
| 32 | 4>3 | -100..100 % | 30 |  |
| 33 | 1>4 | -100..100 % | 0 |  |
| 34 | 2>4 | -100..100 % | 0 |  |
| 35 | 3>4 | -100..100 % | 0 |  |
| 36 | fb 4 | -100..100 % | 0 |  |
| 37 | atk 1 | 1..5000 ms | 2 |  |
| 38 | dec 1 | 10..10000 ms | 1500 |  |
| 39 | sus 1 | 0..100 % | 30 |  |
| 40 | rel 1 | 5..5000 ms | 300 |  |
| 41 | atk 2 | 1..5000 ms | 2 |  |
| 42 | dec 2 | 10..10000 ms | 600 |  |
| 43 | sus 2 | 0..100 % | 20 |  |
| 44 | rel 2 | 5..5000 ms | 300 |  |
| 45 | atk 3 | 1..5000 ms | 2 |  |
| 46 | dec 3 | 10..10000 ms | 1500 |  |
| 47 | sus 3 | 0..100 % | 30 |  |
| 48 | rel 3 | 5..5000 ms | 300 |  |
| 49 | atk 4 | 1..5000 ms | 2 |  |
| 50 | dec 4 | 10..10000 ms | 600 |  |
| 51 | sus 4 | 0..100 % | 20 |  |
| 52 | rel 4 | 5..5000 ms | 300 |  |
| 53 | spread | 0..100 % | 50 |  |
| 54 | glide | 0..100 % | 0 |  |

### fm2

Two-operator FM, 6 voices: each into the other and itself. Shelved: fm with two costs the same.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 op 1, 9-12 op 2, 13-16 into 1, 17-20 into 2, 21-24 op 1, 25-28 op 2, 29-32 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | depth | 0..200 % | 100 |  |
| 2 | time | 25..400 % | 100 |  |
| 3 | velocity | 0..100 % | 50 |  |
| 4 | volume | 0..100 % | 60 |  |
| 5 | ratio 1 | 0..19 | 1 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 6 | fine 1 | 0.5..1.5 x | 1 |  |
| 7 | detune 1 | -50..50 ct | 0 |  |
| 8 | out 1 | -100..100 % | 100 |  |
| 9 | ratio 2 | 0..19 | 3 | 0 0.5, 1 1, 2 1.41, 3 2, 4 2.5, 5 3, 6 3.5, 7 4, 8 5, 9 6, 10 7, 11 8, 12 9, 13 10, 14 11, 15 12, 16 13, 17 14, 18 15, 19 16 |
| 10 | fine 2 | 0.5..1.5 x | 1 |  |
| 11 | detune 2 | -50..50 ct | 0 |  |
| 12 | out 2 | -100..100 % | 0 |  |
| 13 | fb 1 | -100..100 % | 0 |  |
| 14 | 2>1 | -100..100 % | 45 |  |
| 15 | - | | | |
| 16 | - | | | |
| 17 | 1>2 | -100..100 % | 0 |  |
| 18 | fb 2 | -100..100 % | 0 |  |
| 19 | - | | | |
| 20 | - | | | |
| 21 | atk 1 | 1..5000 ms | 2 |  |
| 22 | dec 1 | 10..10000 ms | 800 |  |
| 23 | sus 1 | 0..100 % | 0 |  |
| 24 | rel 1 | 5..5000 ms | 200 |  |
| 25 | atk 2 | 1..5000 ms | 2 |  |
| 26 | dec 2 | 10..10000 ms | 500 |  |
| 27 | sus 2 | 0..100 % | 0 |  |
| 28 | rel 2 | 5..5000 ms | 200 |  |
| 29 | spread | 0..100 % | 50 |  |
| 30 | glide | 0..100 % | 0 |  |

### fold

Waveshaper and wavefolder, poly: a slope shaped and folded, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 env, 9-12 motion, 13-16 voice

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
- pages: 1-4 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | program | 0..128 | 0 |  |
| 2 | volume | 0..100 % | 70 |  |

### macro

Macro oscillator, mono: 24 models, from analogue and FM to speech, strings and drums.

- mono: Shuttle runs it as several voices (MIX voices)
- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 env, 9-12 voice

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
- pages: 1-4 play, 5-8 env, 9-12 voice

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
- pages: 1-4 play, 5-8 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | structure | 0..100 % | 25 |  |
| 2 | brightness | 0..100 % | 50 |  |
| 3 | damping | 0..100 % | 50 |  |
| 4 | position | 0..100 % | 70 |  |
| 5 | exciter | 0..100 % | 20 |  |
| 6 | bow | 0..100 % | 0 |  |
| 7 | voices | 1..4 | 2 |  |
| 8 | volume | 0..100 % | 70 |  |

### organism

Eight sines in pairs on the set's key, each modulating the next in a ring. A key moves the root.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 key, 9-12 tone

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cross | 0..100 % | 30 |  |
| 2 | self | 0..100 % | 15 |  |
| 3 | hyper | 0..100 % | 50 |  |
| 4 | rate | 0.05..12 Hz | 0.7 |  |
| 5 | root | -1..11 | -1 | -1 key, 0 C, 1 C#, 2 D, 3 Eb, 4 E, 5 F, 6 F#, 7 G, 8 Ab, 9 A, 10 Bb, 11 B |
| 6 | octave | 1..4 | 2 |  |
| 7 | pairs | 1..4 | 4 |  |
| 8 | swell | 0..10 s | 3 |  |
| 9 | beat | 0..100 % | 30 |  |
| 10 | motion | 0..100 % | 50 |  |
| 11 | grit | 0..100 % | 0 |  |
| 12 | mode | 0..2 | 0 | 0 and, 1 or, 2 xor |

### pd

Phase distortion, poly: a sine bent by a second oscillator, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 env, 9-12 motion, 13-16 voice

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
- pages: 1-4 play, 5-8 env, 9-12 voice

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
- pages: 1-4 play, 5-8 source, 9-12 env

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 40..16000 Hz | 2000 |  |
| 2 | reso | 0..95 % | 20 |  |
| 3 | env amt | 0..6 oct | 2 |  |
| 4 | width | 5..95 % | 50 |  |
| 5 | wave | 0..1 | 0 |  |
| 6 | spread | 0..100 % | 50 |  |
| 7 | volume | 0..100 % | 60 |  |
| 8 | - | | | |
| 9 | attack | 1..5000 ms | 5 |  |
| 10 | decay | 1..5000 ms | 300 |  |
| 11 | sustain | 0..100 % | 60 |  |
| 12 | release | 1..5000 ms | 300 |  |

### rain

Rain, no notes: far drops, near ones pattering, a few on water. A key brings a shower.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 tone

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
- pages: 1-4 play, 5-8 slice, 9-12 env, 13-16 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | mode | 0..1 | 0 | 0 keys, 1 chromatic |
| 2 | slice | -1..47 | 0 |  |
| 3 | level | 0..100 % | 100 |  |
| 4 | speed | 0.25..4 x | 1 |  |
| 5 | start | 0..100 % | 0 |  |
| 6 | end | 0..100 % | 100 |  |
| 7 | reverse | 0..1 | 0 | 0 forward, 1 reverse |
| 8 | loop | 0..1 | 0 | 0 off, 1 on |
| 9 | attack | 0..100 % | 0 |  |
| 10 | decay | 0..100 % | 100 |  |
| 11 | gate | 0..1 | 0 | 0 off, 1 on |
| 12 | choke | 0..4 | 0 |  |
| 13 | root | 0..127 | 60 |  |
| 14 | fine | -100..100 ct | 0 |  |
| 15 | tune | -24..24 st | 0 |  |
| 16 | beats | 0..64 | 0 |  |
| - | tempo | 0..300 BPM | 0 | off the pages  |
| - | follow | 0..1 | 0 | off the pages 0 off, 1 on |

### speech

Speech, poly: formants, SAM and LPC words, after Emilie Gillet.

- MIT, after Emilie Gillet
- pages: 1-4 play, 5-8 env, 9-12 motion, 13-16 voice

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

Waves on a shore, no notes: swell, crash, foam, the sea between. A key brings a wave.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 tone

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
- pages: 1-4 play, 5-8 env, 9-12 motion, 13-16 voice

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
- pages: 1-4 play, 5-8 kick, 9-12 zap, 13-16 snare, 17-20 clap, 21-24 metal, 25-28 tom, 29-32 hat, 33-36 kick, 37-40 zap, 41-44 snare, 45-48 clap, 49-52 metal, 53-56 tom, 57-60 hat, 61-64 kick, 65-68 zap, 69-72 snare, 73-76 clap, 77-80 metal, 81-84 tom, 85-88 hat, 89-92 kick, 93-96 zap, 97-100 snare, 101-104 clap, 105-108 metal, 109-112 tom, 113-116 hat

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | tone | -100..100 % | 0 |  |
| 2 | decay | -100..100 % | 0 |  |
| 3 | crunch | 0..100 % | 10 |  |
| 4 | volume | 0..100 % | 70 |  |
| 5 | kick bank | 0..11 | 0 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 6 | kick start | 0..100 % | 25 |  |
| 7 | kick end | 0..100 % | 0 |  |
| 8 | kick sweep | 1..2000 ms | 70 |  |
| 9 | zap bank | 0..11 | 3 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 10 | zap start | 0..100 % | 100 |  |
| 11 | zap end | 0..100 % | 0 |  |
| 12 | zap sweep | 1..2000 ms | 140 |  |
| 13 | snare bank | 0..11 | 4 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 14 | snare start | 0..100 % | 55 |  |
| 15 | snare end | 0..100 % | 15 |  |
| 16 | snare sweep | 1..2000 ms | 90 |  |
| 17 | clap bank | 0..11 | 2 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 18 | clap start | 0..100 % | 40 |  |
| 19 | clap end | 0..100 % | 40 |  |
| 20 | clap sweep | 1..2000 ms | 10 |  |
| 21 | metal bank | 0..11 | 5 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 22 | metal start | 0..100 % | 60 |  |
| 23 | metal end | 0..100 % | 15 |  |
| 24 | metal sweep | 1..2000 ms | 300 |  |
| 25 | tom bank | 0..11 | 0 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 26 | tom start | 0..100 % | 45 |  |
| 27 | tom end | 0..100 % | 5 |  |
| 28 | tom sweep | 1..2000 ms | 110 |  |
| 29 | hat bank | 0..11 | 5 | 0 sine, 1 trisq, 2 pulse, 3 sync, 4 tilt, 5 metal, 6 bits, 7 formnt, 8 crush, 9 fold, 10 noisy, 11 comb |
| 30 | hat start | 0..100 % | 55 |  |
| 31 | hat end | 0..100 % | 30 |  |
| 32 | hat sweep | 1..2000 ms | 60 |  |
| 33 | kick tune | 20..4000 Hz | 48 |  |
| 34 | kick curve | -100..100 % | 60 |  |
| 35 | kick drop | -48..48 st | 26 |  |
| 36 | - | | | |
| 37 | zap tune | 20..4000 Hz | 140 |  |
| 38 | zap curve | -100..100 % | 50 |  |
| 39 | zap drop | -48..48 st | 36 |  |
| 40 | - | | | |
| 41 | snare tune | 20..4000 Hz | 190 |  |
| 42 | snare curve | -100..100 % | 30 |  |
| 43 | snare drop | -48..48 st | 10 |  |
| 44 | - | | | |
| 45 | clap tune | 20..4000 Hz | 900 |  |
| 46 | clap curve | -100..100 % | 0 |  |
| 47 | clap drop | -48..48 st | 0 |  |
| 48 | - | | | |
| 49 | metal tune | 20..4000 Hz | 540 |  |
| 50 | metal curve | -100..100 % | 0 |  |
| 51 | metal drop | -48..48 st | 0 |  |
| 52 | - | | | |
| 53 | tom tune | 20..4000 Hz | 105 |  |
| 54 | tom curve | -100..100 % | 40 |  |
| 55 | tom drop | -48..48 st | 7 |  |
| 56 | - | | | |
| 57 | hat tune | 20..4000 Hz | 850 |  |
| 58 | hat curve | -100..100 % | 0 |  |
| 59 | hat drop | -48..48 st | 0 |  |
| 60 | - | | | |
| 61 | kick level | 0..100 % | 80 |  |
| 62 | kick decay | 5..3000 ms | 420 |  |
| 63 | kick noise | 0..100 % | 0 |  |
| 64 | kick band | 100..20000 Hz | 2000 |  |
| 65 | zap level | 0..100 % | 70 |  |
| 66 | zap decay | 5..3000 ms | 180 |  |
| 67 | zap noise | 0..100 % | 0 |  |
| 68 | zap band | 100..20000 Hz | 4000 |  |
| 69 | snare level | 0..100 % | 85 |  |
| 70 | snare decay | 5..3000 ms | 230 |  |
| 71 | snare noise | 0..100 % | 65 |  |
| 72 | snare band | 100..20000 Hz | 3800 |  |
| 73 | clap level | 0..100 % | 80 |  |
| 74 | clap decay | 5..3000 ms | 240 |  |
| 75 | clap noise | 0..100 % | 90 |  |
| 76 | clap band | 100..20000 Hz | 1300 |  |
| 77 | metal level | 0..100 % | 70 |  |
| 78 | metal decay | 5..3000 ms | 520 |  |
| 79 | metal noise | 0..100 % | 10 |  |
| 80 | metal band | 100..20000 Hz | 8000 |  |
| 81 | tom level | 0..100 % | 55 |  |
| 82 | tom decay | 5..3000 ms | 360 |  |
| 83 | tom noise | 0..100 % | 10 |  |
| 84 | tom band | 100..20000 Hz | 1500 |  |
| 85 | hat level | 0..100 % | 65 |  |
| 86 | hat decay | 5..3000 ms | 110 |  |
| 87 | hat noise | 0..100 % | 70 |  |
| 88 | hat band | 100..20000 Hz | 6000 |  |
| 89 | kick click | 0..100 % | 20 |  |
| 90 | kick tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 91 | kick scan | 0..4 | 0 | 0 once, 1 back, 2 loop, 3 swing, 4 random |
| 92 | kick fm | 0..100 % | 0 |  |
| 93 | zap click | 0..100 % | 0 |  |
| 94 | zap tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 95 | zap scan | 0..4 | 0 | 0 once, 1 back, 2 loop, 3 swing, 4 random |
| 96 | zap fm | 0..100 % | 0 |  |
| 97 | snare click | 0..100 % | 25 |  |
| 98 | snare tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 99 | snare scan | 0..4 | 0 | 0 once, 1 back, 2 loop, 3 swing, 4 random |
| 100 | snare fm | 0..100 % | 0 |  |
| 101 | clap click | 0..100 % | 0 |  |
| 102 | clap claps | 1..8 | 3 |  |
| 103 | clap spread | 3..40 ms | 11 |  |
| 104 | clap random | 0..100 % | 0 |  |
| 105 | metal click | 0..100 % | 20 |  |
| 106 | metal tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 107 | metal ring | 0..100 % | 0 |  |
| 108 | metal ratio | 0..7 | 0 | 0 root2, 1 root3, 2 fifth, 3 bell, 4 near, 5 pi, 6 octave, 7 wide |
| 109 | tom click | 0..100 % | 25 |  |
| 110 | tom tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 111 | tom scan | 0..4 | 0 | 0 once, 1 back, 2 loop, 3 swing, 4 random |
| 112 | tom fm | 0..100 % | 0 |  |
| 113 | hat click | 0..100 % | 10 |  |
| 114 | hat tick | 0..4 | 0 | 0 noise, 1 pulse, 2 chirp, 3 sine, 4 thump |
| 115 | hat ring | 0..100 % | 0 |  |
| 116 | hat ratio | 0..7 | 1 | 0 root2, 1 root3, 2 fifth, 3 bell, 4 near, 5 pi, 6 octave, 7 wide |

### wavetable

Wavetable, 8 voices: 7 drawn banks, 5 from the GM font, scanned by envelope and LFO.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 source, 9-12 env, 13-16 scan, 17-20 voice

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | position | 0..100 % | 0 |  |
| 2 | scan env | -100..100 % | 40 |  |
| 3 | cutoff | 40..16000 Hz | 8000 |  |
| 4 | reso | 0..95 % | 10 |  |
| 5 | bank | 0..11 | 0 | 0 basic, 1 pwm, 2 sync, 3 fold, 4 formnt, 5 organ, 6 steps, 7 piano, 8 string, 9 choir, 10 reed, 11 brass |
| 6 | sub | 0..100 % | 0 |  |
| 7 | lfo sync | 0..8 | 0 | 0 off, 1 4 bar, 2 2 bar, 3 1 bar, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/32 |
| 8 | - | | | |
| 9 | attack | 1..5000 ms | 5 |  |
| 10 | decay | 1..5000 ms | 400 |  |
| 11 | sustain | 0..100 % | 70 |  |
| 12 | release | 1..5000 ms | 300 |  |
| 13 | scan att | 1..5000 ms | 1 |  |
| 14 | scan dec | 1..5000 ms | 600 |  |
| 15 | scan lfo | 0..100 % | 0 |  |
| 16 | lfo rate | 0.05..20 Hz | 0.5 |  |
| 17 | volume | 0..100 % | 60 |  |
| 18 | spread | 0..100 % | 50 |  |
| 19 | glide | 0..100 % | 0 |  |

### weather

No notes: wind, rain, surf and fire, a level each (0 is off and free). A key stirs them.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 wind, 9-12 rain, 13-16 surf, 17-20 fire, 21-24 tone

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
| 9 | amount | 0..100 % | 50 |  |
| 10 | drops | 0..100 % | 50 |  |
| 11 | water | 0..100 % | 7 |  |
| 12 | - | | | |
| 13 | waves | 4..30 s | 9.5 |  |
| 14 | sea | 0..100 % | 32 |  |
| 15 | foam | 0..100 % | 50 |  |
| 16 | - | | | |
| 17 | crackle | 0..100 % | 50 |  |
| 18 | pops | 0..100 % | 50 |  |
| 19 | roar | 0..100 % | 50 |  |
| 20 | - | | | |
| 21 | low cut | 20..4000 Hz | 20 |  |
| 22 | high cut | 300..20000 Hz | 20000 |  |
| 23 | width | 0..100 % | 100 |  |
| 24 | swell | 0..10 s | 3 |  |

### wind

Wind, no notes: gusts, a rumble, whistles. A key tunes the whistle and pushes a gust.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 voice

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

Stereo chorus, ensemble or flanger: copies moved by slow LFOs, free or on the beat.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rate | 0.05..8 Hz | 0.6 |  |
| 2 | depth | 0..100 % | 50 |  |
| 3 | feedback | -95..95 % | 50 |  |
| 4 | mix | 0..100 % | 50 |  |
| 5 | mode | 0..2 | 1 | 0 chorus, 1 ensmbl, 2 flange |
| 6 | sync | 0..8 | 0 | 0 off, 1 4 bar, 2 2 bar, 3 1 bar, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/32 |

### delay

Stereo delay to 1.5 s, ping-pong or not, darker each time; hold keeps it, warp bends it.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 time

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | time | 10..1500 ms | 375 |  |
| 2 | feedback | 0..95 % | 45 |  |
| 3 | tone | 0..100 % | 60 |  |
| 4 | mix | 0..100 % | 30 |  |
| 5 | beat | 0..13 | 0 | 0 off, 1 1/32, 2 1/16T, 3 1/16, 4 1/8T, 5 1/16., 6 1/8, 7 1/4T, 8 1/8., 9 1/4, 10 1/2T, 11 1/4., 12 1/2, 13 1/2. |
| 6 | hold | 0..1 | 0 |  |
| 7 | warp | 0..100 % | 0 |  |
| 8 | mode | 0..3 | 0 | 0 ping L, 1 ping R, 2 stereo, 3 mono |

### drive

Drive into a soft clipper, a resonant filter, then a bit and sample-rate crusher.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape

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

A filter to sweep: low, band or high pass, resonance to a ring, drive; the level moves it.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | cutoff | 30..20000 Hz | 20000 |  |
| 2 | reso | 0..100 % | 0 |  |
| 3 | drive | 0..100 % | 0 |  |
| 4 | type | 0..2 | 0 | 0 low, 1 band, 2 high |
| 5 | follow | -100..100 % | 0 |  |
| 6 | speed | 5..1000 ms | 120 |  |

### grains

Granular: pieces of the last 3 s, layered, pitched, free or on the beat; freeze holds them.

- MIT, ELZ_1 platform
- pages: 1-4 play, 5-8 shape, 9-12 time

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
- pages: 1-4 play, 5-8 key, 9-12 time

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

Plate reverb: a dense, slowly moving tail; shimmer climbs in octaves, freeze holds it.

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
- pages: 1-4 play, 5-8 shape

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
- pages: 1-4 play

| # | parameter | range | default | |
|---|---|---|---|---|
| 1 | rate | 0.1..20 Hz | 5 |  |
| 2 | depth | 0..100 % | 50 |  |
