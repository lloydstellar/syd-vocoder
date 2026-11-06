// Filter and EQ modules of the Nord Modular G1 in 24-bit fixed point:
// FilterA (86), FilterB (87), FilterC (50), FilterD (49), FilterE (51), FilterF (92),
// EqMid (103), EqShelving (104). Tested sample for sample against
// tests/vectors/voice_output (tests/voice_output_tests.cpp).
//
// Audio at 96 kHz, one call per sample. FilterD, FilterF and EqMid also have a 24 kHz
// control part: it runs at the start of every 4th call (the 1st, 5th, ... sample after
// construction or reset()), before the audio part of that sample, and reads the
// modulation inputs of that sample.
//
// Parameters are raw Nord values; setParam() is the parameter write and takes
// effect from the next sample (values computed by the DSP control part from the next
// control tick). Signals and modulation inputs are 24-bit words; modulation inputs are
// in DSP full scale (1 Nord unit = 1/256, Note input = (key - 64)/256).
// word(p) is the parameter word for p from the whole values, setWord(p, w) writes such
// a word, including the words derived from it. Both serve the parameter ramp
// (core/param_ramp.h); a written word is kept until the next setParam call.
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/module_params.h"

#include <array>

namespace syd
{
// FilterA (86): 6 dB lowpass, y = (1-p) x + p y[n-1], rounded.
class FilterA
{
public:
    using Word = dsp24::Word;
    enum Param { frequency, numParams };
    static constexpr std::array<ParamInfo, numParams> params { { { "Frequency", 127, 64 } } };

    FilterA() noexcept { setParam (frequency, 64); }
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param) const noexcept { return value; }
    void reset() noexcept { y = 0; }
    Word processSample (Word x) noexcept;

private:
    int value = 64;
    Word cx = 0, cy = 0, y = 0;
};

// FilterB (87): 6 dB highpass, H = (1+p)/2 (1 - z^-1)/(1 - p z^-1).
class FilterB
{
public:
    using Word = dsp24::Word;
    enum Param { frequency, numParams };
    static constexpr std::array<ParamInfo, numParams> params { { { "Frequency", 127, 64 } } };

    FilterB() noexcept { setParam (frequency, 64); }
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param) const noexcept { return value; }
    void reset() noexcept { s = 0; }
    Word processSample (Word x) noexcept;

private:
    int value = 64;
    Word p = 0, c = 0, s = 0;
};

// Outputs of the 12 dB multimode filters.
struct MultimodeOut
{
    dsp24::Word lp = 0, bp = 0, hp = 0;
};

// FilterC (50): static 12 dB multimode (Chamberlin SVF), outputs LP, BP, HP.
class FilterC
{
public:
    using Word = dsp24::Word;
    enum Param { frequency, resonance, gainComp, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Frequency", 127, 60 },
        { "Resonance", 127, 0 },
        { "Gain comp", 1, 1 },
    } };

    FilterC() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept { A = B = 0; }
    MultimodeOut processSample (Word x) noexcept;

private:
    std::array<int, numParams> values {};
    Word f = 0, d = 0, d2 = 0, d2f = 0;
    Word A = 0, B = 0;
};

// FilterD (49): dynamic 12 dB multimode SVF with cubic damping term; coefficients at
// 24 kHz from KBT * note + Freq MA * fm.
class FilterD
{
public:
    using Word = dsp24::Word;
    enum Param { frequency, kbt, resonance, freqMod, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Frequency", 127, 60 },
        { "KBT", 127, 64 },
        { "Resonance", 127, 0 },
        { "Freq MA", 127, 0 },
    } };

    FilterD() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept; // states and control coefficients 0, next sample is a control tick
    MultimodeOut processSample (Word x, Word note = 0, Word fm = 0) noexcept;

private:
    void control (Word note, Word fm) noexcept;

    std::array<int, numParams> values {};
    Word f0 = 0, kbtWord = 0, fmaWord = 0, r = 0, gin = 0; // parameter words
    Word F = 0, r2 = 0, D = 0;                             // control
    Word L = 0, B = 0;
    unsigned count = 0;
};

// FilterE (51): 12/24 dB multimode (LP, BP, HP, BR), one or two SVF sections,
// everything at 96 kHz.
class FilterE
{
public:
    using Word = dsp24::Word;
    enum Param { type, gainComp, freqMod1, frequency, kbt, resMod, resonance, slope, freqMod2, bypass, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Type", 3, 0 },          // 0 LP, 1 BP, 2 HP, 3 BR
        { "Gain comp", 1, 1 },
        { "Freq MA 1", 127, 0 },
        { "Frequency", 127, 60 },
        { "KBT", 127, 64 },
        { "Res MA", 127, 0 },
        { "Resonance", 127, 0 },
        { "Slope", 1, 1 },         // 0 = 12 dB, 1 = 24 dB
        { "Freq MA 2", 127, 0 },
        { "Bypass", 1, 0 },
    } };

    FilterE() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept { L1 = B1 = L2 = B2 = 0; }
    Word processSample (Word x, Word note = 0, Word fm1 = 0, Word fm2 = 0, Word resModIn = 0) noexcept;

private:
    std::array<int, numParams> values {};
    Word f0 = 0, kbtWord = 0, fma1 = 0, fma2 = 0, resma = 0, res = 0, k = 0;
    Word L1 = 0, B1 = 0, L2 = 0, B2 = 0;
};

