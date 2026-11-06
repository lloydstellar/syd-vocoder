// Effect and mixer modules of the Nord Modular G1 in 24-bit fixed point:
// StereoChorus (94), Phaser (102), Overdrive (62), Mixer3 (19), Mixer8 (40),
// X-Fade (18), Pan (47), RingMod (117), WaveWrap (74). Tested sample for sample against
// tests/vectors/voice_output and tests/vectors/exact (tests/voice_output_tests.cpp,
// tests/exact_block_tests.cpp).
//
// Audio at 96 kHz, one call per sample. StereoChorus, Phaser and Overdrive also have a
// 24 kHz control part: it runs at the start of every 4th call (the 1st, 5th, ... sample
// after construction or reset()), before the audio part of that sample, and reads the
// control-rate modulation inputs of that sample.
// Parameters are raw Nord values and take effect from the next sample (values computed
// by the control part from the next control tick). Inputs are 24-bit words.
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/module_params.h"

#include <array>
#include <cstdint>

namespace syd
{
// word(p) is the parameter word for p from the whole value, setWord(p, w) writes such a
// word, including the words derived from it. Both serve the parameter ramp
// (core/param_ramp.h); a written word is kept until the next setParam call.

// StereoChorus (94): 256-sample delay line, four 4-point Lagrange taps at 1/32 sample
// resolution, triangle LFO at 24 kHz, wet = A, dry = 1 - A/2. Mono in, stereo out.
class StereoChorus
{
public:
    using Word = dsp24::Word;
    enum Param { detune, amount, bypass, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "detune", 127, 64 },
        { "amount", 127, 64 },
        { "bypass", 1, 0 },
    } };

    explicit StereoChorus (uint32_t startPhase = 0) noexcept;
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;

    // Clear the delay line and start the LFO at startPhase (24-bit). The Nord writes a
    // random number here on every patch load; tests use a fixed value.
    void reset (uint32_t startPhase) noexcept;

    StereoWord processSample (Word in) noexcept;

private:
    struct Tap
    {
        int delay = 0, frac = 0; // D (integer samples), j (1/32)
    };
    void controlTick() noexcept;
    Word readTap (Tap t) const noexcept;

    std::array<int, numParams> values {};
    Word detuneWord = 512, wet = 0, dry = 0;
    std::array<Word, 259> buf {}; // 256 + 3 guard words
    int idx = 0;
    uint32_t phase = 0;
    std::array<Tap, 4> taps {};
    unsigned count = 0;
};

// Phaser (102): six SVF allpass sections with shared g and Q, output tap after section
// Peaks+1, feedback from that tap, triangle LFO at 24 kHz.
class Phaser
{
public:
    using Word = dsp24::Word;
    enum Param { rate, lfo, cfMod, centerFreq, spreadMod, feedback, peaks, spread, bypass, depth, inputLevel, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "rate", 127, 60 },
        { "lfo", 1, 0 },
        { "cf_mod", 127, 0 },
        { "center_freq", 127, 64 },
        { "spread_mod", 127, 0 },
        { "feedback", 127, 64 },
        { "peaks", 5, 0 },
        { "spread", 127, 64 },
        { "bypass", 1, 0 },
        { "depth", 127, 64 },
        { "input_level", 127, 127 },
    } };

    Phaser() noexcept;
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;

    // States, LFO phase and control values 0, next sample is a control tick.
    void reset() noexcept;

    // cfModIn, spreadModIn: control-rate inputs (read at control ticks).
    Word processSample (Word in, Word cfModIn = 0, Word spreadModIn = 0) noexcept;

private:
    void controlTick (Word cfModIn, Word spreadModIn) noexcept;

    std::array<int, numParams> values {};
    void feedbackWords (Word f) noexcept;
    Word fbCoef = 0, dryWord = 0, wetWord = 0, lvl = 0; // parameter words
    Word rateWord = 0, cfModWord = 0, centerWord = 0, spreadModWord = 0, spreadWord = 0, depthWord = 0;
    uint32_t lfoPhase = 0;
    Word g = 0, k = 0;
    std::array<Word, 6> stP {}, stQ {};
    Word fb = 0;
    unsigned count = 0;
};

// Overdrive (62): cubic soft clip 1.5 s - 0.5 s^3 with a drive-dependent threshold,
// parameters computed at 24 kHz.
class Overdrive
{
public:
    using Word = dsp24::Word;
    enum Param { overdriveMod, overdrive, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "overdrive_mod", 127, 0 },
        { "overdrive", 127, 0 },
    } };

    Overdrive() noexcept;
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    void reset() noexcept; // control words to their initial values, next sample is a control tick

    Word processSample (Word in, Word modIn = 0) noexcept; // modIn: control-rate input

private:
    void controlTick (Word modIn) noexcept;

    std::array<int, numParams> values {};
    Word odWord = 0, maWord = 0;
    Word T = dsp24::wordMax, A = 0, c = 0x1000;
    unsigned count = 0;
};

