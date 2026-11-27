# Song lists: 22 lettered lists, one per white key (design)

Approved by the user 2026-11-27 ("I've read it all, and I agree ... go ahead and implement this").

## Why

With a hundred songs, names alone don't find them; favourites grow until they have the same
problem. Tagging a song with a meaningless letter gives many small groups to filter down to, and
an ordered group is a set list: so the two are one thing. The user, 2026-11-27.

## Goals

- **22 lists, A to V**, one per white key, lowest key A. A list is ordered; a song may be in any
  number of them.
- **On the song list (SET's SONG, page "song")**:
  - **KEEP held + a white key**: the song the list is on goes to the end of that list
    (`FaWi: C 4th`). Already in it: says so (`FaWi: already C 2nd`), nothing removed (a double
    press while scrolling and pressing must not drop a song from a set).
  - **NO held + a white key**: out of that list (`FaWi out of C`).
  - **TRACKS held + a white key**: the list filtered to that letter, in the list's order; the
    same again: all songs. An empty letter: says so and stays.
  - **KEEP held** (nothing else yet): the status line says which lists the song is in (`in A C F`).
  - **KEEP held + TYPE**, under a letter: the song the list is on moves within the list, a place a
    detent (the order: the user's "a flow to set the order").
- **The list on screen**: six rows under the SONG knobs, the line TYPE is on lit: the song names
  and the letters each is in (under a letter: the place, `3.`).
- **Sorting**: "all" keeps MIX's `order` (loaded, saved, created, name). Under a letter the list's
  own order (the set).
- **The running list (the set)**: a song loaded (OK) from a letter's view runs that list from that
  place. A song loaded from "all" is a **detour**: the list waits (`C 3/8 paused, next Amber Fox:
  OK`), nothing is built behind, and the song left waits behind as the second deck has it. Next
  (OK) loads the list's next; BACK to the song left (TRACKS + OK) ends the detour where it was.
  Either way the list carries on as if the detour never happened. Another song of the same list,
  loaded from its view: the place moves there. Not detouring: the next song is built behind, as
  the set list did.
- **"Last loaded"** counts a song when heard (loaded stopped, or cut in), not when only built
  behind. (Already so: the stamp is at the cut.)
- **Saved**: the running list and its place in SHUTTLE.CFG (`L C 3`), so a restart mid-set resumes.
- **Files**: `DATA/LISTS/A.CFG` .. `V.CFG`, the format of `SETLIST.CFG` (a song a line, by name or
  short form, `#` comments). Written by the unit only stopped (a flash write stops the sound): a
  change playing is written at the stop. The unit writes the names it holds; a comment in a list
  file is lost when the unit rewrites that list (the builder's call: kept simple); a line matching no
  song is kept, written after the songs (the review, 2026-11-27).
- **In memory by id**, so a rename moves with the song (its lists rewritten with the new name) and
  a song gone for good drops out (its id resolves to nothing). A thrown song stays in its lists,
  skipped; restored, it is back in place.
- **`SETLIST.CFG`** becomes list A at the first start (renamed, once, if A is not there).
- `tools/songs.py rename` renames in every list file.

## Non-goals (this round)

- Other sorts under a letter (only the list's order there): the builder's call, to keep the
  browser's rules few; can come.
- Song similarity (tempo, key); making a copy of a song.

## Anti-goals

- A press that silently drops a song from a set.
- Any of this changing what the white keys do off the song list (notes, NO + key in a take).

## Approaches

1. **Lists as files of names, in memory by id** (chosen): readable and editable on a computer,
   survive renames, no change to the song files.
2. Tags inside each song file: no order, and a set's order would need a second file anyway.
3. One file of all lists: one write for any change, but hard to edit by hand.
