# The panel's grammar: nouns, verbs, and where the player lives

A review, 2026-11-08, from the user's steering: the track scope on the black keys only (5 tracks,
5 states, 5 scenes), the five stage buttons, the mutes, against Lockstep's grammar
(a sister project: its DESIGN.md §13) and our journeys ([CUJ.md](CUJ.md)). A proposal for
the user to decide. **Decided the same day** (end of this file): 1-3 built (running from RAM,
for the user to try), 4 next, 5 dropped.

## Lockstep's rules, and ours

Lockstep: **hold a scope (the noun), press a verb**. A small verb set (Snapshot, Copy, Paste,
Clear, No) keeps its meaning under every scope; two held scopes never act alone, they only narrow
the noun; four keys held is the ceiling. Mute is a scope there (hold Mute, tap tracks: many in one
hold), mutes land on the launch grid, a double tap is now, and a scene can carry mutes of its own.

Ours already ([CUJ.md](CUJ.md) rules 1-6): one button good, two fine, three rare; an exit always
cheap and the same (MENU); nothing by accident without an undo; no silent modes.

## What we have, read as nouns and verbs

| Context | Nouns (what) | Verbs (do) | Mixed in |
|---|---|---|---|
| Edit (no scope) | the five stages (stage buttons), pages (the stage again, or held + TYPE), a module (TYPE) | OK (load, latch), SAVE (the song), TAP (tempo; held + SAVE the transport; held + a key: erase) | a stage held + encoder = peek; held + its neighbour = the sends; held + OK = bypass |
| Track scope (MENU held, or latched) | tracks (stage buttons; white 1-5 for focus), states (white 8-14), scenes (white 15-22) | tap = mute / recall / launch; SAVE held + key = store; OK = fire now; TAP held + track = relaunch | white 6/7 snapshot/back (verbs on noun keys); black 1-5 the grid (a setting); black 6-10 mixer pages (a view); black 11/12 next free state/scene (verbs) |

What doesn't hold together:

1. **A track has two nouns in the scope**: its stage button (mute, its controls, relaunch) and its
   white key (focus, groups, pin). Both are needed today because one key can't both mute and focus.
2. **The order of noun and verb varies**: SAVE held + a key (verb first), a track held + an encoder
   (noun first), TAP held + a key (verb first). Lockstep holds the noun.
3. **The keys in the scope are four kinds of thing**: nouns (tracks, states, scenes), verbs
   (snapshot, back, next free), a setting (the grid), a view (mixer pages).
4. **The play mode can't play.** The latched scope is the play mode since 2026-11-07, but its white
   keys are scope keys: to play notes you leave it (CUJ L4: "one MENU tap back to notes").

## The proposal: the scope on the black keys, the white keys play

The 15 black keys are three groups of five, one an octave: one row of nouns a group, found by hand.

