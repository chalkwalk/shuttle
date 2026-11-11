// chiptune: macro's model 7 as a polyphonic engine (modules/macro/poly.h): the NES's kind of
// square (morph: below the middle a synced square narrowing, above two squares detuned), each
// key at its own pitch, the chord a fast arpeggio in time as the NES played chords (harmonics:
// the chord, from octave (no arpeggio) through fifth, sus4, minor... to major; timbre: the
// arpeggio's speed, 0 off, up to 60 steps a second), over a triangle bass of 4 bits (the NES's
// own) an octave down in aux. macro's oscillators and chords (Emilie Gillet, MIT); the arpeggio
// in time is ours: on Plaits each trigger is one step (README.md). SPDX-License-Identifier: MIT
#include "plaits/dsp/engine/engine.h"
#include "plaits/dsp/chords/chord_bank.h"
#include "plaits/dsp/oscillator/nes_triangle_oscillator.h"
#include "plaits/dsp/oscillator/super_square_oscillator.h"

namespace chiptune {

class Engine : public plaits::Engine {
 public:
    void Init(stmlib::BufferAllocator *a)
    {
        square_.Init(), bass_.Init(), chords_.Init(a), chords_.Reset();
        step_ = 0, clock_ = 0;
    }
    void Reset() { chords_.Reset(); }
    void LoadUserData(const uint8_t *) { }
    void Render(const plaits::EngineParameters &p, float *out, float *aux, size_t size, bool *)
    {
        const float f0 = plaits::NoteToFrequency(p.note);
        if (p.trigger & plaits::TRIGGER_RISING_EDGE)
            step_ = 0, clock_ = 0;              // each note starts on its own pitch
        chords_.set_chord(p.harmonics);
        chords_.Sort();
        const int n = chords_.num_notes();
        if (p.timbre > 0.02f && n > 1) {
            // 8 to 60 steps a second (the NES's frame rate the fastest), stepped a block at a time
            clock_ += 8.0f * stmlib::SemitonesToRatio(34.9f * p.timbre) * float(size) / plaits::kSampleRate;
            while (clock_ >= 1.0f)
                clock_ -= 1.0f, step_ = step_ + 1 < n ? step_ + 1 : 0;
        } else
            step_ = 0;
        if (step_ >= n)
            step_ = 0;
        square_.Render(f0 * chords_.sorted_ratio(step_), p.morph * 0.995f, out, size);
        if (!p.aux_unused)
            bass_.Render(f0 * 0.5f, aux, size);
    }
 private:
    plaits::SuperSquareOscillator square_;
    plaits::NESTriangleOscillator<> bass_;
    plaits::ChordBank chords_;
    int step_;
    float clock_;
};

}  // namespace chiptune

#define POLY_ENGINE chiptune::Engine
#define POLY_NAME   "chiptune"
#define POLY_GAIN   0.42f                   // -24 LUFS (docs/LEVELS.md); macro's model_gain[7] is 0.27
#define POLY_POST(s) (s.already_enveloped = false, s.out_gain = 0.5f, s.aux_gain = 0.5f)
#define POLY_RAM    512                     // the chord bank's ratios (17 x 4 floats) and counts
#define POLY_TIMBRE_DEF 0                   // no arpeggio: a key plays its note
#define POLY_DESC   "Chiptune, poly: a square arpeggiating a chord over a triangle bass, after Emilie Gillet."
#define POLY_N_HARMONICS "chord"
#define POLY_N_TIMBRE    "arp"
#define POLY_N_MORPH     "pulse"
#define POLY_N_AUX       "bass"
#include "poly.h"
