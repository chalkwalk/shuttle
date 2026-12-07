# The unit suite: Shuttle on the real unit

Scripts that drive Shuttle on the unit over USB MIDI (Hako's lab protocol), build a set, and read
back what the screen's text rows say: CPU, late blocks, the panel's timings, levels heard on the
audio interface. Most are **pass/fail**; the rest are measurements, to read and compare with an
earlier run.

**Run the suite** with Shuttle running on the unit (`make run`, or opened from the menu after
`make install`):

    make unit-test

That runs every script named in `SUITE` under `hako test` (its last line is `ALL PASS`, or how
many failed), then `perf_check.py` on its own: it runs `user_set.py` and `page_lates.py` as their
own processes, and only one process may hold the unit's MIDI port. One script alone:

    hako test tests/unit/undo_load.py        # or: python3 tests/unit/undo_load.py

On a shared unit, take turns: set `HAKO_LOCK` (Hako's `website/docs/developers/tools.md`) before running any of
them. The cabling: the unit's line outs into the interface's inputs 1-2; the interface's outputs
1-2 into AUX IN (for `looper_aux`, `sync_in`, `stereo`).

`shuttle.py` holds the helpers every script imports (`from shuttle import u, ...`): it connects on
`hako test`'s port when that runs it, else opens its own. The buttons are pressed by Shuttle's names
(UP KEEP NO REC / DOWN TRACKS OK PLAY, `tools/lab.py`'s `SHUTTLE`), the stages by theirs.
`grammar.py` runs `tools/lab_tracks.py`, the whole grammar's walk.

Rules every script keeps:
- A script that builds a set starts from a **new song** (`new_song()`), or says it changes the
  loaded one. None saves over another song.
- Each ends **stopped, notes off** (`finish()`), unless it says otherwise (`NOSTOP=1`).
- Audio is recorded only from the interface's **inputs 1-2** (the unit, stereo) through
  `tools/listen.py`; never from other inputs (microphones).
- Screenshots and recordings go to `work/scenarios/` (or `$OUT`). To film the screen, use
  `hako film`.

**Not in the suite on purpose:** `sync_out.py` switches SYNC OUT, which is the headphones' jack;
run it only with the owner's OK and no headphones worn (`SYNC_OUT_OK=1`).

**Where these came from.** Before Shuttle had its own repository, these scripts lived in the elz_1
project's `tools/scenarios/`. A few stayed there: one-off measurement rounds (`archive/`),
`ab_perf.sh` and `hang_disk.sh`, and the launcher's own checks (`launcher_back.py`,
`launcher_wait.py`). `film.py` became `hako film` and `install_mods.sh` became `make install`.

| Script | What it shows |
|---|---|
| `perf_check.py` | **pass/fail**, run alone after the suite: user_set + page_lates, no late block, no turn over 1 s |
| `shuttle.py` | the shared helpers: connect, read rows 0/15/16, keys, hold (a chord held by the hold module), new song, finish |
| `grammar.py` | **pass/fail**: `tools/lab_tracks.py`'s walk of the grammar: faces, focus, mutes on the grid, the set, states, scenes, key groups, relaunch; no late block |
| `user_set.py` | the user's set (5 tracks: seq, euclid, arp, pad, live lead), played; lates, panel, page changes, shots |
| `sympathy.py` | **pass/fail**: pluck into resonator, a phrase under scale, harmon and harm key, recorded from inputs 1-2 to work/scenarios/sympathy-*.wav; not silent, no late block |
| `acoustic_wt.py` | **pass/fail**: wavetable's five font-made banks, each chosen while a note holds, then a phrase at position 0, 50 and 100 recorded from inputs 1-2 to work/scenarios/acoustic-*.wav; not silent, no late block |
| `undo_load.py` | **pass/fail**: BACK across a song load (PLAN 2.5): a new song with wavetable on T1, another song loaded (the set's SONG, TYPE, OK), BACK (TRACKS + NO) brings the new one back under its number with wavetable; BACK again: forward, the other song; no late block |
| `crash_back.py` | **pass/fail** (T4): lab.py hang mid-set; the launcher by itself; the same build again (UNIT_APP) or SHUTTLE: "the set is back after a crash", song, tempo, modules |
| `state_modules.py` | **pass/fail**: a state keeps its VOICE (wavetable / fm), launched now six times over a chord held by `hold`: the module switches, no gap under -50 dBFS, no late block |
| `scene_modules.py` | **pass/fail**: three tracks' VOICEs (wavetable / fm) switched by a scene, launched now six times over chords held by `hold`: no gap under -50 dBFS, no late block, none at the panic after |
| `state_fx.py` | **pass/fail**: T1's INSERT delay in state 1, chorus in state 2, launched now six times over a chord held by `hold`: the delay's 576 KB zeroed at its launch makes no late block and no gap under -50 dBFS |
| `key_vel.py` | **pass/fail**: a chord on the panel at the set's `key vel` 100, then turned to 30: at least 3 dB quieter (inputs 1-2); `key vel` set back to 100 |
| `keep_release.py` | **pass/fail**: the picker on fm (shot), TRACKS tapped by mistake keeps the pick; KEEP held alone says "let go: save" past 0.4 s and saves on release; KEEP held, then a state key keeps the state, no save; TRACKS + KEEP either way never saves (a scene key keeps the scene) |
| `bounce_states.py` | **pass/fail**: T1 (wavetable, hold's chord) kept in states 1 and 2, bounced in place, the loop kept in state 1; states 2 and 1 launched now (early in a bar: a double tap across a bar line is a cued launch, state_cued.py) three times each way: the synth back from its park, no late block, no gap under -50 dBFS |
| `state_cued.py` | **pass/fail, a known failure (open, 2026-12-05; not in SUITE)**: states cued with one tap and launched on the bar; each launch into wavetable is a late block (4.9 ms of audio at x.1.01, a load's window); into the loop, or launched now, none. bounce_states fails the same way when its double tap meets the bar |
| `step_entry.py` | **pass/fail** (E1, E3, E4): a note, a chord, a rest, a note on seq's step page; read back from MIDI out (source): the notes in order, the auditioned key not written; the edit page's length doubled and halved back |
| `midi_out.py` | **pass/fail** (R1, R2): midi out keys / source / off on a channel; clk out USB: start, 24 clocks a beat, stop. Only off <-> USB: never SYNC (the headphones' jack, HANDOFF 4) |
| `held_gestures.py` | **pass/fail** (T2): a chord held through the W and B gestures, heard on inputs 1-2; nothing hangs after; the focus ends the keys' notes on purpose (keys_end) |
| `over_budget.py` | **pass/fail** (T3): the over-budget question (NO off, OK the limit), then four 8-note chords for 8 bars: no late block, or the governor said so |
| `looper_aux.py` | **pass/fail** (A1, A2, A9): tones into AUX IN by `tools/aux_play.py` (the interface's outputs 1-2 are cabled to it), heard back on inputs 1-2: a free take, a dub over it and BACK (by spectrum); KEEP + REC the last bars; `start` at -36 dB waits through quiet and the take begins with the tone |
| `sync_in.py` | **pass/fail** (S1-S4): the set's `clock` SYNC, pulses at 97.3 BPM on AUX IN's tip (output 1) only: the transport runs at 97.3, stops 2 s after; on the ring (output 2): nothing starts; `aux` with pulses on the tip and a tone on the ring: the tone on both line outs, no pulse. `clock` put back; `clk out` never touched |
| `stereo.py` | **pass/fail** (P1-P3): `aux` panned hard left comes out of LINE OUT L only, hard right R only; AUX IN's left to LINE OUT L |
| `sync_out.py` | **pass/fail** (O1-O3), **not in the suite**: switches SYNC OUT (the headphones' tip), so only with the user's OK and no headphones worn (`SYNC_OUT_OK=1`). A tone through `aux`: off, on line out L only; SYNC OUT playing, on both line outs (mono) with no pulse; the switches answered by the codec, no late block |
| `looper_from.py` | **pass/fail** (A3): a looper on T2 from T1; T1 muted, the take plays; T2 muted too, silence (heard on inputs 1-2); with `set` (A8): from the set's mix, the same checks |
| `set_face.py` | **pass/fail** (W10, B7, M2, M5): the SET face's levels (encoder 1 T2, TYPE T1), solo by a track held + OK, a stage's bypass, the master's bypass, the song's name by encoder 1; read from the screen |
| `keys_lists.py` | **pass/fail** (B5, B10, M3, R4, R5): a key group (keys + OK free), the set's transpose, a send's effect changed from T3 and BACK / forward / BACK, a MIX list line a detent and back, the LFO aimed at the knob touched last and back to none; read from the screen |
| `lone_presses.py` | **pass/fail** (T5): playing, each button alone by accident (and its natural undo): the stages, the sends, octave, transpose and mutes as before, still playing, the seq phrase's notes (MIDI out) the same |
| `controller.py` | **pass/fail** (R3): USB MIDI as a keyboard's: velocity (120 over 25 by 6 dB), channel pressure aimed at cutoff by `press to` (brighter than polysaw's own response), an MPE member channel on T2; heard on inputs 1-2. A track in MPE takes every channel's notes: set only for its own note |
| `looper_unit.py` | **pass/fail**: the looper's gestures (AUX IN not fed here): stopped, a free take, play, dub, play; running, armed to the bar and ended on the bar after OK, whole bars; no late block |
| `rec_gesture.py` | **pass/fail**: seq's record gesture (SOURCE + TAP: armed, the top, live, held wipe, run) and the rub-out, in a new song |
| `keep_gap.py` | **pass/fail**: KEEP while a chord plays, recorded from inputs 1-2: no gap in the sound |
| `scene_keep.py` | **pass/fail** (B2, B3, B11): KEEP + a scene key stores what you hear; KEEP + OK updates the scene playing |
| `lanes_beat.py` | **pass/fail** (W14): a beat at once from `drums` and `lanes`, heard on inputs 1-2 with attacks through the bar |
| `sampler_unit.py` | **pass/fail** (S1, S2, S5): three samples sent over SysEx (`tools/sendsample.py`), played by `sampler` from its SOURCE page |
| `bounce_unit.py` | the bounce by the panel: two drones grouped, armed and ended on a bar, the loop on T2; the tempo lock |
| `bounce_round.py` | the bounce's cut-over by ear, rendered on the computer (`work/host/bounce_render`): no unit needed |
| `deck_cut.py` | the second deck: song B loaded behind song A, six cuts on the grid; late blocks counted |
| `ambient_new.py` | drone's `stack`, grains' `pitches` and delay's `warp`, each recorded from inputs 1-2 with its cost |
| `load_lates.py` | late blocks and lost voices when a module loads while playing, one insert per track |
| `mfx_vary.py` | `vary` in MIDI FX: chance 0 then 100 over a chord held by hold, with its cost and a screenshot |
| `page_lates.py` | late blocks per page change on the loaded set, with row 16's cause for each |
| `load_to.py [PCT]` | loads tracks until row 0 reads >= PCT %, then the panel's timings under that load |
| `cost_steps.py` | the needed total vs the audio's and screen's share, one track at a time |
| `source_cost.py [tag]` | what MIDI sources (seq, euclid) cost per track |
| `mpe_track.py` | MPE per track: notes on member channels sound from the right track |
| `swap_gap.py [insert]` | is a module load heard? records inputs 1-2 under a held chord and looks for gaps |
| `mfx_euclid.py` | euclid in MIDI FX over a chord held by hold: notes come, the rings drawn (a screenshot) |
| `seq_loop.py` | seq's loop mode: a take from an empty seq, ended by OK on the bar; the length shown |
| `onsets.py WAV...` | intervals between attacks in a recording (timing check; no unit needed) |

Row 16 begins with the last late block's cause: `L<part><t>/<pass> P<part><t>/<pass>`, the
late block's pass and the pass before it, each with its slowest part and that part's and the
whole pass's time in tenths of a ms (then `i<t>`, the longest idle call before it, if any). The
parts: a (audio), g (governor, recording), u (controls), d (disk, USB), s (screen drawing),
f (screen flush), n (snapshot). `La11/13`: the audio took 1.1 ms of a 1.3 ms pass; it was
late because the pass before (P...) had left it less room than that.
