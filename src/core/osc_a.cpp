// OscA. The lookup tables are in synth_tables.inc and carrier_tables.inc; the waveform
// kernels are shared with the other oscillators (osc_kernels.h).
#include "core/osc_a.h"

#include "core/osc_kernels.h"
#include "core/synth_tables.h"

#include <cstdint>

namespace syd
{
namespace
{
constexpr uint64_t mask56 = (uint64_t { 1 } << 56) - 1;
constexpr uint64_t mask24 = 0xffffff;
constexpr int expSemitoneBase = 0xbc; // index 188 of the semitone table is semitone 0
} // namespace

using namespace osck;

void OscA::setParams (int coarseValue, int fineValue, int kbtValue) noexcept
{
    coarse = clamp127 (coarseValue);
    fine = clamp127 (fineValue);
    kbt = clamp127 (kbtValue);
    update();
}

void OscA::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::kbt: kbt = v; break;
        case Param::pw: pwKnob = v; break;
        case Param::waveform: wave = v > 3 ? 3 : v; break;
        case Param::pma1: pma1 = v; break;
        case Param::pma2: pma2 = v; break;
        case Param::fma: fmaAmt = v; break;
        case Param::pwma: pwma = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscA::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::kbt: x0 = w; break;
        case Param::pma1: x1 = w; break;
        case Param::pma2: y0 = w; break;
        case Param::pwma: y1 = w; break;
        case Param::pw: x3 = w; break;
        case Param::fma: x5 = w; break;
        case Param::coarse:
        case Param::fine: x4 = w; break;
        default: break;
    }
}

OscA::Word OscA::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::kbt: return linWord (kbt);
        case Param::pma1: return modAmountWord (pma1);
        case Param::pma2: return modAmountWord (pma2);
        case Param::pwma: return linWord (pwma);
        case Param::pw: return pwWord (pwKnob);
        case Param::fma: return modAmountWord (fmaAmt);
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
        case Param::waveform: return wave;
        case Param::mute: return mute;
    }
    return 0;
}

void OscA::update() noexcept
{
    x0 = linWord (kbt);
    x1 = modAmountWord (pma1);
    y0 = modAmountWord (pma2);
    y1 = linWord (pwma);
    x3 = pwWord (pwKnob);
    // Frequency factor: coarse * 2 fine * tune.
    x4 = coarseFineWord (coarse, fine);
    x5 = modAmountWord (fmaAmt);
}

void OscA::reset (Word phase) noexcept
{
    y2 = 0;
    y3 = dsp24::sext24 (phase);
    y4 = 0;
}

OscA::Word OscA::noteSignal (int key, int offset) noexcept
{
    return dsp24::sext24 ((int64_t { key } << 15) + offset - 0x200000);
}

Acc OscA::div7 (Acc num, Word den) noexcept
{
    // Seven-step non-restoring division of |b| by x0, as on the DSP56303.
    uint64_t v = static_cast<uint64_t> (num) & mask56;
    uint64_t carry = 0;
    const bool denNegative = ((static_cast<uint32_t> (den) >> 23) & 1) != 0;
    for (int i = 0; i < 7; ++i)
    {
        const bool msbOld = ((v >> 55) & 1) != 0;
        const bool flip = msbOld != denNegative;
        v = ((v << 1) | carry) & mask56;
        int64_t hi = static_cast<int64_t> (v >> 24);
        hi = flip ? hi + den : hi - den;
        v = (((static_cast<uint64_t> (hi) & 0xffffffffu) << 24) | (v & mask24)) & mask56;
        carry = ((v >> 55) & 1) ? 0 : 1;
    }
    uint64_t r = (v << 41) & mask56;
    if (r & (uint64_t { 1 } << 55))
        r |= ~mask56;
    return static_cast<Acc> (r);
}

Word OscA::pitchExp (Acc a) noexcept
{
    // Semitone and 1/128 semitone index from the limited sum.
    const Word w = lim (dsp24::wrap56 (a * 4));
    const int hi = w >> 17;
    const int lo = (w >> 10) & 127;
    return lim (mul (synth_tables::kExpSemitone[expSemitoneBase + hi], synth_tables::kExpFine[lo]));
}

OscA::Word OscA::processSample (Word note, Word pitch1, Word pitch2, Word pwm, Word sync, Word fma) noexcept
{
    Acc a = mul (x0, note) * 2;
    a += mul (x1, pitch1) + mul (pitch2, y0);
    const Word e = pitchExp (a);
    const Word pwv = lim (shl56 (mul (pwm, y1) + acc (x3), 3));
    const Word old = y2;
    y2 = sync;
    Acc b = shl56 (mul (x4, e), 7);
    slvWord = lim (b);
    b += 2 * mul (fma, x5);
    const Acc inc56 = b >> 2;
    const bool trig = syncTrigger (old, sync);
    Word out;
    switch (wave)
    {
        case sine:
        {
            const Word step = lim (shl56 (inc56, 1));
            y3 = a1 (trig ? acc (0x400000) : acc (y3) + acc (step));
            out = lim (sinePoly (lim (triOf (y3))) >> 2);
            break;
        }
        case triangle: out = triangleStep (y3, y4, lim (inc56 >> 1), trig); break;
        case saw: out = tailBox (sawStep (y3, lim (inc56), trig, 0), y4, false); break;
        default: // pulse
        {
            const Word pw = lim (rnd (mul (pwLimit, pwv)));
            out = tailBox (pulseStep (y3, lim (inc56), pw, one, trig, one), y4, true);
            break;
        }
    }
    return mute ? 0 : out; // mute clears the output
}
} // namespace syd
