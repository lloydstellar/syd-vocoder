// Nord modules used by some presets. Tables: kModAmount (the level curve in whole
// steps) and the pitch tables of synth_tables.inc.
#include "core/candidate_modules.h"

#include "core/osc_kernels.h"

namespace syd
{
using namespace osck;

// ---- OscSlvE ---------------------------------------------------------------------------
void OscSlvE::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::detune: detune = v; break;
        case Param::fine: fine = v; break;
        case Param::fma: fmaAmt = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscSlvE::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::detune:
        case Param::fine: x0 = w; break;
        case Param::fma: y0 = w; break;
        default: break;
    }
}

OscSlvE::Word OscSlvE::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::detune:
        case Param::fine: return detuneWord (detune, fine);
        case Param::fma: return modAmountWord (fmaAmt);
        case Param::mute: return mute;
    }
    return 0;
}

void OscSlvE::update() noexcept
{
    x0 = detuneWord (detune, fine); // as OscSlvC
    y0 = modAmountWord (fmaAmt);
}

OscSlvE::Word OscSlvE::processSample (Word mst, Word fma) noexcept
{
    const Word inc = lim (shl56 (mul (x0, mst), 6) + mul (fma, y0));
    const Word t = lim (triOf (y1));                                  // phase before the step
    y1 = a1 (acc (y1) + acc (inc)); // wraps
    const Word out = lim (mul (ampUnconnected, lim (sinePoly (t))));
    return mute ? 0 : out;
}

// ---- 4-1Switch -------------------------------------------------------------------------
void Switch4::setLevel (int v) noexcept
{
    level = clamp127 (v);
    levelW = word();
}

Switch4::Word Switch4::word() const noexcept { return modAmountWord (level); }

// ---- LevAdd, 1-4Switch -------------------------------------------------------------------
void LevAdd::setParams (int o, int u) noexcept
{
    offset = clamp127 (o);
    unipolar = u != 0;
    offsetW = word();
}

LevAdd::Word LevAdd::word() const noexcept
{
    if (offset >= 127)
        return 0x200000;
    return unipolar ? offset << 14 : (offset << 15) - 0x200000;
}

void Switch14::setLevel (int v) noexcept
{
    level = clamp127 (v);
    levelW = word();
}

Switch14::Word Switch14::word() const noexcept { return modAmountWord (level); }

// ---- FormantOsc ------------------------------------------------------------------------
void FormantOsc::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::kbt: kbt = v != 0; break;
        case Param::mute: mute = v != 0; break;
        case Param::timbre: timbre = v; break;
        case Param::pma1: pma1 = v; break;
        case Param::pma2: pma2 = v; break;
    }
    update();
}

void FormantOsc::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::coarse:
        case Param::fine: cX3 = w; break;
        case Param::pma1: cX1 = w; break;
        case Param::pma2: cY0 = w; break;
        case Param::timbre: cY1 = w; break;
        default: break;
    }
}

FormantOsc::Word FormantOsc::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
        case Param::kbt: return kbt ? 0x400000 : 0;
        case Param::mute: return mute;
        case Param::timbre: return timbre << 15; // 127 (a random word on the Nord) is refused by the converter
        case Param::pma1: return modAmountWord (pma1);
        case Param::pma2: return modAmountWord (pma2);
    }
    return 0;
}

void FormantOsc::update() noexcept
{
    cX0 = word (Param::kbt);
    cX1 = word (Param::pma1);
    cY0 = word (Param::pma2);
    cX3 = word (Param::coarse);
    cY1 = word (Param::timbre);
}

void FormantOsc::reset (Word ph) noexcept
{
    phase = dsp24::sext24 (ph);
    state = 0;
    lfsr = dsp24::sext24 (0xef36d7); // the initial LFSR word
    seed = 0x001e1f; // rewritten at every control tick
    freq = 0;
}

void FormantOsc::controlTick (Word note, Word pitch1, Word pitch2, Word timbreIn) noexcept
{
    const Acc a = mul (cX0, note) * 2 + mul (cX1, pitch1) + mul (cY0, pitch2);
    const Word e = pitchExp (a);
    Acc b = acc (timbreIn) + acc (cY1);
    const Acc b1 = (b >> 24) & 0xffffff;
    b = (b - b1 * (Acc { 1 } << 24)) + (b1 & 0xff8000) * (Acc { 1 } << 24); // mask b1 only
    seed = lim (b + acc (1));
    freq = lim (shl56 (mul (cX3, e), 7));
}

FormantOsc::Word FormantOsc::processSample() noexcept
{
    const Acc a8 = acc (freq) >> 3;
    const Word x = lim (a8);
    Acc b = shl56 (-mul (x, x), 5);
    b = shl56 (b + acc (x), 5) + acc (0x5eb852);
    if (a8 >= acc (0x020000))
        b = acc (0x7eb852);
    const Word c = lim (b);
    Word w = lfsr, s = state, ph = phase, total = 0, out = 0;
    for (int k = 0; k < 4; ++k)
    {
        Acc a = acc (w) + mul (s, c) - mul (w, c);
        const Acc q = acc (ph) + acc (x);
        const bool wrap = dsp24::accOverflows (q); // extension in use after the add
        ph = a1 (q);
        uint32_t u = static_cast<uint32_t> (wrap ? seed : w) & 0xffffffu;
        if (wrap)
            a = 0;
        const bool carry = (u >> 23) != 0;
        u = (u << 1) & 0xffffffu;
        if (carry)
            u ^= 0x872b41u;
        w = dsp24::sext24 (static_cast<int64_t> (u));
        s = lim (a);
        if (k == 0)
            total = lim (acc (s) >> 2);
        else if (k < 3)
            total = lim (acc (total) + (acc (s) >> 2));
        else
            out = mute ? 0 : lim (acc (total) + (acc (s) >> 2));
    }
    lfsr = w;
    state = s;
    phase = ph;
    return out;
}
} // namespace syd
