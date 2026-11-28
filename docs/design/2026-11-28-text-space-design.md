# The songs' texts in one space

Approved by the user 2026-11-28. Short design; the code is `app/texts.h` and its callers.

## Why

On the unit, a new song with wavetable on all five tracks left T5 empty and said only "T5 empty":
the module had found no room ("out of module memory", written over). On 2026-11-27 Shuttle's
own buffers grew by about 5 MB: seven copies of a song as text, each sized for the largest song
there can be (CFG_MAX, 1.13 MB, up from 768 KB with the seventh slot and the knob lanes), and a
1.6 MB pool for the texts waiting for the stop. All of it came out of the modules' memory, which
went from about 14 MB to 11.7 MB; a song's share (app/deck.h: a quarter of the room, at most
3 MB) fell to 2 MB, and the fifth wavetable (271 KB) did not fit. Real songs are 13-17 KB. The
host tests give modules 19 MB, so nothing failed there; the unit suite had not run since
2026-11-18.

## Goals

- Every song text takes room of its real size: the modules get the rest back.
- A text that finds no room says so and does nothing half: never a silent loss, never a song
  emptied, never a song in the lists without its file.
- The modules' memory can't shrink unseen again.

## Approaches

1. **One shared space, blocks of their real size** (chosen by the user). Gets back most of the
   9 MB; a day's change touching save, load, BACK, KEEP, the cue and the crash record.
2. CFG_MAX capped lower (say 256 KB). An hour; keeps fixed buffers and a song size limit.
3. Change the test instead (a lighter module on T5) and decide later.

## The design

- `app/texts.h`: 2 MB (`TEXT_SPACE`), first fit over a table of up to 24 blocks in address
  order; a freed block's room joins its neighbours by leaving the table, so nothing is merged or
  moved, and a text never moves (a load parses in place). Called from the panel and the
  background pass, never the audio interrupt.
- Reading a file: a block of the file's size. Writing a song (cfg_text): a block of the room
  there is (CFG_MAX at most), trimmed to what was written (`text_for_writing`, `text_fit`).
  *My call, against the approved wording:* no bound computed from the song in hand; instead
  cfg_text counts past the end of its buffer and writes nothing there, so a short block is seen
  (length >= size) and never overrun. A bound would have had to stay right as the format grows.
- The texts: the save's (`cfg_write`), KEEP's, the cued song's, BACK's copy, the bounce's copy
  being taken (it becomes BACK's copy by handing over its block, no copy), the song being loaded
  (`cfg_buf`; a block replaced bumps `cfg_gen`, so a build reading into the old one starts
  again), RECOVER's record text, and each text waiting for the stop.
- No room: KEEP says SAVE FAILED and the song is not stamped as saved; a load says "no room for
  the song's text" and the song playing stays; BACK says so and is not done; the bounce's or a
  load's BACK copy is simply not taken (BACK then has nothing).
- The load error is no longer written over: TYPE + OK shows the module's reason.
- `tools/appmem.py` (in the host suite): the modules' memory from the link map, failing under
  16 MB (each song's share at its 3 MB cap).

## Left out, for later

- The crash snapshots (`SNAP_SLOT`, two of 1.16 MB at the top) are still sized for the largest
  song; RECOVER's record holds 288 KB a song anyway, so songs above that are not recovered
  after a power cut, as before.
- wavetable and wavedrum each keep their own banks (3.6 MB and 1.6 MB) in the kept area; a
  shared bank library would save only where banks are the same.
