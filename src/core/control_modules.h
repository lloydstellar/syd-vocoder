// Nord Modular G1 control-rate modules in 24-bit fixed point: LFOA (type 24),
// LFOC (26), the slave LFOs LFOSlvA/B/C/E (80, 27, 28, 30), PortamentoA (48),
// PortamentoB (16), AD-Env (84), Constant (43), ControlMixer (66), ClkDiv (69) and
// RndPulsGen (35). Each tick() is one 24 kHz control tick. Tested tick for tick against
// tests/vectors/carrier (tests/carrier_tests.cpp).
//
// Parameters are raw Nord values 0..127 (switches 0/1, LFO range 0..2, waveform 0..4).
// Signals are Q23 words; 64 units = 0x200000. Gate, trigger, reset and clock inputs
// are high when > 0; edges are rising edges through zero.
//
// word(p) is the parameter word for p from the whole values, setWord(p, w) writes such
// a word; both serve the parameter ramp (core/param_ramp.h). A written word is kept
// until the next setParam call.
//
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
// ---- LFOA (type 24) and LFOC (type 26) -------------------------------------------------
class LfoA
{
public:
    using Word = dsp24::Word;
    enum class Param { rate, range, waveform, rateMod, mono, kbt, phase, mute };
    enum Waveform { sine = 0, triangle = 1, saw = 2, invSaw = 3, square = 4 };

    void setParam (Param p, int value) noexcept; // mono on sets the phase to 0
    Word word (Param p) const noexcept;          // Rate: the rate word of rate and range
    void setWord (Param p, Word w) noexcept;
    // Phase accumulator (0 with Mono on, a random word with Mono off) and the
    // previous reset input.
    void reset (Word phase) noexcept;
    // rateIn: Rate mod input; note: Keyboard Note signal; reset: rising edge sets phase 0.
    Word tick (Word rateIn = 0, Word note = 0, Word resetIn = 0) noexcept;
    Word slv() const noexcept { return slvWord; } // Slv output of the last tick
    Word phase() const noexcept { return ph; }

private:
    void words() noexcept;
    int rate = 64, range = 1, wave = sine, rateMod = 0, kbt = 0, phaseKnob = 64, mute = 0;
    Word rateWord = 0, rateModWord = 0, kbtWord = 0, phaseWord = 0;
    Word ph = 0, prevReset = 0, slvWord = 0;

public:
    LfoA() noexcept { words(); }
};

class LfoC
{
public:
    using Word = dsp24::Word;
    enum class Param { rate, range, waveform, rateMod, mono, mute };

    LfoC() noexcept { words(); }
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    void reset (Word phase) noexcept;
    Word tick (Word rateIn = 0) noexcept;
    Word slv() const noexcept { return slvWord; }

private:
    void words() noexcept;
    int rate = 64, range = 1, wave = LfoA::sine, rateMod = 0, mute = 0;
    Word rateWord = 0, rateModWord = 0;
    Word ph = 0, slvWord = 0;
};

// ---- Slave LFOs ------------------------------------------------------------------------
// Kind A = LFOSlvA (80: waveform, phase, reset, mute), B = LFOSlvB (27, saw),
// C = LFOSlvC (28, sine), E = LFOSlvE (30, triangle). B, C and E keep a 48-bit phase and
// have no reset, phase or mute (those parameters are ignored for them).
class LfoSlave
{
public:
    using Word = dsp24::Word;
    enum class Kind { A, B, C, E };
    enum class Param { rate, phase, waveform, mono, mute };
    static constexpr Word defaultMaster = 0x1C20; // read by an unpatched Mst input

    explicit LfoSlave (Kind k = Kind::A) noexcept : kind (k) { words(); }
    // Changes the module (a patch load, followed by reset()).
    void setKind (Kind k) noexcept { kind = k; }
    void setParam (Param p, int value) noexcept;
    Word word (Param p) const noexcept; // Rate: the rate multiplier word; Phase: kind A
    void setWord (Param p, Word w) noexcept;
    // Start phase word: kind A the 24-bit phase, B/C/E the high word of the 48-bit phase
    // (a random word after a patch load). Clears the reset memory.
    void reset (Word phase) noexcept;
    Word tick (Word mst = defaultMaster, Word resetIn = 0) noexcept;

private:
    void words() noexcept;
    Kind kind;
    int rate = 64, phaseKnob = 64, wave = LfoA::sine, mute = 0;
    Word rateWord = 0, phaseWord = 0;
    int64_t ph = 0; // 24-bit word (A) or 48-bit accumulator value (B, C, E)
    Word prevReset = 0;
};

