// OscA: the Nord Modular G1 "Multiple Oscillator A" (module type 7) in 24-bit fixed
// point: sine, triangle, saw and pulse, the two pitch modulation inputs, linear FM, pulse
// width modulation and sync. Tested sample for sample against tests/vectors/osc_a
// (tests/synth_tests.cpp).
//
// Rates: everything runs at the 96 kHz audio rate, the note input included.
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
class OscA
{
public:
    using Word = dsp24::Word;
    enum class Param { coarse, fine, kbt, pw, waveform, pma1, pma2, fma, pwma, mute };
    enum Waveform { sine = 0, triangle = 1, saw = 2, pulse = 3 };

    OscA() noexcept { setParams (64, 64, 64); }

    // Raw Nord values 0..127 (clamped). Defaults 64/64/64: E4 (329.63 Hz) at key 64,
    // no detune, one semitone per key.
    void setParams (int coarse, int fine, int kbt) noexcept;

    // Any parameter, raw Nord value (waveform 0..3, mute 0/1). Defaults: PW 64, waveform
    // saw, modulation amounts 0, mute off.
    void setParam (Param p, int value) noexcept;
    // Morph between two parameter steps (src/core/preset.h): the parameter word written
    // for p instead of the word of a whole value. Kept until the next setParam call.
    // Also the write of the parameter ramp (core/param_ramp.h); coarse and fine both
    // write the frequency word.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values: the ramp target. Coarse and fine
    // give the frequency word.
    Word word (Param p) const noexcept;

    // Start values after a patch load: the phase (y3) is a random word on the
    // Nord, the sync memory (y2) and the averaging state (y4) are 0.
    void reset (Word phase) noexcept;

    // One 96 kHz sample with the modulation inputs unpatched (all 0).
    Word processSample (Word note) noexcept { return processSample (note, 0, 0, 0, 0, 0); }

    // One 96 kHz sample. note: the Keyboard Note signal, (key - 64) units = (key - 64) << 15,
    // plus any bend offset; pitch1, pitch2: pitch inputs (scaled by Pitch MA 1/2); pwm:
    // PW mod input (PW MA); sync: a rising zero crossing resets the phase; fma: linear FM
    // (FM amount). Returns the output (+-0.25 full swing); slv() is the Slv output.
    Word processSample (Word note, Word pitch1, Word pitch2 = 0, Word pwm = 0, Word sync = 0, Word fma = 0) noexcept;

    Word phase() const noexcept { return y3; }
    Word frequencyWord() const noexcept { return x4; }
    Word slv() const noexcept { return slvWord; }

    // Keyboard Note signal for a key (0..127) plus an offset in note-signal LSBs
    // (1 semitone = 0x8000), as the Nord sends it.
    static Word noteSignal (int key, int offset = 0) noexcept;

    // Exposed for the tests.
    static Word pitchExp (dsp24::Acc a) noexcept;
    static dsp24::Acc div7 (dsp24::Acc num, Word den) noexcept;

private:
    void update() noexcept;
    int coarse = 64, fine = 64, kbt = 64, pwKnob = 64, wave = saw, pma1 = 0, pma2 = 0, fmaAmt = 0, pwma = 0, mute = 0;
    Word x0 = 0;  // KBT word
    Word x1 = 0;  // Pitch MA 1
    Word y0 = 0;  // Pitch MA 2
    Word y1 = 0;  // PW MA (linear)
    Word x3 = 0;  // pulse width word
    Word x4 = 0;  // frequency factor F (coarse, fine, master tune)
    Word x5 = 0;  // FM amount
    Word y2 = 0;  // previous sync input
    Word y3 = 0;  // phase, one half-step ahead
    Word y4 = 0;  // averaging state of the output stage
    Word slvWord = 0;
};
} // namespace syd
