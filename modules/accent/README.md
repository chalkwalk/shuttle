# accent: velocity from the music

A MIDI FX for keys without velocity (the panel's send every note at 100). Put it in a track's
MIDI FX slot: each note-on is weighed by a few listeners and its velocity moved up or down.
Every engine answers velocity (louder; mallet and pluck also harder, brighter), but drone (a
key only moves its root).

| page | knob | what it listens to |
|---|---|---|
| accent | **amount** | all of it at once: 0 passes velocity as it came (shows "off") |
| | **metre** | where the note falls in the bar: the one strongest, then the half bar, the beats, the eighths, the sixteenths weakest. A note up to 2 ticks (about 20 ms at 120 bpm) off a place counts as on it. Only while the transport plays. 6/8, 9/8, 12/8: the beat is three eighths |
| | **phrase** | the melody's shape over the last 8 notes: high in the line louder, low softer; a leap of a fourth or more lands louder; a falling line fades |
| | **human** | a slow random walk: never machine-even |
| more | **runs** | how fast notes come, against an eighth note: a run of 32nds soft (ghost notes), a note after a gap strong. A chord's notes (30 ms) share their run |
| | **hands** | a key struck again and again: strong, weak, strong, weak, as two hands |
| | **chord** | a note above all those held (the top voice) louder, below all (the bass) a little louder, in between (inner voices) softer |
| | **swell** | a slow rise and fall over `bars` bars (free time when the transport stops) |
| centre | **keep** | the incoming velocity's share of the centre: 100 "add" (the default) |
| | **base** | the centre for the rest: 100, the panel keys' |
| | **range** | velocity steps up or down at amount 100 % (40) |
| | **bars** | the swell's length (4) |

The listeners' sum (clipped to -1..1) times amount times range is added to the centre:
`velocity = keep x incoming + (1 - keep) x base + sum x amount x range`, then 1-127.

**From a keyboard with velocity**: at keep 100 % ("add") the accents go on top of the player's
own dynamics, so playing softer is still softer; at 0 ("replace") the incoming velocity is
ignored and every note starts from base; between, a share of each. With the panel's keys
(always 100, base 100) keep makes no difference.

At the defaults (amount 60, metre 70, phrase 40, human 25, runs 40, hands 30, chord 30, range
40) a bar of sixteenths in 4/4 goes from about 88 to 117 around 100. Too strong: amount down;
one listener too strong: its own knob.

Not done (ideas for later): syncopation (a note before a strong beat
with none on it: needs to know the next note), note length (needs the note-off: the next
note's decision), pressure or aftertouch where a controller has it.

Test: `tests/host/accent_test.c` (each listener alone as named; keep adds or replaces).
