# Screen v2: design

Status: approved (2026-12-02); all seven stages done (2026-12-03). Working notes and the rounds behind it:
[2026-12-02-screen-v2-notes.md](2026-12-02-screen-v2-notes.md); mocks `tools/uimock.py`
(`python3 tools/uimock.py OUT c` draws the baseline); blind rounds in
`/home/programming/shuttle-blind/screen-v2-r1..r3`, the baseline in blindweb's browse set
`shuttle-screen-v2`.

## Intent

The screen has become necessary to more and more of the instrument. The owner's order of
tiers: hands and muscle memory first, the LEDs next, the screen the rarer look; so a look must
pay: **informational, relevant, dense**, readable at arm's length, without a modifier held.
Every field has a fixed place and width; nothing moves or appears transiently.

Shuttle is an all-round groovebox for three kinds of set, equally: **prepared** (a set list and
saved songs; mostly scenes, mutes, maybe effects, practised), **semi-improvised** (saved songs;
more live playing, into the song's parts, editing sequences), **improvised** (a new song or a
template). The screen serves all three: where you are in the set and what is on or waiting
(prepared), the parts and their pictures (semi-improvised), the sound pages (improvised).

## Goals, non-goals, anti-goals (of this project)

**Goals**
- The layout below on the unit, every region in its fixed place.
- Modules give the screen their pictures through the ABI: declared view kinds drawn by the
  host, a canvas as the last resort; no module named in the host's screen code (§13).
- The body (the module's picture) gains the room the bars, header, status line and knobs gave
  up (94 px today, 195).
- Each stage judged by the owner from screenshots captured on the unit, as blind rounds.
- PRINCIPLES and GOALS revised to the owner's restatement (below).

**Non-goals**
- A GUI toolkit for modules (widgets, layout, input): the canvas is a small draw set only.
- Colour themes, user layouts, a second font size beyond the two.
- Templates and the panel's velocity setting as code: they go into GOALS and ROADMAP here and
  are built after (they are not screen work).
- MIDI-only tracks 6-10 (it complicates things; GOALS non-goal).

**Anti-goals**
- Anything needed mid-gesture that only the screen shows (§15, kept).
- Fields that move or resize with state, or rows that open and push others aside. Overlays
  that briefly cover the body (a message) are allowed: nothing under
  them shifts, and they go by themselves.
- A canvas able to draw outside the body, use colours outside the palette, or stall audio.
- A screen that costs audio blocks: the draw stays within the piece scheduler's budget.

## Constraints

- 240x320 BGR565 (`SC(r,g,b)`), drawn in pieces by `screen_draw` (app/screen.h): sixteen pieces,
  one per call, each skipped when its signature (`sc_changed`) is unchanged, live readouts rate
  limited (`sc_too_soon`), hurried pieces first while a control waits. New regions are new
  pieces under the same rules; the scheduler is kept.
- Fonts: font15 (X11 misc-fixed 6x13, 7 px advance, `hako/sdk/font15.h`) for primary text;
  **6x10** (X11 misc-fixed, public domain, 6 px advance) for secondary text, as a new header
  in Shuttle's `app/` (Hako's sdk is not edited from here).
- Module ABI 2.2 today (`msdk/module.h`): a minor version appends fields, and a host runs any
  module of its major. The new fields append (2.3); a module without them gets today's
  defaults. Before Shuttle is public the ABI may change when the design needs it (§9).
- The web build compiles the same `app/main.c`; it must keep building (`make web`).
- Verification per step: `tests/host/run.sh` ends `ALL PASS`; the screen test
  (`tests/host/screen_test.c`) and app test (`shuttle_test`) cover each region's states; the
  unit RAM-runs it (devlease `elz1`), screenshots via `lab.shot`; then install.
- The owner is away from the unit: the unit is driven only by the lab tools; nothing flashed;
  launcher, BOOT, PRESET, SYSTEM untouched.

## Approaches (decided)

1. **In stages on the real screen** (picked by the owner, 2026-12-02): one region a stage into
   `app/screen.h`, on the unit, captured as screenshots and judged blind against the stage
   before. Fonts and sizes are settled on the real panel; the ABI comes last, on a proven
   layout. Cost: for a while the screen is half old, half new.
