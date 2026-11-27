# Songs by name, not by number

The design the user and I talked through on 2026-11-25. The user left the word lists and the
remaining choices to me ("you are free to make the word list and any choices that need making").

## Intent

A song's number (`So82`) comes from how songs were stored: 99 slots, each a file `P82.CFG`. It
tells the player nothing, and 100 songs are hard to keep track of. The user wants songs known by
their names, with the title bar showing a dense short form of the name. The song list should sort
by what is useful: when a song was last loaded, last saved or created, or by name.

## Goals

- **The title bar shows a short form**: the first two letters of each word of the name.
  "Faded Wire" shows as `FaWi`. Each short form stands for one song only.
- **Names come from two lists of 128 words**: adjectives and nouns, each word six letters at most.
  Within a list, no two words start with the same two letters. So the short form of a name made
  from the lists is unique to that name: 16,384 names in all.
- **The name page offers 10 words a side.** The song's current word comes first. The other nine
  are fixed for that song, chosen by its id, so they don't change between visits. A pair that
  another song already uses is skipped as you turn the knob.
- **Songs have ids, not numbers.** A 32-bit counter, kept on the disk, only goes up. A song takes
  the next value as its id when it is first saved, and its file is named by the id in 8 hex
  digits (`PATCH/0000002A.CFG`).
- **Each load and each save stamps the song** with the next value of the counter. That gives four
  orders for the song list: last loaded (the default), last saved, created (the id), and name.
- **The setlist names songs**: `SETLIST.CFG` lists them by name or short form, one per line.
- **The songs on the disk now carry over**, So81 ("faded wire", with its scenes) among them: the
  first start of the new Shuttle converts each `Pnn.CFG` in number order.

## Non-goals

- Copying songs between units or sticks. The ids of two disks would clash, so a song copied across
  would need a new id on arrival. The index allows that later; nothing does it now.
- Typing a name freely on the unit. Names come from the word lists. A name from the computer
  (songs.py rename) or an old name keeps words outside the lists, and its short form comes from
  those words all the same.

## Anti-goals

- Loading a song while playing must not stop the audio to write its stamp. Flash erases silence
  the audio (2 s for a plain file write, 2026-11-08). Stamps go through the in-place background
  writer, `flashbg.h`, as SET.CFG and RECOVER.CFG do.
- The conversion must not lose So81. Each file is renamed in place (a FAT rename, not a copy and
  a delete). Before the install, every song is backed up to the computer.

## Approaches

1. **Persistent ids, with an internal song table** (picked). Shuttle keeps a table of the songs
   on the disk: id, name, loaded and saved stamps. Its `patch` variables become indices into that
   table, which exist only while Shuttle runs. Ids appear only where songs meet the disk: the
   file names, SHUTTLE.CFG, the recovery records, the setlist. Most of Shuttle's song logic (cue,
   BACK, keep, recovery) stays as it is.
2. Ids everywhere in Shuttle. Every `patch` becomes a 32-bit id, and every lookup searches the
   table. This would touch all the code and gain nothing.
3. Keep the slots and only change the display. That doesn't give orderings or room past 99, which
   is what the user asked for.

## Design

**The index, `DATA/SONGS.IDX`.** A fixed-size file of 512-byte blocks, so it can be rewritten in
place by `flashbg.h` without stopping the audio.
- Block 0 is the header: a magic word, the counter and the number of songs.
- Each record is 32 bytes: id (4), loaded (4), saved (4), and the name (16, ending in a zero).
  There are 16 records a block, and up to 1008 songs (63 blocks).
- Updating one song's stamp writes two blocks: its record's block and the header.
- The index is a cache. Each song file holds its id ("I 0000002A") and its save stamp
  ("U 1234"). A missing or damaged index is rebuilt from the files, with loaded set to saved.
- On a stick, the index is written the plain way at the stop, as SET.CFG is there.

** Shuttle.**
- `song_tab[]` holds the index's records. `patch` and `patch_shown` index it, with 0 meaning
  none.
- File paths come from the table's id.
- `song_names[100]` and `song_on[100]` go; the table replaces them.
- SHUTTLE.CFG writes "I <id>" in place of "P n". The recovery records do the same.

**The song list (TYPE and MEMORY -/+ on SONG).** It steps through a sorted view of the table, in
the order the setting `order` picks: loaded, saved, created or name.
- "a new song" stays at its end, as today.
- `order` is one of Shuttle's settings (SET.CFG), in MIX's list with the others (disk, clock
  out and so on). SONG's pages have no free knob, and the set is held to five pages (the user,
  2026-11-18). The order is set once, not mid-song.

**The title bar and messages.** `FaWi`, with `*` when changed and `?` when another song is
shown, as now.
- A song never saved, with no name yet, shows `new`.
- A song's name is proposed when it is first kept, as today.
- Messages show the full name where there is room ("Faded Wire cued: OK now") and the short form
  where there isn't.

**The name page.**
- Each word knob steps through 10 words: the song's word first, then nine from a generator seeded
  by the song's id.
- A word whose pair with the other knob's word belongs to another song is skipped.
- An unsaved song's seed is the one it was proposed with.

**The word lists** are in `names.h`: 128 adjectives and 128 nouns, evocative and musical, six
letters at most. No two words in a list start with the same two letters, and no pair reads badly.
A host test checks the lengths and the uniqueness.

**The conversion.** At start, if `PATCH/P01.CFG` to `P99.CFG` exist and the index doesn't:
- Each song is renamed to the next id, in number order, and its id and save stamp are written into
  it.
- Its name is kept; a song with none is given one.
- SHUTTLE.CFG's "P n" and SETLIST.CFG's numbers are converted with the same map.
- This happens once, the first time the new Shuttle starts.

**The computer's side.** `tools/songs.py` (list, show, rename, copy, delete, trash, restore,
backup) works on the new files and the index: copy gives a new id. The lab tools that read `So82`
from the screen read the short form.

## Left to the builder

- The exact format of the setlist lines (a full name or a short form, both accepted).
- How the "a new song" entry and the orders read in the status line.
- The test cases, within the goals and the anti-goals above.

## The trash (agreed with the user, 2026-11-25)

The user: few songs are worth keeping (So81 and maybe one more); a delete should be undoable, and
emptying deliberate. Agreed:
- **A delete moves the file to `PATCH/TRASH/`** (a FAT rename: it survives an index rebuild, the
  computer sees it, `songs.py trash`/`restore` use it). Not a flag in the index (a cache, rebuilt
  from the files) nor in the file (a rewrite: a gap in the audio). In play the song leaves the
  list at once; the file moves at the stop.
- **The list shows it:** after "a new song", an entry `trash: N`; past it, the trashed songs,
  marked (`x FaWi`). OK on a trashed song restores it; OK on `trash: N` asks "empty N songs? OK".
  No question at start.
- **Delete twice deletes for good:** the delete gesture on a trashed song removes it.
- **A trashed song keeps its name:** the knobs skip it and no new song takes it, so a restore never
  clashes. Emptied, the names are free.
- BACK straight after a delete restores it.
- The gesture: to be proposed to the user (docs/CUJ.md) before it is built.