// FilterF (92): classic 4-pole lowpass with cubic input clipper and global feedback,
// 12/18/24 dB taps; pole coefficient at 24 kHz.
class FilterF
{
public:
    using Word = dsp24::Word;
    enum Param { frequency, kbt, resonance, freqMod1, freqMod2, slope, bypass, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Frequency", 127, 60 },
        { "KBT", 127, 64 },
        { "Resonance", 127, 0 },
        { "Freq MA 1", 127, 0 },
        { "Freq MA 2", 127, 0 },
        { "Slope", 2, 2 },         // 0 = 12 dB, 1 = 18 dB, 2 = 24 dB
        { "Bypass", 1, 0 },
    } };

    FilterF() noexcept;
    // Writing Resonance 127 also sets the feedback state to 0.25 (kicks self-oscillation),
    // every time it is written.
    void setParam (Param p, int value) noexcept;
    // setParam without the Resonance 127 kick: the value of a ramped write (the ramp's
    // setWord kicks when the word reaches the Resonance 127 word, as on the Nord).
    void setValue (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept; // states 0, G = 1, next sample is a control tick
    Word processSample (Word x, Word note = 0, Word fm1 = 0, Word fm2 = 0) noexcept;

private:
    void control (Word note, Word fm1, Word fm2) noexcept;

    std::array<int, numParams> values {};
    Word w0 = 0, kbtWord = 0, fma1 = 0, fma2 = 0, k = 0;
    Word G = dsp24::wordMax;
    std::array<Word, 4> s {};
    Word fb = 0;
    unsigned count = 0;
};

// EqShelving (104): first-order shelving EQ (Zoelzer form) with input level.
class EqShelving
{
public:
    using Word = dsp24::Word;
    enum Param { freq, gain, shelving, bypass, inputLevel, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Freq", 127, 60 },
        { "Gain", 127, 64 },       // (v - 64) * 18/64 dB, 127 = +18 dB
        { "Shelving", 1, 0 },      // 0 = low shelf, 1 = high shelf
        { "Bypass", 1, 0 },
        { "Input Lvl", 127, 127 },
    } };

    EqShelving() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept { h = 0; }
    Word processSample (Word x) noexcept;

private:
    void update() noexcept;

    void coefficients() noexcept;
    std::array<int, numParams> values {};
    Word tWord = 0, gWord = 0; // the Freq and Gain words (tan, gain)
    Word c = 0, g8 = 0, lvl = 0;
    Word h = 0;
};

// EqMid (103): peaking EQ (Zoelzer form) on a second-order allpass. The parameter write
// sets target coefficients; the control part glides the live coefficients toward them
// at 24 kHz (X = 0.994140625 X + 0.005859 T, time constant 7.1 ms). After construction
// and reset() the live coefficients are 0 (flat, as after loading a patch).
class EqMid
{
public:
    using Word = dsp24::Word;
    enum Param { midFreq, gain, bandwidth, bypass, inputLevel, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Mid freq", 127, 60 },
        { "Gain", 127, 64 },
        { "Bandwidth", 127, 64 },
        { "Bypass", 1, 0 },
        { "Input Lvl", 127, 127 },
    } };

    EqMid() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept; // states 0, live coefficients 0, next sample is a control tick
    // Set the live coefficients to the targets at once (a test aid;
    // not something the Nord does).
    void snapCoefficients() noexcept { live = target; }
    Word processSample (Word x) noexcept;

private:
    void update() noexcept;

    std::array<int, numParams> values {};
    std::array<Word, 3> target {}, live {}; // k0 = -cos(w)/2, k1 = -c, g/8
    Word lvl = 0;
    Word s1 = 0, s2 = 0;
    unsigned count = 0;
};

// VocalFilter (45): four Chamberlin formant sections on the same input, output = lowpass
// of section 1 + bandpass of sections 2..4. Formant frequencies and gains are morphed
// between three vowels by the Navigator at 24 kHz.
class VocalFilter
{
public:
    using Word = dsp24::Word;
    enum Param { vowel1, vowel2, vowel3, level, navigator, navMod, frequency, freqMod, resonance, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "Vowel 1", 8, 0 },       // A E I O U Y AA AE OE
        { "Vowel 2", 8, 1 },
        { "Vowel 3", 8, 2 },
        { "Level", 127, 100 },
        { "Navigator", 127, 64 },
        { "Nav. MA", 127, 0 },
        { "Frequency", 127, 64 },
        { "Freq MA", 127, 0 },
        { "Resonance", 127, 64 },
    } };

    VocalFilter() noexcept;
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    void reset() noexcept; // states 0, initial coefficients, next sample is a control tick
    // navModIn, fmIn: control-rate inputs (read at control ticks).
    Word processSample (Word x, Word navModIn = 0, Word fmIn = 0) noexcept;

private:
    void update() noexcept;
    void control (Word navModIn, Word fmIn) noexcept;

    std::array<int, numParams> values {};
    std::array<int32_t, 8> mid {}, deltaLeft {}, deltaRight {}; // deltas can exceed a word
    Word nav = 0, freq = 0, navma = 0, fma = 0, q2 = 0, lvl2 = 0;
    std::array<Word, 4> c0 {}, c1 {}, c2 {};
    std::array<Word, 4> L {}, B {};
    unsigned count = 0;
};
} // namespace syd
