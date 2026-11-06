// Control-rate modules: LfoA, LfoC, LfoSlave, PortamentoA, PortamentoB, AdEnv, Constant,
// ControlMixer, ClkDiv, PartialGen, RndPulsGen and their shared waveform and edge helpers.
// The lookup tables are in synth_tables.inc and carrier_tables.inc.
#include "core/control_modules.h"

#include "core/carrier_tables.h"
#include "core/osc_kernels.h"
#include "core/synth_tables.h"

#include <initializer_list>

namespace syd
{
namespace
{
using namespace osck;
namespace ct = carrier_tables;
namespace st = synth_tables;

constexpr int64_t kOne = int64_t { 1 } << 23; // 1.0 = 2^23
constexpr Word kMax24 = 0x7fffff;

constexpr Word wrap24 (int64_t x) noexcept { return dsp24::sext24 (x); }
constexpr int clampRange (int v, int hi) noexcept { return v < 0 ? 0 : (v > hi ? hi : v); }

// Rising edge through zero.
constexpr bool risingEdge (Word now, Word prev) noexcept
{
    return now > 0 && static_cast<int64_t> (now) * prev <= 0;
}

// 48-bit two's complement wrap of an accumulator value (a1:a0 of the glide states).
constexpr int64_t wrap48 (int64_t a) noexcept
{
    uint64_t u = static_cast<uint64_t> (a) & ((uint64_t { 1 } << 48) - 1);
    if (u & (uint64_t { 1 } << 47))
        u |= ~((uint64_t { 1 } << 48) - 1);
    return static_cast<int64_t> (u);
}

// Shared exponential lookup of LFOA/LFOC: the value after a shift left by 2,
// limited.
Word expLookup (int64_t a) noexcept
{
    constexpr int64_t hiLim = (int64_t { 1 } << 47) - 1, loLim = -(int64_t { 1 } << 47);
    a = a > hiLim ? hiLim : (a < loLim ? loLim : a);
    const int64_t hi = (a >> 24) >> 17;
    const int lo = static_cast<int> ((a >> 34) & 0x7f);
    return lim (mul (st::kExpSemitone[188 + hi], st::kExpFine[lo]));
}

Word lfoRateWord (int rate, int range) noexcept
{
    return range == 0 ? rate + 1 : (range == 1 ? ct::kLfoRateLo[rate] : ct::kLfoRateHi[rate]);
}

// Waveform section; p = phase + offset before wrapping. variantA: the
// LFOA/LFOSlvA layout; otherwise LFOC (offset already in p).
Word lfoWave (int kind, int64_t p, bool variantA) noexcept
{
    Acc b;
    switch (kind)
    {
        case LfoA::saw: b = acc (wrap24 (p)); break;
        case LfoA::invSaw: b = variantA ? -acc (wrap24 (p - kOne)) : -acc (wrap24 (p)); break;
        case LfoA::square:
            if (variantA)
                b = acc (wrap24 (p - kOne) > 0 ? -kMax24 : kMax24);
            else
                b = acc (wrap24 (p) < 0 ? -kMax24 : kMax24);
            break;
        default:
        {
            const Word s = variantA ? wrap24 (p + (int64_t { 1 } << 22)) : wrap24 (p);
            b = absAcc (s) * (Acc { 1 } << 25) - acc (kMax24); // 2|s| - 1
            if (kind == LfoA::sine)
                b = sinePoly (lim (b));
            break;
        }
    }
    return lim (b >> 2);
}
} // namespace

// ---- LfoA ------------------------------------------------------------------------------
void LfoA::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::rate: rate = v; break;
        case Param::range: range = clampRange (v, 2); break;
        case Param::waveform: wave = clampRange (v, 4); break;
        case Param::rateMod: rateMod = v; break;
        case Param::mono:
            if (v)
                ph = 0; // mono: phase 0
            break;
        case Param::kbt: kbt = v; break;
        case Param::phase: phaseKnob = v; break;
        case Param::mute: mute = v != 0; break;
    }
    words();
}

LfoA::Word LfoA::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::rate: return lfoRateWord (rate, range);
        case Param::rateMod: return ct::kModAmount[rateMod];
        case Param::kbt: return kbt == 127 ? kMax24 : kbt << 16;
        case Param::phase: return static_cast<Word> ((int64_t { phaseKnob } << 17) - kOne);
        default: return 0;
    }
}

void LfoA::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::rate: rateWord = w; break;
        case Param::rateMod: rateModWord = w; break;
        case Param::kbt: kbtWord = w; break;
        case Param::phase: phaseWord = w; break;
        default: break;
    }
}

void LfoA::words() noexcept
{
    for (const Param p : { Param::rate, Param::rateMod, Param::kbt, Param::phase })
        setWord (p, word (p));
}

void LfoA::reset (Word phase) noexcept
{
    ph = dsp24::sext24 (phase);
    prevReset = 0;
    slvWord = 0;
}

