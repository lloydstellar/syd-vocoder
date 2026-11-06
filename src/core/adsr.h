// ADSR-Env: the Nord Modular G1 envelope module (type 20) in 24-bit fixed point, tested
// tick for tick against tests/vectors/adsr (tests/synth_tests.cpp), plus its audio-rate
// VCA.
//
// ModEnv: the Mod-Env module (type 23) with its mod inputs unconnected. Same
// gate/retrig code, output stage and VCA
// as the ADSR, but its own level laws (linear attack L + inc, decay and release with
// the coefficient's low bit dropped, sustain v/128): not equal to any ADSR shape.
//
// Rates: tick() is one 24 kHz control tick. vca() is the module's 96 kHz audio part.
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

namespace syd
{
class Adsr
{
public:
    using Word = dsp24::Word;

    enum class Shape { log = 0, lin = 1, exp = 2 };

    static constexpr Word gateHigh = 0x200000;    // Keyboard Gate while a key is held (64 units)
    static constexpr Word ampUnpatched = 0x200000; // the amp input reads 0.25 when unpatched

    Adsr() noexcept { setParams (Shape::log, 0, 0, 64, 0, false); }

    // Raw Nord values 0..127 (clamped). Defaults of the module: Log, 0, 0, 64, 0, off.
    void setParams (Shape attackShape, int attack, int decay, int sustain, int release, bool invert) noexcept;

    // Level 0, attack record, previous gate and retrig 0 (state after loading a patch).
    void reset() noexcept;

    // One 24 kHz tick. gate > 0 = key held; retrig: rising edge restarts the attack;
    // amp: amplitude input. Returns the env output word (0.25 at full level and amp 0.25).
    Word tick (Word gate, Word retrig = 0, Word amp = ampUnpatched) noexcept;

    // Audio-rate VCA of the module: out = in * env * 4, saturated (a fractional multiply
    // shifted left by 2).
    static Word vca (Word in, Word env) noexcept
    {
        return dsp24::accToWord (dsp24::asl (dsp24::mpy (in, env), 2));
    }

    Word level() const noexcept { return levelWord; }
    int segment() const noexcept { return seg; } // 0 attack, 1 decay/sustain, 2 release

private:
    struct Record
    {
        Word s0 = 0, s1 = 0, s2 = 0;
    };

    Record records[3] {}; // attack, decay, release
    Word gain = 0x200000, offset = 0;
    Word levelWord = 0;
    int seg = 0;
    Word prevRetrig = 0;
    Word prevGate = 0;
};

class ModEnv
{
public:
    using Word = dsp24::Word;

    ModEnv() noexcept { setParams (0, 77, 0, 0, false); }

    // Raw Nord values 0..127 (clamped). The four time/sustain mod inputs are unconnected,
    // so their MA knobs have no effect and are not parameters here.
    void setParams (int attack, int decay, int sustain, int release, bool invert) noexcept;

    // Level 0, previous gate and retrig 0, current record = release (state after a patch load).
    void reset() noexcept;

    // One 24 kHz tick, as Adsr::tick. The VCA is Adsr::vca (the same audio block).
    Word tick (Word gate, Word retrig = 0, Word amp = Adsr::ampUnpatched) noexcept;

    Word level() const noexcept { return levelWord; }

private:
    Word coef[3] {}; // attack: linear increment; decay, release: coefficient k
    Word sus = 0;    // S = 4 * (v << 14), 127 -> 0x7fffff
    Word gain = 0x200000, offset = 0;
    Word levelWord = 0;
    int seg = 2;
    Word prevRetrig = 0;
    Word prevGate = 0;
};
} // namespace syd
