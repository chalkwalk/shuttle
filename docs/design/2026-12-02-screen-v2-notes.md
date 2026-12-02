# Screen v2: decisions so far (working notes, not yet the design)

The owner (2026-12-02): the screen has become necessary for more and more of the instrument; a
look at it must reward you with what you needed to know: informational, relevant, dense. A
true v2 interface, with the module ABI and SDK open to change (no users yet, PRINCIPLES §9),
and the principles and goals open to review. Mocks: `tools/uimock.py`, rounds in blindweb
(`/home/programming/shuttle-blind/`).

## Principles to revise (proposed, agreed in outline)

- **§15** becomes "Hands first; a look at the screen pays": muscle memory and the LEDs carry
  timed gestures (on the beat); the screen is the next tier and every look answers what you
  need now without a modifier held. Informational, relevant, dense (fixed places and widths,
  nothing moves), readable at arm's length. The anti-goal narrows to timed gestures.
- A **screen budget** beside §18's gesture budget: a field earns its place; a new one takes a
  place from something.
- **§7** and the anti-goal on latched modes: a latched mode may change what the keys do only if
  it is always visible (half select, shown by the bottom bar).
- **§13** kept: no special case for one module; v2 enforces it with declared view kinds.

## The two bars

- **Top bar: the song and the transport.** REC's circle (colour: how REC writes, size: when);
  the song's short name and `*`; with a set list loaded, its position and the next song's short
  name (`3/8>FaWi`); tempo; the clock source as a tiny icon (internal, external, lost: a clock
  with I, E, or crossed); transport and bar.beat; battery. The bar's colour stays the load's.
  CPU leaves it (to a side strip, if round 1 agrees).
- **Bottom bar: the keyboard, always shown.** Left, the white keys: key and scale, octave and
  transpose; its colour says full or half select (the title's violet chip goes). Right, the
  black keys: tracks (sounding, muted, focused, latched: the latch's mark moves here from the top
  left), the focused track's state slots (as now), scenes (a waiting one blinks).
- The page dots become a thin dashed line (no transient row).

## Asked and answered

- Set context: on the top bar when a set list is loaded, with short names.
- States in the bar: the focused track's slots, as now.
- Engines: the focused track's only (its chain is at the top); others on the track view.
- Latch: a mark in the bottom bar's track cells.
- Also at a glance: bar.beat and transport; the clock source if tiny.
- A waiting scene blinks.

## Rounds so far

- Round 1: v2 over today; the whole bottom bar violet in half select; group letters (T, st, sc);
  the dashes above the knobs; side strips; knobs 64 px; the latch as a cyan edge.
- Round 2: letters coloured and in 6x10 (labels too, containers shrunk to fit); one bottom row
  unless a second is used meaningfully; top bar with song and set left, REC by the transport,
  PLAY's state as an icon, the clock's letter left of its icon, a crossed clock when lost.
- After round 2: letters on small dark chips over violet; a track strip at the top (a tiny
  meter, mute and focus a track) to judge against none (round 3).
- Round 3: the track strip at the top, meters only (7 px), with the focused track plain (a
  white frame); the bottom's T becomes **M**, mutes only (lit red), which is what the black keys
  do there; focus, level and latch live in the strip. The new top bar; chips and the top bar's
  states read well. Knob cells cut to their content (50 px, the ring under the label), the
  14 px to the body. The baseline: `tools/uimock.py OUT c`, browse set `shuttle-screen-v2`.
- The title's violet chip goes in the v2 build (the bottom bar shows half select).

## Open

- Fonts on the real panel (6x10 against font15) when the owner is at the unit.
- The ABI, decided (owner, 2026-12-02): **declared view kinds plus a canvas as the last resort**.
  Kinds (steps, rings, wave/envelope, meter, text lines) are drawn by the host from one data
  callback; a module whose picture fits none (seq2's roll, its rising first take and live keys)
  draws its own on a canvas. My calls, to confirm in the design: the canvas is the body region
  only, through the SDK's small draw set (rect, line, text in the two fonts, the palette's
  colours, no free RGB), called only when the module says its picture changed, its time counted
  in the cost line; the host keeps the bars, strip, status, dashes and knobs. The per-module
  host code (seq grid, euclid rings, seq2 roll, waves, lanes) moves to kinds or to canvases.
- Also in the ABI: live outputs for the strip's meters; a short status word per module; short
  and long parameter names.
- The north star and GOALS, reviewed with the owner.

## Goals, as the owner restated them (2026-12-02)

- An all-round groovebox for three kinds of set, all goals: **prepared** (a set list, saved
  songs; mostly scenes, mutes, maybe effects, practised), **semi-improvised** (saved songs, set
  list or not; more live playing, editing sequences, into the song's parts), **improvised** (a
  new song, or a **template**: tracks and sounds set, no musical content).
- Very usable standalone and with an external keyboard; **velocity always counts**.
- Lowered and reordered: an external keyboard as controller, then sequencing external gear,
  then driven multitimbrally by an external sequencer, then MPE input.
- Non-goal: MIDI-only tracks 6-10 (it complicates things).
- Templates (my proposal, not yet confirmed): any saved song started from with its chains and
  sounds, its phrases, loops, states and scenes emptied; no new file format.
- Velocity from the panel's keys: a fixed velocity you set (the owner's pick; today it is 100,
  fixed); variation from MIDI processors: `accent` already is the "velocity from the music"
  processor (metre, phrase, human, runs, hands, chord, swell), never play-tested; `metric` and
  `vary` also shape velocity.