2. A second screen (`screen2.h`) behind a switch, flipped at the end: no mixed look, but nothing
   reaches the panel until late and two screens are kept in step.
3. All at once on a branch: fastest to write, one big change judged in one pass.

## The layout (sound scope: a track's chain)

| Region | Rows | Height |
|---|---|---|
| Top bar | 0-15 | 16 |
| Track strip (+1 gap) | 16-23 | 7+1 |
| Chain | 24-45 | 22 |
| Body, with the side strips (messages over its foot) | 46-240 | 195 |
| Page row (+1 gap) | 241-251 | 10+1 |
| Knobs (+2 gap) | 252-303 | 50+2 |
| Bottom bar | 304-319 | 16 |

There is no header row and no status row (the owner's review, 2026-12-02): what they said is
shown elsewhere now.

(The rows are the mock's; the builder may move a row or two where the real panel asks, keeping
the order and the body the largest.)

**Top bar: the song and the transport.** Its fill is the load's colour (`S_BAR_OK` ... as the
CPU bar today). Left: the song's short name and `*` when unsaved (font15); with a set list
loaded, its position and the next song's short name in 6x10 (`3/8>FaWi`). Right, in order:
REC's circle (colour how REC writes: blue dub, red replace or first take, grey no recorder;
size when: small idle, large blinking pending, large solid recording: today's `rec_mark`,
moved here); PLAY's state (a triangle playing, a square stopped); bar.beat; tempo; the clock
source (its letter I or E in 6x10 left of a small clock; lost: the clock crossed in red);
battery. The track name and the violet half chip leave the top bar.

**Track strip: the tracks at a glance.** Five equal columns, each a level meter of the track's
output now (green, amber near the top; measured by the host, no ABI: the mix loop in
`app/main.c` already has each track's block in `tl`/`tr` and sums it into the mix, so a peak per
track is one compare a sample in that loop, as `key_peak` is kept for the duck's key),
muted shown as a red line in place of the level; the focused track framed in white; latched
shown by a cyan edge along the top. Rate limited like the master's meters.

**Chain**: the focused track's stages as today (the stage being edited lit amber, its module's
name in it). The stage's label (`VOICE`) and the module's licence are not shown while playing;
the licence is shown right-justified beside each module's name in the picker, when choosing one.

**Body**: the module's picture (below), the full width less the side strips (round 4):
- left, **the master** (the set's output; each track's level is in the track strip): a stereo
  pair of 2 px bars with a 1 px gap, green, amber over -6 dB, red over -1 dB, a held peak tick;
  a small `M` (5x8) over it;
- right, **the CPU**: one 5 px bar on the top bar's load colour, filled in blocks (3 px and a
  1 px gap) in the load's fill colour (green; orange from 65 %), ticks at 50 and 75 %, a line
  at the peak; a small `%` over it.
The blocks cost no more pixels than a plain bar; drawn as one rect each they are some fifty
calls for a full bar, so the strip redraws only the blocks between the old level and the new,
at the meters' rate (a few calls a frame). Today's body readouts (voices,
held) stay at the body's foot.

**Messages** (today's status line, 204-219): a band of 16 px over the body's foot, only while
there is something to say: a message for its time, a prompt until it is answered (`FaWi
unsaved: OK new, NO keep`), the take's last-bar countdown in amber, a list's letter index
while a list is shown. The redundant track and REC state text (`T2 DUBBING | REC: end`) goes:
the strip, the chain and REC's circle carry it.

**Page row**: the module's pages by name (`page_names`, six letters or so; a module without
names gets numbers), the shown page lit, in 6x10, above the knobs; at its right the module's
status word (the existing `status` field: macro's model, seq's mode), cyan. A module with more
pages than fit shows the names around the shown one (none does today: at most five pages,
whose names fit in 240 px). This replaces the header's page name, the page dots' transient row
and **the page popover** (`sc_pop`: for a second after paging it covered the body with the
previous, current and next page names and `2/5`; the page row shows all of that always, and
the picture is no longer hidden while you page; the owner, 2026-12-02).

