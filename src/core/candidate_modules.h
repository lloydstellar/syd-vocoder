// Nord modules used by some presets: OscSlvE
// (type 13), Sample&Hold (53), LogicInv (70), GainControl (44), 4-1Switch (79) and
// FormantOsc (96). Tested against tests/vectors/candidates
// (tests/candidate_block_tests.cpp).
#pragma once

#include "core/dsp24.h"

#include <array>

namespace syd
{
// ---- OscSlvE: sine slave (type 13) -----------------------------------------------------
// inc = lim((ratio * mst << 6) + FMA * amount); the OscC sine of the phase before the
// step; out = AM * sine (AM unconnected: 0.25).
class OscSlvE
{
public:
    using Word = dsp24::Word;
    enum class Param { detune, fine, fma, mute };

    OscSlvE() noexcept { update(); }
    void setParam (Param p, int value) noexcept;
    void setWord (Param p, Word w) noexcept;
    Word word (Param p) const noexcept;
    void reset (Word phase) noexcept { y1 = dsp24::sext24 (phase); }
    Word processSample (Word mst, Word fma = 0) noexcept;

private:
    void update() noexcept;
    int detune = 64, fine = 64, fmaAmt = 0, mute = 0;
    Word x0 = 0, y0 = 0, y1 = 0;
};

// ---- Sample&Hold (type 53), audio rate -------------------------------------------------
// Takes the input when trig > 0 and the previous trig <= 0; holds it otherwise.
class SampleHold
{
public:
    using Word = dsp24::Word;
    void reset() noexcept { prev = out = 0; }
    Word processSample (Word trig, Word in) noexcept
    {
        if (trig > 0 && prev <= 0)
            out = in;
        prev = trig;
        return out;
    }
    Word value() const noexcept { return out; }

private:
    Word prev = 0, out = 0;
};

// ---- LogicInv (type 70), control rate: 0 when in > 0, else 64 units --------------------
struct LogicInv
{
    static constexpr dsp24::Word tick (dsp24::Word in) noexcept { return in > 0 ? 0 : 0x200000; }
};

// ---- GainControl (type 44), audio rate -------------------------------------------------
// Lvl Shift off: out = 4 in control; on: out = 2 in (control + 0.25).
class GainControl
{
public:
    using Word = dsp24::Word;
    void setShift (int v) noexcept { shift = v != 0; }
    Word processSample (Word in, Word control) const noexcept
    {
        using namespace dsp24;
        const Acc a = mpy (in, control) + mpy (shift ? 0x200000 : 0, in);
        return accToWord (asl (a, shift ? 1 : 2));
    }

private:
    bool shift = false;
};

// ---- 4-1Switch (type 79), audio rate, one selected input -------------------------------
// out = lim(s + L x / 2), s = lim(L x[n-1] / 2): the level times the mean of this and
// the last sample. Levels ramp (shift 6): word() and setWord().
class Switch4
{
public:
    using Word = dsp24::Word;
    void setLevel (int v) noexcept;
    Word word() const noexcept;
    void setWord (Word w) noexcept { levelW = w; }
    void setMute (int v) noexcept { mute = v != 0; }
    void reset() noexcept { y1 = 0; }
    Word processSample (Word x) noexcept
    {
        using namespace dsp24;
        const Acc a = mute ? 0 : asr (mpy (levelW, x), 1);
        const Acc b = accFromWord (y1) + a;
        y1 = accToWord (a);
        return accToWord (b);
    }

private:
    int level = 127;
    bool mute = false;
    Word levelW = 0x7fffff, y1 = 0;
};

// ---- FormantOsc (type 96) --------------------------------------------------------------
// Control part (24 kHz): MasterOsc pitch -> frequency word f (also the Slv output) and the
// timbre seed. Audio part: four sub-steps per sample of a one-pole lowpass towards a
// 24-bit LFSR word that restarts from the seed at every period; the mean of the four.
class FormantOsc
{
public:
    using Word = dsp24::Word;
    using Acc = dsp24::Acc;
    enum class Param { coarse, fine, kbt, mute, timbre, pma1, pma2 };

    FormantOsc() noexcept { update(); }
    void setParam (Param p, int value) noexcept;
    void setWord (Param p, Word w) noexcept;
    Word word (Param p) const noexcept;
    void reset (Word phase) noexcept;
    void controlTick (Word note, Word pitch1, Word pitch2, Word timbreIn = 0) noexcept;
    Word processSample() noexcept;
    Word slv() const noexcept { return freq; }

private:
    void update() noexcept;
    int coarse = 64, fine = 64, kbt = 1, mute = 0, timbre = 64, pma1 = 0, pma2 = 0;
    Word cX0 = 0, cX1 = 0, cY0 = 0, cX3 = 0, cY1 = 0;
    Word freq = 0, seed = 0x001e1f, state = 0, phase = 0, lfsr = 0;
};
} // namespace syd