LfoA::Word LfoA::tick (Word rateIn, Word note, Word resetIn) noexcept
{
    int64_t a = mul (kbtWord, note) * 2;
    a = (a + mul (rateModWord, rateIn)) * 4;
    const Word e = expLookup (a);
    const Acc b = mul (rateWord, e);
    slvWord = lim (b * 2048);
    const Word inc = lim (b * 128);
    if (risingEdge (resetIn, prevReset))
        ph = 0;
    else
        ph = wrap24 (int64_t { ph } + inc);
    prevReset = resetIn;
    return mute ? 0 : lfoWave (wave, ph + int64_t { phaseWord }, true);
}

// ---- LfoC ------------------------------------------------------------------------------
void LfoC::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::rate: rate = v; break;
        case Param::range: range = clampRange (v, 2); break;
        case Param::waveform: wave = clampRange (v, 4); break;
        case Param::rateMod: rateMod = v; break;
        case Param::mono:
            if (v)
                ph = 0;
            break;
        case Param::mute: mute = v != 0; break;
    }
    words();
}

LfoC::Word LfoC::word (Param p) const noexcept
{
    if (p == Param::rate)
        return lfoRateWord (rate, range);
    if (p == Param::rateMod)
        return ct::kModAmount[rateMod];
    return 0;
}

void LfoC::setWord (Param p, Word w) noexcept
{
    if (p == Param::rate)
        rateWord = w;
    else if (p == Param::rateMod)
        rateModWord = w;
}

void LfoC::words() noexcept
{
    rateWord = word (Param::rate);
    rateModWord = word (Param::rateMod);
}

void LfoC::reset (Word phase) noexcept
{
    ph = dsp24::sext24 (phase);
    slvWord = 0;
}

LfoC::Word LfoC::tick (Word rateIn) noexcept
{
    const int64_t a = mul (rateModWord, rateIn) * 4;
    const Acc b = mul (rateWord, expLookup (a));
    slvWord = lim (b * 2048);
    ph = wrap24 (int64_t { ph } + lim (b * 128));
    const int64_t off = (wave == LfoA::sine || wave == LfoA::triangle) ? -(int64_t { 1 } << 22) : 0;
    return mute ? 0 : lfoWave (wave, ph - off, false);
}

// ---- LfoSlave --------------------------------------------------------------------------
void LfoSlave::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::rate: rate = v; break;
        case Param::phase: phaseKnob = v; break;
        case Param::waveform: wave = clampRange (v, 4); break;
        case Param::mono: break; // only selects the start phase written at a patch load (see reset)
        case Param::mute: mute = v != 0; break;
    }
    words();
}

LfoSlave::Word LfoSlave::word (Param p) const noexcept
{
    if (p == Param::rate)
        return ct::kDetune[rate];
    if (p == Param::phase)
        return phaseKnob == 127 ? kMax24 : static_cast<Word> ((int64_t { phaseKnob } << 17) - kOne);
    return 0;
}

void LfoSlave::setWord (Param p, Word w) noexcept
{
    if (p == Param::rate)
        rateWord = w;
    else if (p == Param::phase)
        phaseWord = w;
}

void LfoSlave::words() noexcept
{
    rateWord = word (Param::rate);
    phaseWord = word (Param::phase);
}

void LfoSlave::reset (Word phase) noexcept
{
    ph = kind == Kind::A ? int64_t { dsp24::sext24 (phase) } : acc (dsp24::sext24 (phase));
    prevReset = 0;
}

LfoSlave::Word LfoSlave::tick (Word mst, Word resetIn) noexcept
{
    const Acc b = mul (mst, rateWord) * 4;
    if (kind == Kind::A)
    {
        if (risingEdge (resetIn, prevReset))
            ph = 0;
        else
            ph = wrap24 (ph + lim (b));
        prevReset = resetIn;
        return mute ? 0 : lfoWave (wave, ph + int64_t { phaseWord }, true);
    }
    const int64_t old = ph;
    ph = wrap48 (ph + b);
    switch (kind)
    {
        case Kind::B: return lim (acc (ph >> 24) >> 2);
        case Kind::C: return lim (sinePoly (lim (absAcc (old) * 2 - (kOne << 24))) >> 2);
        default: return lim ((absAcc (old) - (int64_t { 1 } << 46)) >> 1);
    }
}

// ---- Portamento ------------------------------------------------------------------------
void PortamentoA::setTime (int v) noexcept
{
    time = clamp127 (v);
    k = st::kEnvDecayCoef[time];
}

PortamentoA::Word PortamentoA::word() const noexcept { return st::kEnvDecayCoef[time]; }

