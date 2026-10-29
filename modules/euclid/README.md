# euclid: a Euclidean arpeggiator

A MIDI module (MIT) for the rack's MIDI slot. It takes the idea of Chalkwalk's
[euclidean-arp](https://github.com/chalkwalk/euclidean-arp) prototype and
[Arps Euclidya](https://github.com/chalkwalk/arps-euclidya), written fresh in C for the unit. No code was copied.

Two Euclidean rhythms run separately:

- the **pattern** (`pat steps`, `pat beats`, `pat offset`) walks along the arpeggio.
  Where it rests, that note is skipped and the next one is tried;
- the **rhythm** (`rhy steps`, `rhy beats`, `rhy offset`) walks along the clock
  (`tempo`, `rate` steps per beat) and says which steps sound. Each note is held until
  the next rhythm onset, times `gate`.

E(k, n) follows chalkwalk-music's `Euclidean.h`: step *i* is an onset iff
`(i·k) mod n < k`. Step 0 is always an onset, and the offset rotates the pattern forward, so E(3,8) = `x..x..x.`.

Modes: off (everything passes through), up, down, up-down, up-down with both ends
repeated, converge, diverge, as played, random, chord, chordN. **chordN** plays `notes` of the
held notes at a time, walking through every combination of that many in `order` (up, down, up-down,
up-down with both ends, converge, diverge); the pattern skips combinations as it skips notes.
Four drum keys held with `notes` 2 give six ways of hitting two at once. 24 notes at most. It is
euclidean-arp's mode and Arps Euclidya's ChordN, written fresh; `Max Chord Extend` isn't here. `octaves` (1-4) extends the
held notes upwards. The first note after silence restarts both rhythms (key sync).
Messages other than notes always pass through.

Test: `tests/host/euclid_test.c` (in `tests/host/run.sh`).

Not yet: an external clock (MIDI clock, SYNC in). That needs module interface v2 (docs/ROADMAP.md).
