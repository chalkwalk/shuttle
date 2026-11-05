# speech: formants, SAM and LPC words, poly

macro's speech model (Emilie Gillet's MIT macro oscillator, model 15 of 24) as an engine of
its own, 1-6 voices in one module (`voices`, 4 by default), each with macro's decay envelope
and its limiter (the frame is `modules/macro/poly.h`, as `pd`'s).

Parameters (macro's, named for what they do here): **bank** (harmonics: from the formant
filter's vowels, through SAM's voice, to the LPC word banks), **tract** (timbre: the formants'
shift, or the word's), **word** (morph: the phoneme, or the word), **decay** and **colour**
(macro's gate: only for the vowels and SAM, the lower third of bank; the words carry their
own envelope), **prosody** (fm env: the pitch the words carry), **e.tract**, **speed** (morph
env: the speed of the words), **buzz** (aux: the bare vowel or the excitation), voices,
**glide** (from the last note played, on any voice; legato at voices 1). As on
Plaits, the decay envelope's depth on pitch and morph fades to nothing as harmonics leaves
the vowels and SAM (the words carry their own).

## How it is built

`speech.cpp` names plaits' SpeechEngine as it is, with a hook (`POLY_HOOK`) for what macro's
Voice does for this model alone: that envelope depth, the prosody and the speed. The word bank's
decoded frames (1024 of 14 bytes) are the first voice's, read by all (`share_word_bank`, marked
`ELZ_1 port` in plaits' code): a bank is decoded once, not once a voice. Each decoding it at
once, four voices' first notes or a bank change took 68 % of a block (tools/modbench, 2026-11-06).
The bank is decoded when bank is set (create, a song's load, the knob: `POLY_PARAM_HOOK`), not
in the first note's block: that note took 23 % of a block, now 7 % (bench S, 2026-11-07). The
output is the same to the sample.

Cost (tools/bench.py, 2026-11-07): `E speech 4 43 63 123 118`, four notes 12.3 % of a block;
macro at this model 17.9. It was cheap already, so the engine is not rewritten: the gain is
the frame's (one model's code, sleeping voices).

Sound: `tests/host/poly_test.cpp` renders a note against macro's model 15 (each 50 ms window
within 1.5 dB, the same pitch).

**attack** and **sustain** (the `amp` page, with colour; 2026-11-08): at 0 and 0, macro's ping
as before (the gate opens at once and falls by decay, held or not). Attack (0-4 s) opens the
gate over that time; sustain holds it at that level while the key is down, and the release falls
by decay: a pad. The gate is a low-pass too, so a slow attack also brightens as it opens.
Here the word ends by itself, held or not: attack fades it in, sustain holds only what is left.

**A bank change under ringing words** (2026-11-14, the user's unit: a chord that played on through
every release and mute): plaits' LPC controller then plays the frame `word` points at, held until
the next trigger, and the words bypass the gate, so a voice not played again droned for ever. With
the trigger patched it now falls silent (the gain glides to 0 over the block) until its next note
(`hushed_` in `lpc_speech_synth_controller`). `poly_test` (POLY_BANK_TEST): chords with the knob
turned between them and once while they ring, then silence.