PortamentoA::Word PortamentoA::tick (Word in, Word on) noexcept
{
    const Word tgt = prevIn;
    prevIn = in;
    int64_t a = acc (tgt) - mul (tgt, k);
    const int64_t hi = state >> 24, lo = state & 0xffffff;
    int64_t b = ((k * lo) * 2) >> 24;
    b += mul (k, hi);
    a += b;
    if (on <= 0)
        a = acc (tgt);
    state = wrap48 (a);
    return lim (a);
}

void PortamentoB::setTime (int v) noexcept
{
    time = clamp127 (v);
    k = st::kEnvDecayCoef[time];
}

PortamentoB::Word PortamentoB::word() const noexcept { return st::kEnvDecayCoef[time]; }

PortamentoB::Word PortamentoB::tick (Word in, Word jmp) noexcept
{
    int64_t a = acc (in) - mul (in, k);
    const int64_t hi = state >> 24, lo = state & 0xffffff;
    a += (((k * lo) * 2) >> 24) + mul (k, hi);
    if (risingEdge (j1, j2))
        a = acc (in);
    j2 = j1;
    j1 = jmp;
    state = wrap48 (a);
    return lim (a);
}

// ---- AdEnv -----------------------------------------------------------------------------
void AdEnv::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::attack: attack = v; break;
        case Param::decay: decay = v; break;
        case Param::gate: gate = v != 0; break;
    }
}

AdEnv::Word AdEnv::tick (Word trig, Word amp) noexcept
{
    int s = seg;
    if (prev <= 0)
        s = 0;
    if (trig <= 0)
        s = gate ? 1 : seg;
    prev = trig;
    Word s0, s1, s2;
    if (s == 0)
    {
        s0 = st::kEnvAttackLin[attack];
        s1 = kMax24;
        s2 = kMax24;
    }
    else
    {
        const Word k = st::kEnvDecayCoef[decay];
        s0 = 0;
        s1 = static_cast<Word> (kOne - k);
        s2 = k;
    }
    const Acc a = mul (s0, s1) + mul (s2, level);
    if (dsp24::accOverflows (a))
        ++s; // attack -> decay (decay never leaves the range)
    level = lim (a);
    seg = s;
    const Word x1 = lim (mul (level, 0x200000));
    return lim (mul (x1, amp) * 4);
}

// ---- ControlMixer ----------------------------------------------------------------------
void ControlMixer::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::inv1: inv1 = v != 0; break;
        case Param::level1: level1 = v; break;
        case Param::inv2: inv2 = v != 0; break;
        case Param::level2: level2 = v; break;
        case Param::mode: mode = v != 0; break;
    }
}

ControlMixer::Word ControlMixer::levelWord (int v) const noexcept
{
    if (mode)
        return v == 127 ? kMax24 : v << 16;
    return ct::kModAmount[v];
}

ControlMixer::Word ControlMixer::tick (Word in1, Word in2) const noexcept
{
    Acc b = mul (in2, levelWord (level2)) * (inv2 ? -1 : 1);
    b += mul (in1, levelWord (level1)) * (inv1 ? -1 : 1);
    return lim (b);
}

// ---- ClkDiv ----------------------------------------------------------------------------
void ClkDiv::setDivider (int value) noexcept { v = clamp127 (value); }

ClkDiv::Word ClkDiv::tick (Word clk, Word resetIn) noexcept
{
    const int s = clk <= 0 ? -1 : 1;
    if (s != prevSign)
        ++cnt;
    prevSign = s;
    if (risingEdge (resetIn, prevReset))
        cnt = 2 * v + 1;
    prevReset = resetIn;
    if (cnt >= 2 * v + 2)
        cnt = 0;
    return cnt < v + 1 ? 0x200000 : 0;
}

// ---- PartialGen ----------------------------------------------------------------------
void PartialGen::setRange (int value) noexcept { x0 = linWord (value); }

PartialGen::Word PartialGen::tick (Word in) const noexcept
{
    Acc a = mul (in, x0);
    if (a < 0)
        a = -a;
    a += acc (0x4000);
    int64_t idx = ((a >> 24) & 0xffffff) >> 15;
    if (idx > 31)
        idx = 31;
    const Word out = ct::kPartialInterval[idx];
    return in < 0 ? -out : out;
}

// ---- RndPulsGen ------------------------------------------------------------------------
void RndPulsGen::setDensity (int value) noexcept { density = clamp127 (value); }

RndPulsGen::Word RndPulsGen::tick() noexcept
{
    uint32_t next = (lfsr << 1) & 0xffffff;
    if (lfsr & 0x800000)
        next ^= 0xD71D87;
    const int64_t s = int64_t { acc } + (st::kCoarseFreq[density] >> 6);
    // The sign test after the shift still sees the old sign: the output follows the MSB of the
    // LFSR value before this tick's step.
    const Word out = (lfsr & 0x800000) ? 0 : 0x200000;
    if (s >= kOne)
        lfsr = next;
    acc = wrap24 (s);
    return out;
}
} // namespace syd
