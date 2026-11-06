// Oscillators: OscB, OscC, MasterOsc, OscSlvC, OscSlvB, OscSlvFM, SpectralOsc and
// OscSineBank. The lookup tables are in synth_tables.inc and carrier_tables.inc.
#include "core/oscillators.h"

#include "core/osc_kernels.h"

namespace syd
{
using namespace osck;

// ---- OscB ------------------------------------------------------------------------------
OscB::OscB() noexcept { update(); }

void OscB::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::kbt: kbt = v; break;
        case Param::waveform: wave = v > 3 ? 3 : v; break;
        case Param::pma1: pma1 = v; break;
        case Param::pma2: pma2 = v; break;
        case Param::fma: fmaAmt = v; break;
        case Param::pwma: pwma = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscB::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::kbt: cX0 = w; break;
        case Param::pma1: cX1 = w; break;
        case Param::pma2: cY1 = w; break;
        case Param::pwma: cY2 = w; break;
        case Param::fma: aX0 = w; break;
        case Param::coarse:
        case Param::fine: cX4 = w; break;
        default: break;
    }
}

OscB::Word OscB::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::kbt: return linWord (kbt);
        case Param::pma1: return modAmountWord (pma1);
        case Param::pma2: return modAmountWord (pma2);
        case Param::pwma: return linWord (pwma);
        case Param::fma: return modAmountWord (fmaAmt);
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
        case Param::waveform: return wave;
        case Param::mute: return mute;
    }
    return 0;
}

void OscB::update() noexcept
{
    cX0 = linWord (kbt);
    cX1 = modAmountWord (pma1);
    cY1 = modAmountWord (pma2);
    cY2 = linWord (pwma);
    cX4 = coarseFineWord (coarse, fine);
    aX0 = modAmountWord (fmaAmt);
}

void OscB::reset (Word phase) noexcept
{
    y1 = dsp24::sext24 (phase);
    y2 = 0;
    freq = 0;
    pw = 0;
}

OscB::Word OscB::controlTick (Word note, Word pitch1, Word pitch2, Word pwm) noexcept
{
    Acc a = mul (cX0, note) * 2;
    a += mul (cX1, pitch1) + mul (cY1, pitch2);
    const Word e = pitchExp (a);
    const Word x1 = lim (shl56 (mul (cY2, pwm), 3));
    pw = lim (mul (pwLimit, x1));
    freq = lim (shl56 (mul (cX4, e), 7));
    return freq;
}

OscB::Word OscB::processSample (Word fma) noexcept
{
    const Acc b = (acc (freq) >> 1) + mul (aX0, fma);
    const Acc inc56 = b >> 1;
    Word out;
    switch (wave)
    {
        case sine:
        {
            const Word x0 = lim (shl56 (inc56, 1));
            y1 = a1 (acc (y1) + acc (x0));
            out = lim (sinePoly (lim (triOf (y1))) >> 2);
            break;
        }
        case triangle: out = triangleStep (y1, y2, lim (inc56 >> 1)); break;
        case saw: out = tailBox (sawStep (y1, lim (inc56)), y2, false); break;
        default: out = tailBox (pulseStep (y1, lim (inc56), pw), y2, true); break;
    }
    return mute ? 0 : out;
}

// ---- OscC ------------------------------------------------------------------------------
OscC::OscC() noexcept { update(); }

void OscC::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::kbt: kbt = v != 0; break;
        case Param::pma: pma = v; break;
        case Param::fma: fmaAmt = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscC::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::coarse:
        case Param::fine: x3 = w; break;
        case Param::pma: x0 = w; break;
        case Param::fma: x4 = w; break;
        default: break;
    }
}

OscC::Word OscC::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
        case Param::pma: return modAmountWord (pma);
        case Param::fma: return modAmountWord (fmaAmt);
        case Param::kbt: return kbt;
        case Param::mute: return mute;
    }
    return 0;
}

void OscC::update() noexcept
{
    x0 = modAmountWord (pma);
    x3 = coarseFineWord (coarse, fine);
    x4 = modAmountWord (fmaAmt);
}

void OscC::reset (Word phase) noexcept { y0 = dsp24::sext24 (phase); }

OscC::Word OscC::processSample (Word note, Word pitch, Word fma, Word am) noexcept
{
    const Acc a = acc (kbt ? note : 0) + mul (x0, pitch);
    const Word e = pitchExp (a);
    const Word t = lim (triOf (y0)); // sine of the phase before the update
    Acc b = shl56 (mul (x3, e), 7);
    slvWord = lim (b);
    b += 2 * mul (fma, x4);
    b = (b >> 1) + acc (y0);
    y0 = a1 (b);
    const Word out = lim (mul (am, lim (sinePoly (t))));
    return mute ? 0 : out;
}