**Knobs**: four cells of 50 px (today 84): the parameter's name in 6x10 at the top, the ring
(radius 18) under it with the value and unit inside; a stub at the left as today.

**Bottom bar: the keyboard, always shown.** Left, the white keys: key and scale, octave and
transpose (`C Ion +1/0`). Its colour says full or half select: the bar's own colour full, the
whole bar violet (`S_HALF`) in half. Right, the black keys in three groups, each a letter in
its group colour (6x10) on a small dark chip, then five cells:
- **M**: mutes only, lit red when muted (what those black keys do);
- **st**: the focused track's state slots, the one playing lit green, empty slots dim;
- **sc**: scenes, the one on lit cyan, a waiting one blinking, empty dim.
In half select the unlit cells are `S_HALF_DIM`.

**Track scope (TRACKS)**: the top bar, track strip and bottom bar stay; the five track columns
take the chain and body rows (today's `sc_tracks`, given the taller room), **aligned exactly
under the strip's five columns**, and speaking its marks (focus framed white, latch a cyan
edge, mute a red line, level the same green and amber), so strip and columns read as one thing. The
knobs stay as today in track scope. (My call; the owner has not seen it mocked: stage 3
captures it for the round.)

**The host's other pages** (MIX, SETUP, MASTER, LIST, SONGS, MOVES, SOURCE; my call): one
frame for every page: the top bar, track strip, dashes, knobs and bottom bar are the same
everywhere; a host page draws in the rows a module's picture would (chain to status). No page
keeps the old rows, so there is never two layouts live at once.

**Making the host's pages uniform**: the host has grown several kinds of menu (the song and set
lists, the module picker, MIX's list, SETUP, the pick tables, the grids), each drawn its own way.
Stage 6 audits them, puts the kinds and their differences to the owner (a round), and gives
each kind one look and one behaviour: one list (rows, the selected one, the letter index, a
right-justified detail such as a licence or a date), one knob page, one table.

**Messages**: in the band over the body's foot (above); the page popover goes.

## The ABI: view kinds plus a canvas

The host stops choosing pictures by module name (`view.h`: seq2, euclid, lanes; `screen.h`:
the envelope by page name `env`). Appended to `struct mod_desc` (2.3):

- `const uint8_t *page_view`: per page, the picture it wants: `MOD_VIEW_NONE` (the host's
  default: the keys or the output, as today), `MOD_VIEW_STEPS`, `MOD_VIEW_RINGS`,
  `MOD_VIEW_LANES`, `MOD_VIEW_ENV`, `MOD_VIEW_WAVE`, `MOD_VIEW_METER`, `MOD_VIEW_TEXT`,
  `MOD_VIEW_CANVAS`. 0 (absent): every page `MOD_VIEW_NONE`.
- `int (*view)(void *mem, unsigned page, struct mod_view *out)`: fills the kind's data (steps
  and the playing one; rings' steps, pulses, offsets and positions; lanes' rows; an envelope's
  points; up to four meters; up to six text lines) and returns a change number the host
  compares to skip unchanged frames. Cheap: called at most once a frame.
- `void (*draw)(void *mem, unsigned page, const struct mod_canvas *c)`: for `MOD_VIEW_CANVAS`
  only. `mod_canvas` gives the body's width and height and five calls: rect, line, text
  (font15 or 6x10), colours given by function (above; no RGB), and the held notes and keyboard
  range the host knows. Called only when `view` returned a new change number; clipped to the
  body; its time counted in the module's cost line and limited by the scheduler (a canvas that
  runs long is drawn less often). The screen draws between audio blocks on the same core, so a
  long draw makes a late block; the host can't stop native code mid-call, so the canvas's calls
  themselves carry the limit (my call): each draw gets a budget of pixels written, and calls past
  it do nothing and mark the draw as cut (shown as a dim corner mark, and the next draw is
  deferred a frame). The budget is set from measurement on the unit, like the pieces' costs.