// Mixer (type 19, 3 inputs): out = round(sum in_k * lc(v_k)), saturated.
class Mixer3
{
public:
    using Word = dsp24::Word;
    enum Param { level1, level2, level3, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "level1", 127, 127 },
        { "level2", 127, 127 },
        { "level3", 127, 127 },
    } };

    Mixer3() noexcept;
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    Word processSample (Word in1, Word in2 = 0, Word in3 = 0) const noexcept;

private:
    std::array<int, numParams> values {};
    std::array<Word, 3> gains {};
};

// Mixer (type 40, 8 inputs): out = round(sum in_k * lc(v_k)), halved if -6 dB is on,
// then saturated.
class Mixer8
{
public:
    using Word = dsp24::Word;
    enum Param { level1, level2, level3, level4, level5, level6, level7, level8, minus6db, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "level1", 127, 100 }, { "level2", 127, 100 }, { "level3", 127, 100 }, { "level4", 127, 100 },
        { "level5", 127, 100 }, { "level6", 127, 100 }, { "level7", 127, 100 }, { "level8", 127, 100 },
        { "minus6db", 1, 1 },
    } };

    Mixer8() noexcept;
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    Word processSample (const Word* in8) const noexcept; // 8 inputs (unconnected = 0)

private:
    std::array<int, numParams> values {};
    std::array<Word, 8> gains {};
};

// X-Fade (18): F = limit((v-64)/64 + 8 MA mod), out = round((1-F)/2 in1 + (1+F)/2 in2).
class XFade
{
public:
    using Word = dsp24::Word;
    enum Param { mod, crossfade, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "mod", 127, 0 },
        { "crossfade", 127, 64 },
    } };

    XFade() noexcept { values = { 0, 64 }; }
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    Word processSample (Word in1, Word in2, Word modIn = 0) const noexcept; // modIn per sample

    // Gains of the two inputs for a crossfade value without modulation (gain stage law).
    static std::array<Word, 2> gains (int crossfade) noexcept;

private:
    std::array<int, numParams> values {};
    Word words[numParams] { 0, 0 }; // MA (v << 16), crossfade ((v << 14) - 1/8)
};

// Diode (82): mode 0 passes, 1 half-wave (negative -> 0), 2 full-wave (|x|, -1.0 ->
// 1 - 2^-23). Used for the rectified LFO ("unipolar").
struct Diode
{
    static constexpr dsp24::Word process (dsp24::Word x, int mode) noexcept
    {
        if (mode == 1)
            return x < 0 ? 0 : x;
        if (mode == 2)
            return x < 0 ? (x == dsp24::wordMin ? dsp24::wordMax : -x) : x;
        return x;
    }
};

// Pan (47): P = limit((v-64)/64 + 8 MA mod), L = in (1-P)/2, R = in (1+P)/2.
class Pan
{
public:
    using Word = dsp24::Word;
    enum Param { panMod, pan, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "pan_mod", 127, 0 },
        { "pan", 127, 64 },
    } };

    Pan() noexcept { values = { 0, 64 }; }
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    StereoWord processSample (Word in, Word modIn = 0) const noexcept; // modIn per sample

private:
    std::array<int, numParams> values {};
    Word words[numParams] { 0, 0 }; // MA (v << 16), pan ((v << 14) - 1/8)
};

// RingMod (117): D = limit(8 ((v-64)/64 + MA dmod)) with MA = v/128 (no 127 case),
// out = round(in (1-D)/2 + (1+D)/2 limit(4 in mod)): D = -1 dry, 0 AM, +1 ring
// modulation.
class RingMod
{
public:
    using Word = dsp24::Word;
    enum Param { depthMod, depth, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "depth_mod", 127, 0 },
        { "depth", 127, 64 },
    } };

    RingMod() noexcept { values = { 0, 64 }; }
    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    Word processSample (Word in, Word mod, Word depthModIn = 0) const noexcept; // inputs per sample

private:
    std::array<int, numParams> values {};
    Word words[numParams] { 0, 0 }; // MA (v << 16), depth ((v << 14) - 1/8)
};

// WaveWrap (74): W = max(4 (wrap + MA mod), 1/16), t = 64 W in, out = tri(t) / 4 with a
// triangle fold of period 4; wrap word 0x20000 + 15480 v (1/64 .. 0.25), MA v << 16
// (127 -> 0x7fffff). Audio rate, no state. The mod input may be wired to the module's
// own input (Cylon).
class WaveWrap
{
public:
    using Word = dsp24::Word;
    enum Param { wrapMod, wrap, numParams };
    static constexpr std::array<ParamInfo, numParams> params { {
        { "wrap_mod", 127, 0 },
        { "wrap", 127, 0 },
    } };

    void setParam (Param p, int value) noexcept;
    int param (Param p) const noexcept { return values[p]; }
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    Word processSample (Word in, Word modIn) const noexcept; // inputs per sample

private:
    std::array<int, numParams> values {};
    Word words[numParams] { 0, 0x20000 }; // MA (v << 16), wrap (0x20000 + 15480 v)
};
} // namespace syd
