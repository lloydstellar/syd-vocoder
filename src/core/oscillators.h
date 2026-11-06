// Nord Modular G1 sound sources in 24-bit fixed point: OscB (type 8),
// OscC (9), OscSlvB (10), OscSlvC (11), OscSlvFM (85), MasterOsc (97),
// SpectralOsc (107) and OscSineBank (106). Each class is tested against
// tests/vectors/carrier (tests/carrier_tests.cpp), for every sample.
//
// Parameters are raw Nord values 0..127 (switches 0/1), set with setParam(); the
// parameter words are recomputed at once. Inputs are
// Q23 words, unpatched inputs read 0 except the AM inputs (0.25). Start phases are
// passed to reset() (random words on the Nord).
//
// Rates: processSample() is one 96 kHz sample. controlTick() (OscB, SpectralOsc,
// MasterOsc) is one 24 kHz tick; the chain runs it before the audio sample
// with index 4k, and its results
// are used by the audio code from that sample on.
//
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
// ---- OscB: Multiple Oscillator B (type 8) ---------------------------------------------
// OscA's waveform kernels at 96 kHz; pitch and pulse width at 24 kHz, held. No sync, no
// PW knob: pw = 0.98 * limit(8 * PWMA * pwm), 50 % when nothing is patched.
class OscB
{
public:
    using Word = dsp24::Word;
    enum class Param { coarse, fine, kbt, waveform, pma1, pma2, fma, pwma, mute };
    enum Waveform { sine = 0, triangle = 1, saw = 2, pulse = 3 };

    OscB() noexcept;
    void setParam (Param p, int value) noexcept;
    // Morph between two parameter steps (src/core/preset.h): the parameter word written
    // for p instead of the word of a whole value. Kept until the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    // Audio phase; averaging state, frequency and pulse width words to 0.
    void reset (Word phase) noexcept;
    // One 24 kHz tick: note = Keyboard Note signal ((key-64) << 15), pitch inputs, PW mod.
    // Returns the frequency word, which is also the Slv output.
    Word controlTick (Word note, Word pitch1 = 0, Word pitch2 = 0, Word pwm = 0) noexcept;
    // One 96 kHz sample; fma: linear FM input. Returns the output (+-0.25 full swing).
    Word processSample (Word fma = 0) noexcept;
    Word slv() const noexcept { return freq; }

private:
    void update() noexcept;
    int coarse = 64, fine = 64, kbt = 64, wave = saw, pma1 = 0, pma2 = 0, fmaAmt = 0, pwma = 0, mute = 0;
    Word cX0 = 0, cX1 = 0, cY1 = 0, cY2 = 0, cX4 = 0, aX0 = 0; // parameter words
    Word freq = 0, pw = 0;                                     // control outputs
    Word y1 = 0, y2 = 0;                                       // phase, averaging state
};

// ---- OscC: Sine Oscillator (type 9) ----------------------------------------------------
// Audio-rate pitch, linear FM, out = sine of the phase before the update * AM input.
class OscC
{
public:
    using Word = dsp24::Word;
    enum class Param { coarse, fine, kbt, pma, fma, mute };

    OscC() noexcept;
    void setParam (Param p, int value) noexcept;
    // A parameter word as written by the parameter ramp (core/param_ramp.h); kept until
    // the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    void reset (Word phase) noexcept;
    // note is used only with KBT on (KBT on = 1 semitone per key, no x2).
    Word processSample (Word note, Word pitch = 0, Word fma = 0, Word am = 0x200000) noexcept;
    Word slv() const noexcept { return slvWord; }

private:
    void update() noexcept;
    int coarse = 64, fine = 64, kbt = 1, pma = 0, fmaAmt = 0, mute = 0;
    Word x0 = 0, x3 = 0, x4 = 0;
    Word y0 = 0, slvWord = 0;
};

// ---- MasterOsc (type 97) ---------------------------------------------------------------
// Control rate only: the frequency word slv = 128 E F that slaves multiply by their ratio.
class MasterOsc
{
public:
    using Word = dsp24::Word;
    enum class Param { coarse, fine, kbt, pma1, pma2 };

    MasterOsc() noexcept;
    void setParam (Param p, int value) noexcept;
    // Morph between two parameter steps (src/core/preset.h): the parameter word written
    // for p instead of the word of a whole value. Kept until the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    Word controlTick (Word note, Word pitch1 = 0, Word pitch2 = 0) noexcept;
    Word slv() const noexcept { return out; }

private:
    void update() noexcept;
    int coarse = 64, fine = 64, kbt = 1, pma1 = 0, pma2 = 0;
    Word x0 = 0, x1 = 0, y0 = 0, x2 = 0;
    Word out = 0;
};

// ---- OscSlvC: sawtooth slave (type 11) -------------------------------------------------
class OscSlvC
{
public:
    using Word = dsp24::Word;
    enum class Param { detune, fine, fma, mute };