**Colours by function.** No colour is named by its hue in the screen code or the ABI: the
palette is a table of functions (background, panel, cell, text, text dim, muted, edit (amber
today), playing (green), scene (cyan), replace / first take (red), dub (blue), half select,
half dim, mute, latch, warning, load ok ... load over), and a theme is a mapping from those
functions to colours, with dark and light variants where it makes sense (today's second palette,
`v->bg`, becomes a theme). The renderer resolves functions to colours; modules (kinds' data and
the canvas) give functions only, never RGB, so a theme changes every module's picture too.
New themes are not a goal of this project; the mapping is.

The kinds' look (colours, density, fonts) is the host's, one for every module. seq2's roll
(with its rising first take and lit keys), today host code in `sc_roll`, moves into seq2 as a
canvas; euclid to `RINGS`, lanes to `LANES`, the envelope pages to `ENV`, seq's grid to `STEPS`.
The host's own views (MIX, SETUP, MASTER, LIST, SONGS, MOVES, SOURCE) stay host code: they are
the host's pages, not a module's.

Also in 2.3: the existing `status` field (a parameter shown beside the stage name) keeps its
meaning; no new status word is needed for this project.

## Stages

How the stages run (my calls):
- **A stage waits for the owner's verdict before the next starts.** It is committed when
  verified (tests, unit), then judged; a rejected stage is reworked on top (or reverted if the
  owner says so), not built on.
- **Install** is what it is today: `hako install work/app/SHUTTLE.APP` and the modules copied to
  Shuttle's own folder on the unit disk, over the previous Shuttle; nothing else on the disk,
  nothing flashed. Rollback: the previous commit's build installed the same way.
- **Rows move as each stage goes**: there is no interim row map. Each stage gives its region
  its final height and the body takes what is left (stage 1: +6; stage 2's bottom bar costs the
  key strip's row, which it replaces; stage 3: -8; stage 4: the knobs, header and status give
  back 34 + 32 - 11).
- **Old modules**: every module is built from this repository and installed with the host
  (§9: no users yet); a 2.2 module without `page_view` gets the default picture, no fallback by
  name.
- **Fonts**: if the owner rejects 6x10 on the panel, its places go back to font15 where it fits
  (and the regions are sized to it) before the next stage.

Each stage: code with its screen and app tests, `run.sh` ALL PASS, a RAM-run on the unit,
screenshots captured by a lab script (playing with dub, half on and off, stopped with replace,
clock lost, TRACKS) into `/home/programming/shuttle-blind/screen-v2-sN`, a blind round against
the stage before, the owner's verdict, then commit and install.

1. **Top bar** to the new order and icons; the track name and half chip out of it; the 6x10
   font header in.
2. **Bottom bar**: always shown, whole bar violet in half, M / st / sc on chips; the latch's
   old mark and the key strip's transient label go.
3. **Track strip** and the host's per-track output meters; TRACKS laid out in the new rows.
4. **Knobs, page row, body, messages**: knob cells to 50 px with 6x10 names; the header and
   status rows go, the page row and the message band come; the body to its new height, the side
   strips; the licence moves to the picker; the palette becomes functions and themes.
5. **The ABI**: 2.3 fields, the kinds drawn by the host, the canvas; euclid, lanes, the
   envelopes and seq moved to kinds, seq2's roll to its canvas; the name checks deleted from
   `view.h` and `screen.h`; the msdk docs and a module test of a canvas.
6. **The host's pages made uniform**: the audit, the owner's round, one look a kind of menu.
7. **The documents**: PRINCIPLES (§15 "Hands first; a look at the screen pays", a screen
   budget beside §18's gesture budget, §7's latched-mode anti-goal narrowed to "unless always
   shown"), GOALS (G1 and P5/P6/P8 restated: the three kinds of set, velocity always counts,
   the rig reordered and lowered, templates and panel velocity as goals, MIDI-only tracks a
   non-goal), the MANUAL and README to the new screen, DESIGN's screen section.

## Left to the builder

- Exact pixel positions within a region, the 6x10 glyph header's form, the strip's rate.
- The kinds' data structures in `struct mod_view` (sized for the cases above).
- How each test drives the states (existing helpers in `tests/host/screen_test.c`).
- Which lab script captures the screenshots (a new `tools/lab_screen.py` or an existing one).
