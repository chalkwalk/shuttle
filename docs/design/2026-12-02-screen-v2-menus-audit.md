# Screen v2, stage 6: the host's menus, audited

The spec asks stage 6 to "audit [the host's menus], put the kinds and their differences to the
owner (a round), and give each kind one look and one behaviour: one list (rows, the selected one,
the letter index, a right-justified detail such as a licence or a date), one knob page, one table".
This is the audit. The pictures were taken on the unit, with stage 5 installed, by
`tools/lab_menus.py`. They are in `/home/programming/shuttle-blind/screen-v2-menus/` and in
blindweb's browse set `shuttle-screen-v2-menus`.

**For the owner:** the questions at the end (Q1-Q5). Each has my recommendation.

## What there is

| Kind | Where (picture) | Drawn by | Rows | Lit | Detail column | Foot hint |
|---|---|---|---|---|---|---|
| **List: a set page's pages** | the set's SONG, its pages as names (`songs.png`) | `sc_body` VIEW_SETUP | 5 at 15 px, x 16 | one, white | none | `again: page  TRACKS + key: out` |
| **List: songs** | the set's SONG page 1 (`set-song-2.png`) | VIEW_SONGS | 5 at 15 px, x 10 | one, white | x 166, left-aligned | `OK load  KEEP+white: into a list` |
| **List: parameters** | the set's MIX, a track's MIX list (`set-mix.png`) | VIEW_LIST | 6 at 14 px, x 16 | **four**, white (encoders 1-4), numbered 1-4 | x 150, left-aligned | `TYPE: line  1-4: set them` |
| **List: a sampler's sources** | a sampler's SOURCE page (`source.png`) | VIEW_SOURCE | 6 at 14 px, x 10 | one, white | x 100, left-aligned | `TYPE line  1 choose  OK do  VOICE: out` |
| **Picker** | TYPE turned on a stage (`picker.png`) | `sc_body` pending | one module at a time: name (cyan), licence right-justified, what it does wrapped | - | licence, right | the band: `OK loads it, NO cancels` |
| **Table** | fm's matrix (`grid.png`); every module grid and pick page | `sc_mgrid`, `sc_pick` | heads, row names, boxed cells | the cell framed amber | - | none |
| **Levels** | a track's MIX (`track-mix.png`); an effect's WET; OUT | VIEW_MIX, VIEW_FX, `sc_out` | labelled bars | - | send's name, right | none |
| **Host pictures** | the master (`master.png`), the lanes view | VIEW_MASTER, VIEW_MOVES | - | - | - | MOVES: `1: pick  NO: delete  BACK: undo` |
| **Knob page** | everywhere | `sc_cell` | four cells | - | - | - |

Already one look, so nothing to do: the knob page (stage 4) and the table (`sc_mgrid` and
`sc_pick` share their cells, heads and lit frame).

## The differences that matter

1. **Four lists, four looks.** They differ in rows (5 or 6), row pitch (14 or 15 px), text start
   (x 10 or 16), detail column (x 100, 150 or 166, always left-aligned) and lit (one line, or a
   block of four). None has the spec's letter index, and none shows where it is in a long list (a
   song list of 40 shows five, with nothing to say there are more).
2. **The lists use half the room.** They start at y 54 and stop after 5-6 rows. Ten rows at 15 px
   fit above the hint line (y 209), or eleven without it.
3. **The selected line is only brighter.** It is white among dim rows, with no chip or bar. On the
   panel at an angle, white against `R_DIM` is the weakest cue the screen uses. The table and the
   page row use a frame or a chip.
4. **Hints are four different sentences in one place.** Each list writes its own hint at y 209,
   and the message band (y 225) is a second place where prompts appear. The picker's prompt is in
   the band, the others' are in the body.
5. **The picker is not a list.** It shows one module at a time, so you can't see what is near it
   while turning (stage 4 moved the licence into it).

Fixed while auditing (stage 5 regressions, commit 729cff8): MIX's list numbers, the lanes
view's `>`, the lanes' curves and the tables' row names were under the side strips.

## A proposal: one list

```
  x 6                                 x 233
  F  Faded Wire                 [d]     <- letter index (dim) where the first letter changes;
     Fog Lines                  [d]        [d] the line's detail, right-justified
  [  a new song                    ]    <- the selected line: text on a chip (R_CELL), full width
  S  Static Basin               [d]
     Saxon Rise                 [d]
  ...                          (10 rows)
                                  |     <- a 2 px scroll mark at x 231-232 when it doesn't all fit
  TYPE: songs  OK load                  <- the hint, one style, R_MUTED
```

- **Rows:** 10 at 15 px from y 54, the 6x10 font; the detail right-justified to x 233.
- **The selected line:** on a chip (`R_CELL`, the knob cells' fill) across the body, its text
  `R_TEXT`; the other rows `R_DIM`. In MIX's list the four lines encoders 1-4 set keep their
  numbers 1-4 (x 7) and are `R_TEXT`, and the TYPE line has the chip.
- **The letter index:** the first letter of an alphabetical list (songs, modules) in `R_MUTED` at
  x 6 on the first row of each letter. Lists in a fixed order (parameters, pages, sources) have
  none.
- **Where you are:** a 2 px mark at x 231-232, as tall as the visible part, when the list
  doesn't fit.
- **One hint line** at y 209 in `R_MUTED`, written by one function from the kind's hint; the band
  stays for messages.
- **Behaviour, the same in all lists:** TYPE moves the line, and the list scrolls to keep two
  rows of context. UP and DOWN move a line too, where those buttons are free. OK does the line.
  NO or BACK leave.

The picker could become this list: the modules as rows, the licence as the detail, and what the
lit one does in two lines under the list. It would then show its neighbours while turning, but
the description would have two lines instead of five. That is Q3.

## Questions for the owner

- **Q1. One list as above?** Ten rows, the chip, the detail right-justified, the scroll mark.
  *Recommended: yes.* The alternative is to keep each list's rows and only align them (x 10, one
  pitch, one lit style).
- **Q2. The letter index:** in the song list and the picker only, or nowhere? *Recommended: songs
  and the picker.* Lists of fewer than ten items gain nothing from it.
- **Q3. The picker as a list** (neighbours shown, two lines of description) or as today (one at a
  time, five lines)? *Recommended: as a list.* Turning TYPE through 42 modules without seeing the
  next ones is the slowest gesture left on the face.
- **Q4. Hints:** one line in the body (as proposed), or move them into the band when it's empty?
  *Recommended: the body line.* The band is for things that happen, and a hint that blinks in and
  out with messages is harder to learn.
- **Q5. MIX's list, lit:** the four encoder lines lit (as now) plus the chip on the TYPE line, or
  only the chip? *Recommended: both.* The numbers say which knob sets which line, which the chip
  alone can't.

## The owner's answers (2026-12-02)

- **Q1: yes**, one list as proposed.
- **Q2: no letters; a thumb instead**, like a window's scroll bar. It is thin (2 px at x 231-232
  on a 1 px `R_LINE` track) and **always there**, even when the whole list fits (the thumb is then
  the track's full height), so every list has the same layout.
- **Q3: the picker as a list, but keep the long descriptions.** The body is split: the list's
  five rows on top (y 54-128, the lit module in the middle with two neighbours each side), and the
  lit module's description below in up to five lines (y 134-208), wrapped as today. That is the
  same five lines the picker has now. The licence is the row's right-justified detail.
- **Q4: yes**, one hint line in the body.
- **Q5: yes, if it costs no room.** The numbers 1-4 sit at x 7, in the margin before the names
  (x 16), so they cost no rows or columns.