// ---- MasterOsc -------------------------------------------------------------------------
MasterOsc::MasterOsc() noexcept { update(); }

void MasterOsc::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::kbt: kbt = v != 0; break;
        case Param::pma1: pma1 = v; break;
        case Param::pma2: pma2 = v; break;
    }
    update();
}

void MasterOsc::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::pma1: x1 = w; break;
        case Param::pma2: y0 = w; break;
        case Param::kbt: x0 = w; break;
        case Param::coarse:
        case Param::fine: x2 = w; break;
    }
}

MasterOsc::Word MasterOsc::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::kbt: return kbt ? 0x400000 : 0;
        case Param::pma1: return modAmountWord (pma1);
        case Param::pma2: return modAmountWord (pma2);
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
    }
    return 0;
}

void MasterOsc::update() noexcept
{
    x0 = kbt ? 0x400000 : 0;
    x1 = modAmountWord (pma1);
    y0 = modAmountWord (pma2);
    x2 = coarseFineWord (coarse, fine);
}

MasterOsc::Word MasterOsc::controlTick (Word note, Word pitch1, Word pitch2) noexcept
{
    Acc a = mul (x0, note) * 2;
    a += mul (x1, pitch1) + mul (y0, pitch2);
    out = lim (shl56 (mul (x2, pitchExp (a)), 7));
    return out;
}

// ---- OscSlvC ---------------------------------------------------------------------------
OscSlvC::OscSlvC() noexcept { update(); }

void OscSlvC::setParam (Param p, int v) noexcept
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

void OscSlvC::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::detune:
        case Param::fine: x0 = w; break;
        case Param::fma: y0 = w; break;
        default: break;
    }
}

OscSlvC::Word OscSlvC::word (Param p) const noexcept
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

void OscSlvC::update() noexcept
{
    x0 = detuneWord (detune, fine);
    y0 = modAmountWord (fmaAmt);
}

void OscSlvC::reset (Word phase) noexcept
{
    y1 = dsp24::sext24 (phase);
    y2 = 0;
}

OscSlvC::Word OscSlvC::processSample (Word mst, Word fma) noexcept
{
    Acc b = shl56 (mul (x0, mst), 6) + mul (fma, y0);
    b = b >> 1;
    const Acc pair = sawStep (y1, lim (b), false, 0, true, b); // adds the 56-bit b
    const Acc q = pair >> 4;
    const Word out = lim (acc (y2) + q);
    y2 = lim (q);
    return mute ? 0 : out;
}

// ---- OscSlvB ---------------------------------------------------------------------------
OscSlvB::OscSlvB() noexcept { update(); }

void OscSlvB::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::detune: detune = v; break;
        case Param::fine: fine = v; break;
        case Param::pw: pwKnob = v; break;
        case Param::pwma: pwma = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscSlvB::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::pw: y1 = w; break;
        case Param::pwma: y0 = w; break;
        case Param::detune:
        case Param::fine: x0 = w; break;
        default: break;
    }
}

OscSlvB::Word OscSlvB::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::detune:
        case Param::fine: return detuneWord (detune, fine);
        case Param::pw: return pwWord (pwKnob);
        case Param::pwma: return linWord (pwma);
        case Param::mute: return mute;
    }
    return 0;
}

void OscSlvB::update() noexcept
{
    x0 = detuneWord (detune, fine);
    y1 = pwWord (pwKnob);
    y0 = linWord (pwma);
}

void OscSlvB::reset (Word phase) noexcept
{
    y3 = dsp24::sext24 (phase);
    y4 = 0;
}

OscSlvB::Word OscSlvB::processSample (Word mst, Word pwm) noexcept
{
    const Acc b = mul (x0, mst);
    const Acc a = shl56 (acc (y1) + mul (pwm, y0), 3);
    const Word inc = lim (shl56 (b, 5));
    const Word pwThr = lim (rnd (mul (lim (a), pwLimit)));
    const Acc q = pulseStep (y3, inc, pwThr) >> 3;
    const Word out = lim (acc (y4) + q);
    y4 = lim (q);
    return mute ? 0 : out;
}

// ---- OscSlvFM --------------------------------------------------------------------------
OscSlvFM::OscSlvFM() noexcept { update(); }