    OscSlvC() noexcept;
    void setParam (Param p, int value) noexcept;
    // A parameter word as written by the parameter ramp (core/param_ramp.h); kept until
    // the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    void reset (Word phase) noexcept;
    // mst: the master's Slv word; fma: linear FM input.
    Word processSample (Word mst, Word fma = 0) noexcept;

private:
    void update() noexcept;
    int detune = 64, fine = 64, fmaAmt = 0, mute = 0;
    Word x0 = 0, y0 = 0;
    Word y1 = 0, y2 = 0;
};

// ---- OscSlvB: pulse slave (type 10) ----------------------------------------------------
class OscSlvB
{
public:
    using Word = dsp24::Word;
    enum class Param { detune, fine, pw, pwma, mute };

    OscSlvB() noexcept;
    void setParam (Param p, int value) noexcept;
    // Morph between two parameter steps (src/core/preset.h): the parameter word written
    // for p instead of the word of a whole value. Kept until the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    void reset (Word phase) noexcept;
    Word processSample (Word mst, Word pwm = 0) noexcept;

private:
    void update() noexcept;
    int detune = 64, fine = 64, pwKnob = 64, pwma = 0, mute = 0;
    Word x0 = 0, y1 = 0, y0 = 0;
    Word y3 = 0, y4 = 0;
};

// ---- OscSlvFM: FM slave (type 85) ------------------------------------------------------
// Sine slave with phase modulation (the change of amt * fmb is added to the phase),
// sync, "-3 Oct" switch.
class OscSlvFM
{
public:
    using Word = dsp24::Word;
    enum class Param { detune, fine, oct3, fmb, mute };

    OscSlvFM() noexcept;
    void setParam (Param p, int value) noexcept;
    // Phase; previous amt*fmb and previous sync to 0.
    void reset (Word phase) noexcept;
    Word processSample (Word mst, Word fmb = 0, Word sync = 0) noexcept;

private:
    void update() noexcept;
    int detune = 64, fine = 64, oct3 = 0, fmbAmt = 0, mute = 0;
    Word x0 = 0, y0 = 0;
    Word y1 = 0, y2 = 0, x1 = 0;
};

// ---- SpectralOsc (type 107) ------------------------------------------------------------
// DSF oscillator: out = -cos(th) / (4 (1 - 2 a s2 + a^2)), 11-bit division; a = shape
// faded by max(0, 1 - f/6000 Hz) at control rate.
class SpectralOsc
{
public:
    using Word = dsp24::Word;
    enum class Param { coarse, fine, shape, partials, pma1, pma2, fma, shapeMa, kbt, mute };

    SpectralOsc() noexcept;
    void setParam (Param p, int value) noexcept;
    // Morph between two parameter steps (src/core/preset.h): the parameter word written
    // for p instead of the word of a whole value. Kept until the next setParam call.
    void setWord (Param p, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p) const noexcept;
    // Audio phase; effective shape and frequency words to 0.
    void reset (Word phase) noexcept;
    Word controlTick (Word note, Word pitch1 = 0, Word pitch2 = 0, Word shapeMod = 0) noexcept;
    Word processSample (Word fma = 0) noexcept;
    Word slv() const noexcept { return freq; }

private:
    void update() noexcept;
    int coarse = 64, fine = 64, shape = 64, partials = 1, pma1 = 0, pma2 = 0, fmaAmt = 0, shapeMa = 0, kbt = 1, mute = 0;
    Word cX0 = 0, cY0 = 0, cY1 = 0, cY2 = 0, cY3 = 0, cX2 = 0, aX0 = 0, aX1 = 0;
    Word y0 = 0, y4 = 0, freq = 0;
};

// ---- OscSineBank (type 106) ------------------------------------------------------------
// Six sines at master * ratio_k, each times its AM input and level, plus the mix input.
class OscSineBank
{
public:
    using Word = dsp24::Word;
    static constexpr int partials = 6;
    enum class Param { detune, fine, level, mute }; // per partial k = 0..5

    OscSineBank() noexcept;
    void setParam (Param p, int k, int value) noexcept;
    // A word of partial k as written by the parameter ramp (core/param_ramp.h): detune and
    // fine write the ratio word, level the level word. Kept until the next setParam call.
    void setWord (Param p, int k, Word w) noexcept;
    // The parameter word for p from the whole values, the target of the parameter ramp
    // (core/param_ramp.h).
    // Coarse and fine (detune and fine) give the one frequency (ratio) word.
    Word word (Param p, int k) const noexcept;
    // Phases of osc 1..6; previous sync to 0.
    void reset (const Word (&phases)[partials]) noexcept;
    // am: AM inputs of osc 1..6 (0x200000 when unpatched).
    Word processSample (Word mst, Word mixin = 0, Word sync = 0, const Word* am = nullptr) noexcept;

private:
    void update (int k) noexcept;
    int detune[partials] { 64, 64, 64, 64, 64, 64 }, fine[partials] { 64, 64, 64, 64, 64, 64 };
    int level[partials] { 100, 100, 100, 100, 100, 100 }, mute[partials] {};
    Word ratio[partials] {}, levelWord[partials] {};
    Word ph[partials] {};
    Word oldSync = 0;
};
} // namespace syd