// ---- Portamento ------------------------------------------------------------------------
// One-pole glide with a 48-bit state; time to 99 % = T(v).
class PortamentoA
{
public:
    using Word = dsp24::Word;
    static constexpr Word onUnpatched = 0x7F0000;

    PortamentoA() noexcept { setTime (64); }
    void setTime (int value) noexcept;
    Word word() const noexcept; // the Time coefficient word (ramp target)
    void setWord (Word w) noexcept { k = w; }
    void reset() noexcept { prevIn = 0; state = 0; }
    // Target = the previous tick's input; on <= 0 passes that input straight through.
    Word tick (Word in, Word on = onUnpatched) noexcept;

private:
    int time = 64;
    Word k = 0;
    Word prevIn = 0;
    int64_t state = 0;
};

class PortamentoB
{
public:
    using Word = dsp24::Word;

    PortamentoB() noexcept { setTime (64); }
    void setTime (int value) noexcept;
    Word word() const noexcept; // the Time coefficient word (ramp target)
    void setWord (Word w) noexcept { k = w; }
    void reset() noexcept { state = 0; j1 = j2 = 0; }
    // Target = the current input; a rising edge on jmp (seen one tick late) jumps.
    Word tick (Word in, Word jmp = 0) noexcept;

private:
    int time = 64;
    Word k = 0;
    int64_t state = 0;
    Word j1 = 0, j2 = 0;
};

// ---- AD-Env (type 84) ------------------------------------------------------------------
// Linear attack, exponential decay. gate = 1 ("Env type"): trigger low ends the attack.
// The audio VCA is Adsr::vca (out = in * env * 4).
class AdEnv
{
public:
    using Word = dsp24::Word;
    enum class Param { attack, decay, gate };

    void setParam (Param p, int value) noexcept;
    void reset() noexcept { level = 0; seg = 1; prev = 0; }
    Word tick (Word trig, Word amp = 0x200000) noexcept;
    Word levelWord() const noexcept { return level; }

private:
    int attack = 0, decay = 77, gate = 0;
    Word level = 0, prev = 0;
    int seg = 1;
};

// ---- Constant (43) ---------------------------------------------------------------------
// No audio code: the value is written straight into the output.
struct Constant
{
    static constexpr dsp24::Word value (int level, bool unipolar) noexcept
    {
        level = level < 0 ? 0 : (level > 127 ? 127 : level);
        if (level == 127)
            return 0x200000;
        return unipolar ? level << 14 : (level << 15) - 0x200000;
    }
};

// ---- ControlMixer (66) -----------------------------------------------------------------
// out = +-L1 in1 +- L2 in2, saturated. mode 0: level curve, mode 1: linear v/128.
class ControlMixer
{
public:
    using Word = dsp24::Word;
    enum class Param { inv1, level1, inv2, level2, mode };

    void setParam (Param p, int value) noexcept;
    Word tick (Word in1, Word in2) const noexcept;

private:
    Word levelWord (int v) const noexcept;
    int inv1 = 0, level1 = 127, inv2 = 0, level2 = 127, mode = 0;
};

// ---- ClkDiv (69) -----------------------------------------------------------------------
// Counts both edges of clock > 0; output 64 units for the first v+1 of every 2v+2 edges.
class ClkDiv
{
public:
    using Word = dsp24::Word;

    void setDivider (int value) noexcept;
    void reset() noexcept { cnt = 0; prevSign = -1; prevReset = 0; }
    Word tick (Word clk, Word resetIn = 0) noexcept;

private:
    int v = 0, cnt = 0, prevSign = -1;
    Word prevReset = 0;
};

// ---- PartialGen (22) -------------------------------------------------------------------
// out = sign(in) * 12 log2(n) / 256 with n = 1 + min(31, round(256 |in Range|)): the input
// picks a harmonic number, the output is its interval in keyboard pitch units.
class PartialGen
{
public:
    using Word = dsp24::Word;

    void setRange (int value) noexcept;
    Word tick (Word in) const noexcept;

private:
    Word x0 = 64 << 16; // Range v/128, 127 -> 0x7fffff
};

// ---- RndPulsGen (35) -------------------------------------------------------------------
// Galois LFSR clocked when a phase accumulator passes +1.0; 64 units while the MSB of the
// LFSR value before the tick's step is 0.
class RndPulsGen
{
public:
    using Word = dsp24::Word;
    static constexpr uint32_t defaultSeed = 0xCF36D7;

    void setDensity (int value) noexcept;
    void reset (uint32_t seed = defaultSeed) noexcept { lfsr = seed & 0xffffff; acc = 0; }
    Word tick() noexcept;

private:
    int density = 0;
    uint32_t lfsr = defaultSeed;
    Word acc = 0;
};
} // namespace syd