void OscSlvFM::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::detune: detune = v; break;
        case Param::fine: fine = v; break;
        case Param::oct3: oct3 = v != 0; break;
        case Param::fmb: fmbAmt = v; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void OscSlvFM::update() noexcept
{
    int64_t d = 4 * int64_t { detuneWord (detune, fine) };
    if (oct3)
        d >>= 3;
    x0 = static_cast<Word> (-(d < 0x800000 ? d : 0x800000));
    y0 = modAmountWord (fmbAmt);
}

void OscSlvFM::reset (Word phase) noexcept
{
    y1 = 0;
    y2 = dsp24::sext24 (phase);
    x1 = 0;
}

OscSlvFM::Word OscSlvFM::processSample (Word mst, Word fmb, Word sync) noexcept
{
    constexpr Word c1 = 0x32401A, c3 = 0xEB7535 - 0x1000000, c5 = 0x024AAA; // OscA's / 4
    const Acc a = mul (y0, fmb);
    Acc b = -mul (x0, mst);
    const Word y1Old = y1;
    y1 = lim (a);
    b = s56 (a - acc (y1Old) + b);
    const Word inc = lim (shl56 (b, 4));
    const Word oldSync = x1;
    x1 = sync;
    const Word t = lim (triOf (y2));
    Acc ph = acc (y2) + acc (inc);
    if (syncTrigger (oldSync, sync))
        ph = acc (0x400000);
    y2 = a1 (ph);
    const Word t2 = lim (mul (t, t));
    Acc bb = mul (t, c1);
    const Word t3 = lim (mul (t2, t));
    const Word t5 = lim (mul (t2, t3));
    bb = rnd (bb + mul (t3, c3) + mul (t5, c5));
    return mute ? 0 : lim (bb);
}

// ---- SpectralOsc -----------------------------------------------------------------------
SpectralOsc::SpectralOsc() noexcept { update(); }

void SpectralOsc::setParam (Param p, int v) noexcept
{
    v = clamp127 (v);
    switch (p)
    {
        case Param::coarse: coarse = v; break;
        case Param::fine: fine = v; break;
        case Param::shape: shape = v; break;
        case Param::partials: partials = v != 0; break;
        case Param::pma1: pma1 = v; break;
        case Param::pma2: pma2 = v; break;
        case Param::fma: fmaAmt = v; break;
        case Param::shapeMa: shapeMa = v; break;
        case Param::kbt: kbt = v != 0; break;
        case Param::mute: mute = v != 0; break;
    }
    update();
}

void SpectralOsc::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::pma1: cY0 = w; break;
        case Param::pma2: cY1 = w; break;
        case Param::fma: aX0 = w; break;
        case Param::coarse:
        case Param::fine: cX2 = w; break;
        case Param::shape: cY3 = w; break;
        case Param::shapeMa: cY2 = w; break;
        default: break;
    }
}

SpectralOsc::Word SpectralOsc::word (Param p) const noexcept
{
    switch (p)
    {
        case Param::coarse:
        case Param::fine: return coarseFineWord (coarse, fine);
        case Param::shape: return shape == 127 ? 0x200000 : shape << 14;
        case Param::pma1: return modAmountWord (pma1);
        case Param::pma2: return modAmountWord (pma2);
        case Param::fma: return modAmountWord (fmaAmt);
        case Param::shapeMa: return linWord (shapeMa);
        case Param::partials: return partials;
        case Param::kbt: return kbt;
        case Param::mute: return mute;
    }
    return 0;
}

void SpectralOsc::update() noexcept
{
    cX0 = kbt ? -0x800000 : 0; // 0x800000, used negated (= +1.0)
    cY0 = modAmountWord (pma1);
    cY1 = modAmountWord (pma2);
    cY2 = linWord (shapeMa);
    cY3 = shape == 127 ? 0x200000 : shape << 14;
    cX2 = coarseFineWord (coarse, fine);
    aX0 = modAmountWord (fmaAmt);
    aX1 = partials ? 0x400000 : 0;
}

void SpectralOsc::reset (Word phase) noexcept
{
    y0 = dsp24::sext24 (phase);
    y4 = 0;
    freq = 0;
}

SpectralOsc::Word SpectralOsc::controlTick (Word note, Word pitch1, Word pitch2, Word shapeMod) noexcept
{
    Acc a = -mul (cX0, note) + mul (cY0, pitch1) + mul (cY1, pitch2);
    const Word e = pitchExp (a);
    a = acc (cY3) + mul (cY2, shapeMod);
    if (a < 0)
        a = 0;
    a = shl56 (a, 2);
    const Word x1 = lim (a);
    Acc b = shl56 (mul (cX2, e), 7);
    freq = lim (b);
    b = shl56 (shl56 (b, 1), 1);
    a = acc (one) - b;
    if (a < 0)
        a = 0;
    y4 = lim (mul (x1, lim (a)));
    return freq;
}

