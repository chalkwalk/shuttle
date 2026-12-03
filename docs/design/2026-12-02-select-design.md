# SELECT: the first encoder pages; a held stage chooses its module

The owner (2026-12-02): "what if, when there is no module selected, type selects; where a module
is selected, then type pages, then if you hold the stage button, type adjusts type". Reviewed in the
session the same day and settled point by point. The owner chose letting go of the stage as the
confirm, and the name SELECT. Supersedes D25 (`docs/ux/PLAN.md`); to be D34 there.

## Why

You page far more often than you change a module, and most of all while playing. Today paging
takes two hands (a stage held + TYPE) or a tap that only goes one way and wraps. Changing a module
takes one turn of TYPE, the most exposed encoder. The swap puts each gesture where its frequency
and cost belong. Paging becomes one encoder, both ways, with the page row showing where you are.
Changing a sound becomes a deliberate act with the stage named by the hand that holds it, which
guards against a module swapped by mistake mid-performance.

## Goals, non-goals, anti-goals

- **Goals:** paging with one hand, both ways. Changing a module is one held gesture, and trying
  several in a row is one held gesture too. Loading a module onto an empty stage is as easy as
  today for a beginner.
- **Non-goals:** changing what encoders 1-4 do; changing the set's song flow or SET face; any new
  gesture beyond the ones below.
- **Anti-goals:** a module loaded by a bare turn of an encoder; a held stage that can't be let go
  of safely; a rule with per-page exceptions you have to remember (the one exception below is
  named by what the page shows).

## Approaches (decided)

1. **Hold, turn, let go loads** (the owner's choice). Letting go of the stage loads the module the
   list is on; NO while holding cancels; OK while holding loads at once and keeps the list open.
   The fastest way to try modules (no OK at all), and BACK undoes a mistake.
2. Hold, turn, let go, then OK (my first reading of rule 1). Safer, but slower than today's
   TYPE then OK, so the swap would cost the audition loop. Not taken.
3. Keep D25 (TYPE browses, a held stage pages). It leaves paging at two hands. Not taken.

## The design

**The name.** The first encoder is **SELECT** from here on. Shuttle's overlay prints it
(`tools/overlay.py`; "TYPE" on the bare panel). The hints, the manual and the reference card say
SELECT. Encoders 1-4 stay numbers: they are the four cells above them, whatever the page holds.

**What SELECT does, in order:**

1. **The over-budget question** takes SELECT first, as now.
2. **A page that gives SELECT a job** keeps it: a list page moves its line (a track's MIX list, a
   sampler's SOURCE page), the set's SONG walks the songs, the master's EQ page sets its low (its
   fifth parameter, under SELECT), and the SET face sets T1's level. The rule: *SELECT moves within
   what the page shows when the page is a list or has a fifth parameter; otherwise it pages.*
3. **An empty stage** (no module, and for MIDI FX no effect at all): SELECT opens the module list,
   OK loads the lit one, and NO cancels, as today. A first load stays explicit.
4. **A stage with a module:** SELECT pages that stage's pages, both ways. It stops at the ends
   (no wrap) and has no acceleration.

**A stage held + SELECT: that stage's module.**

- Turning SELECT while a stage button is down makes it a hold at once (no time threshold), the
  way TRACKS counts as used. The body shows the module list (stage 6's picker as a list, its
  neighbours and the lit one's description), starting at the loaded module.
- **Letting go of the stage loads the lit module.** If that is the module already loaded, nothing
  happens, so turning back to it is one way to change your mind.
- **NO while holding** cancels: the list closes and letting go does nothing.
- **OK while holding** loads the lit module at once and keeps the list open. Turn on to the next
  one, and let go (or OK) when you have the one you want.
- **BACK** undoes a swap, as now (one step a swap).
- Letting go without having turned is a tap, as now: it focuses the stage, or pages it if it is
  already focused (a tap wraps).
- Holding a stage that isn't focused works the same, as encoders 1-4 peek today. After a load,
  the focus goes to that stage, so its knobs are the new module's.
- The over-budget question, if the lit module doesn't fit, comes on letting go (or on OK) and
  stops the load there, as now.
- Keys played while holding sound through what is loaded, and through the new module after an OK.

**MIDI FX** (up to four effects): its pages run through every effect's pages and end with an
empty slot, which is how an effect is added. SELECT pages onto that empty slot like any page, and
on it the body says `hold MFX + SELECT: add an effect`. A held MFX + SELECT chooses the effect for
the effect being shown, or adds one on the empty page. Rule 3 (SELECT opens the list) applies only
when the stage has no effect at all, so SELECT can always page back out of the empty slot.

**The set's stages** follow the same rules: SEND A and SEND B page with SELECT when loaded, and a
held SEND A/B + SELECT chooses its module. SONG is a list (rule 2). INSERT is the master (rule 2
on its EQ page; it pages on the others).

**What teaches it:** the hint line (stage 6). On a loaded stage it reads `hold VOICE + SELECT:
another module` (naming the focused stage); on an empty stage `SELECT: choose a module  OK: load`.
The page row shows the page moving under SELECT.

## What changes

- `app/actions.h`: `UI_TYPE` pages when the focused stage has a module and the page gives SELECT
  no job; `UI_PAGE` (a held stage + SELECT) becomes the module list for that stage. The release
  of a held, turned stage loads it, so pending is no longer cancelled by that release. NO while
  held cancels; OK while held loads and keeps pending open. `app/ui.h` (how a held stage's turn is
  reported) as needed.
- `app/view.h`, `app/screen.h`: the hints above; the MFX empty page's line.
- The documents: D25 superseded by D34 in `docs/ux/PLAN.md`; `docs/CUJ.md` B9 becomes "hold the
  stage + SELECT, let go" (W3, W11, W14 and B1 load onto empty stages and keep "SELECT, OK"); the
  MANUAL, README's grammar and `tools/overlay.py`'s label and reference card ("TYPE then OK" and
  "a stage held + TYPE" rewritten); every "TYPE" in hints and status lines becomes "SELECT".
- Tests: the host tests that browse by TYPE on a loaded stage (`load_named` turns TYPE) hold the
  stage. On the unit, `tools/perform.py`'s `load()` holds the stage button while it turns, then lets go.

## Order

After stage 5 and before stage 6's code: it is a gesture change, tested on the unit by itself
before the lists change, and stage 6's hint line then teaches it. Its own small plan.

## Left to the builder

- How the hold is detected in `app/ui.h`. The rule only says that a turn makes it a hold and a
  release after a turn is not a tap.
- The exact hint wording within 33 characters.
- Whether the picker opens at the loaded module or at the last one looked at (the loaded one
  is proposed).