| In the scope (MENU held or latched) | Is |
|---|---|
| black 1-5 (the low group) | **tracks 1-5**: tap = focus (the keys play it); hold + tap another = a key group; held + OK = pin (2026-11-11: twice means "now" everywhere but MENU) |
| black 6-10 (the middle) | **states 1-5** of the focused track (a track held: that one's) |
| black 11-15 (the high) | **scenes 1-5**, on the release; double tap: now; held + an encoder: a hand morph toward it (OK takes it; 2026-11-12) |
| stage buttons | **mutes** (below), with their LEDs |
| white keys | **play** the focused track, **in the song's key** (below) |
| SAVE held + a state or scene | store it there (an empty one: so "next free" goes) |
| OK | fire what waits; twice: all notes off |
| MEMORY - / + | back / snapshot (the song's versions, as MEMORY is songs outside) |

**The white keys in the scope play in key.** In the scope the black keys are not notes, so a song in
E Dorian couldn't be played on the white keys as they are. The song's key is always one of seven
seven-note modes, so the seven white keys of an octave map onto its seven notes exactly (white n =
degree n, the tonic the lowest, within a fifth of C; octaves stay octaves). Outside the scope
the keyboard is chromatic as now. So the slight modality the user first raised comes by itself:
**the scope is the performance mode, in key, with the black keys as controls; Edit is chromatic.**
The scope is already shown loudly (rule 5); line 0 would add the key (`[T1] So03 E Dor`).

**What moves out** (each needs a home):

| Today | Proposed |
|---|---|
| states 6-7, scenes 6-8 | gone: five of each (the user: 5 + 5 helps) |
| white 6 / 7: snapshot / back; 6 held + 7: undo | MEMORY + / MEMORY -; both together: undo |
| MEMORY - / +: previous / next scene | gone: the scenes are one key each now |
| black 1-5: the launch grid | Setup, page `clock` (set rarely; a song keeps it) |
| black 6-10: the mixer's pages | a track key held: encoders 1-4 its strip (level, send A, send B, pan), shown while held |
| black 11 / 12: next free state / scene | SAVE held + an empty key does the same |
| white 1-5: focus, groups, pin | black 1-5, the same gestures |

The second noun for a track (point 1) stays, but each now has one job: **the stage button is the
track's sound (mute, its controls, relaunch); the black key is the track as what you play and edit
(focus, group, pin, its strip).**

## The mutes

Options, against the journeys that use them (L8 level and mute; dropping a track for a bar; two at
once; solo):

| | Where | One mute | Two at once | Shows state | Verdict |
|---|---|---|---|---|---|
| M1 | stage buttons in the scope (today) | 1 press latched, 2 held | both buttons (each mutes) | **LEDs** | keep |
| M2 | a black group | 1 latched | two keys | no lights: the screen only | loses a row of nouns and the LEDs |
| M3 | a mute scope, Lockstep's (hold, tap tracks) | 2 | 2 (one hold) | LEDs | no spare modifier to hold: MENU is the scope already |
| M4 | stage buttons are tracks everywhere | 1 | 2 | LEDs | Edit loses its stage buttons: no |

**M1, with the change that makes it cheap: the player lives in the latched scope**, because there
the white keys play. A mute is then one press with a light, while playing, never a held MENU. Today
L8 is dear (9.8 s) because a player leaves the scope to play and comes back with a held MENU.

Open on the mutes, for the user: **solo** (none today; Lockstep's is Func + Mute + track: here
perhaps a stage button held + OK, which out of the scope is the stage's bypass) and **mutes in a
scene** (a scene stores the mutes as played now; Lockstep keeps a separate global layer that
scenes don't touch, so "drop the drums" survives a scene change).

From the OP-1 firmwares: op1-workshop puts every sequencer's slot mutes on the
same shifted keys (one muscle memory for all of them), and two toggles beside them: **mute all**
(unmutes all if all are muted) and **start / stop all** (stops all if any plays: no state to
remember). Both fit here as two more stage-button gestures in the scope: all five together, or a
spare key; worth a line in the decision below.

## The journeys again (person-seconds, the CUJ model)

A press 0.6, a held combination 1.35, a reach 0.4, a grip 0.3, a landing 0.4, a look 0.5.
*Measured* is tools/cuj.py on the unit (2026-11-08); *proposed* is the same model, by hand, in
the latched scope unless said.

| # | Journey | Today | Measured | Proposed | Est. |
|---|---|---|---|---|---|
| L4 | change the track you play, and play | MENU twice, white 2, MENU (to play), ..., MENU twice, white 1 | 5.0 | black 2, play; black 1, play (already latched) | **2.2** |
| L8 | mute and unmute on the bar, a level | MENU held + track 1, twice; MENU held + a knob | **9.8** | track 1, twice; a knob (TYPE or 1-4: levels) | **3.8** |
| L9 | reverb on a send, a track's send | 4+5, TYPE, OK; MENU held + black 7, a knob | **8.8** | 4+5, TYPE, OK; MENU twice; hold black n + encoder 2 | ~7.5 |
| I2 | recall a state, a scene | white 8-14 / 15-22 | ~1.1 | black 6-10 / 11-15 | 1.1 |
| I2 | store one | SAVE held + the key | ~2.5 | SAVE held + the key | 2.5 |
| I5 | the launch grid | MENU held + black 1-5 | ~2.5 | Setup `clock`: MENU (out), MENU, pages, a knob | ~5 (rare) |
| X | a snapshot, back | white 6 / 7 | 1.1 | MEMORY + / - | 1.1 |
| L3, L7 | a sound, shape it | Edit, chromatic | 3.2, 3.3 | unchanged | - |

What gets better is what a performance does most: L4 and L8 fall by half or more, because the
player stays in one place where playing, switching and muting are all one press. What gets worse is
rare (the grid), and what is lost is states 6-7 and scenes 6-8.

## Risks

- **A stray black key while playing** in the scope: a state or scene lands on the grid (the same
  key, or the one before, takes it back), a focus switch changes what the next note plays. None
  is silent; all show on the screen. Worth trying on the unit before settling.
- **In key only in the scope**: a chromatic line means leaving it (one MENU tap). Edit stays chromatic.
- **Two ways the white keys sound** (in key in the scope, chromatic out) for the same song in C
  Ionian are the same, so a beginner in C never meets the difference.

## For the user to decide

1. The black-key scope as above (tracks / states / scenes), the white keys playing in key.
2. Mutes: M1, the stage buttons with their LEDs, the player living in the latched scope.
3. Homes for what moves: snapshots on MEMORY, the grid in Setup, the mixer as a held track's strip.
4. Solo, and whether a scene's mutes and the live mutes are one layer (today) or two (Lockstep).
5. Mute all / unmute all as one toggle (op1-workshop), and where. *Decided 2026-11-09 (the user):
   TAP held + OK in the scope; all on if any is muted, else all muted (unmute all is the half that
   matters, always one press); on the launch grid like a mute. Built and host-tested.*

Then: build it on the host with the CUJ scenarios scripted (tools/cuj.py), measure, try on the
unit; the stage button + black key verbs out of the scope come after, on the same rules.

**The user's answers (2026-11-08):** 1 yes, as a specific modality; 2 yes; 3 yes, to be tried
on the unit; 4 yes: a solo, and live mutes a layer apart from scene mutes, as Lockstep (after
3 is tried); 5 no, not needed. *4 built 2026-11-11: the live and scene layers (a press flips
what is heard; storing a scene takes what is heard), solo = a track's stage button held + OK in
the scope, at once, again or any mute press ends it.* The grid's Setup home is the master page's fourth cell,
`changes`, not a `clock` page.