SpectralOsc::Word SpectralOsc::processSample (Word fma) noexcept
{
    Acc a = mul (aX0, fma);
    Acc b = (acc (freq) >> 1) + a;
    const Word p0 = y0;
    b = b + acc (p0);
    a = acc (p0);
    if (! partials)
        a = shl56 (a, 1); // no change for Partials = 1
    y0 = a1 (b);
    a = a + acc (aX1);
    b = acc (p0);
    a = acc (a1 (a));
    b = absAcc (b);
    a = shl56 (absAcc (a), 1) - accMinusOne;
    b = shl56 (b, 1) - accMinusOne;
    const Word t2 = lim (a);
    const Word t1 = lim (b);
    const AccPair s = twoSines (t2, t1, sineHalfC5, sineHalfC3, sineHalfC1);
    const Word x0 = lim (shl56 (s.a, 1));
    const Word sh = y4;
    a = acc (0x400000) - mul (sh, x0);
    const Word yb = lim (s.b);
    b = mul (sh, sh);
    a = s56 (2 * a + b);
    b = acc (yb);
    a = a >> 2;
    b = b >> 3;
    const Word den = lim (a);
    const bool neg = b < 0;
    if (neg)
        b = -b;
    b = divN (b, den, 12, 0);
    if (neg)
        b = s56 (-b);
    b = shl56 (b, 36);
    if (mute)
        b = 0;
    return a1 (b);
}

// ---- OscSineBank -----------------------------------------------------------------------
OscSineBank::OscSineBank() noexcept
{
    for (int k = 0; k < partials; ++k)
        update (k);
}

void OscSineBank::setParam (Param p, int k, int v) noexcept
{
    if (k < 0 || k >= partials)
        return;
    v = clamp127 (v);
    switch (p)
    {
        case Param::detune: detune[k] = v; break;
        case Param::fine: fine[k] = v; break;
        case Param::level: level[k] = v; break;
        case Param::mute: mute[k] = v != 0; break;
    }
    update (k);
}

void OscSineBank::setWord (Param p, int k, Word w) noexcept
{
    if (k < 0 || k >= partials)
        return;
    if (p == Param::detune || p == Param::fine)
        ratio[k] = w;
    else if (p == Param::level)
        levelWord[k] = w;
}

OscSineBank::Word OscSineBank::word (Param p, int k) const noexcept
{
    if (k < 0 || k >= partials)
        return 0;
    switch (p)
    {
        case Param::detune:
        case Param::fine: return detuneWord (detune[k], fine[k]);
        case Param::level: return modAmountWord (level[k]);
        case Param::mute: return mute[k];
    }
    return 0;
}

void OscSineBank::update (int k) noexcept
{
    ratio[k] = detuneWord (detune[k], fine[k]);
    levelWord[k] = modAmountWord (level[k]);
}

void OscSineBank::reset (const Word (&phases)[partials]) noexcept
{
    for (int k = 0; k < partials; ++k)
        ph[k] = dsp24::sext24 (phases[k]);
    oldSync = 0;
}

OscSineBank::Word OscSineBank::processSample (Word mst, Word mixin, Word sync, const Word* am) noexcept
{
    Word tri[partials];
    for (int k = 0; k < partials; ++k)
        tri[k] = lim (triOf (ph[k])); // sines of the phases before the update
    for (int k = 0; k < partials; ++k)
        ph[k] = a1 (shl56 (mul (mst, ratio[k]), 6) + acc (ph[k]));
    if (syncTrigger (oldSync, sync))
        for (auto& p : ph)
            p = 0x400000;
    oldSync = sync;
    Word s[partials];
    for (int hi = 5; hi > 0; hi -= 2) // pairs (osc 6, 5), (4, 3), (2, 1)
    {
        const int lo = hi - 1;
        const AccPair r = twoSines (tri[hi], tri[lo], sineHalfC5, sineHalfC3, sineHalfC1);
        s[hi] = lim (mul (am ? am[hi] : ampUnconnected, lim (r.a)));
        s[lo] = lim (mul (am ? am[lo] : ampUnconnected, lim (r.b)));
    }
    Acc a = acc (mixin) >> 1;
    for (int k = partials - 1; k >= 0; --k)
        if (! mute[k])
            a += mul (levelWord[k], s[k]);
    return lim (shl56 (a, 1));
}
} // namespace syd
