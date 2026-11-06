// Shared oscillator kernels: saw and pulse steps, the division steps and the triangle
// fold of OscA and OscB.
#include "core/osc_kernels.h"

namespace syd::osck
{
namespace
{
constexpr uint64_t mask56 = (uint64_t { 1 } << 56) - 1;
constexpr uint64_t mask24 = 0xffffff;

// 6-bit quotient |dist| / |inc| with the sign of dist.
Acc ramp (Acc dist, Word inc) noexcept
{
    const Acc q = OscA::div7 (absAcc (dist), inc);
    return dist < 0 ? -q : q;
}

// Keep the value with the smaller magnitude.
constexpr Acc minMag (Acc v, Acc a) noexcept { return absAcc (v) > absAcc (a) ? a : v; }
} // namespace

Acc divN (Acc num, Word den, int steps, int c0) noexcept
{
    uint64_t v = static_cast<uint64_t> (num) & mask56;
    uint64_t c = static_cast<uint64_t> (c0);
    const bool denNegative = den < 0;
    for (int i = 0; i < steps; ++i)
    {
        const bool msbOld = ((v >> 55) & 1) != 0;
        const bool flip = msbOld != denNegative;
        v = ((v << 1) | c) & mask56;
        int64_t hi = static_cast<int64_t> (v >> 24);
        hi = flip ? hi + den : hi - den;
        v = (((static_cast<uint64_t> (hi) & 0xffffffffu) << 24) | (v & mask24)) & mask56;
        c = ((v >> 55) & 1) ? 0 : 1;
    }
    return s56 (static_cast<Acc> (v));
}

Acc sawStep (Word& s, Word inc, bool sync, Word reset, bool useInc56, Acc inc56) noexcept
{
    const Acc end = inc > 0 ? acc (one) : -acc (one);
    const Acc accInc = acc (inc);
    const Acc p = sync ? acc (reset) : acc (s) + (useInc56 ? inc56 : accInc);
    const Word xend = lim (end);
    const Acc b = end - p;
    const Acc c = acc (a1 (p));
    if (absAcc (b) > absAcc (accInc)) // far from the wrap at c
    {
        const Acc l = c + accInc;
        const Acc b2 = b - accInc;
        s = a1 (l);
        if (absAcc (b2) < absAcc (accInc)) // wrap between l and the next c
            return minMag (ramp (b2, inc), acc (a1 (l))) + c;
        return acc (a1 (l)) + c;
    }
    const Acc d = ramp (b, inc); // wrap at c
    const Acc vc = minMag (d, c);
    const Acc l = c + accInc;
    const Acc vl = minMag (acc (lim (d)) - acc (xend), acc (a1 (l)));
    s = a1 (l);
    return vl + vc;
}

Acc pulseStep (Word& s, Word inc, Word pw, Word amp, bool sync, Word reset) noexcept
{
    const Acc accPw = acc (pw);
    const Acc accInc = acc (inc);
    Acc target = acc (one);
    if (inc < 0)
    {
        target = -target;
        if (accPw < acc (s))
            target = accPw;
    }
    else if (inc > 0)
    {
        if (accPw > acc (s))
            target = accPw;
    }
    const Acc p = sync ? acc (reset) : acc (s) + accInc;
    const Acc b = target - p;
    const Acc c = acc (a1 (p));
    const Acc ampAcc = acc (amp);
    if (absAcc (b) > absAcc (accInc))
    {
        const Acc b2 = b - accInc;
        const Acc l = c + accInc;
        s = a1 (l);
        Acc v = l < accPw ? -ampAcc : ampAcc;
        if (absAcc (b2) < absAcc (accInc)) // edge between l and the next c
        {
            Acc q = OscA::div7 (absAcc (b2), inc);
            if (c < accPw)
                q = -q;
            v += acc (lim (q));
            return (v >> 1) + accPw;
        }
        return v + accPw;
    }
    Acc q = OscA::div7 (absAcc (b), inc); // edge at c
    if (c < accPw)
        q = -q;
    const Acc l = acc (a1 (c + accInc));
    Acc vl = l < accPw ? q - ampAcc : q + ampAcc;
    vl = acc (lim (vl)); // clamps to +-1
    vl += acc (lim (q));
    s = a1 (l);
    return (vl >> 1) + accPw;
}

Word triangleStep (Word& s, Word& y, Word h, bool sync) noexcept
{
    constexpr Word c = 0x100000; // constant 0.125
    Acc p = sync ? acc (0x400000) : acc (s) + acc (h);
    Acc sum = 0;
    for (int k = 0; k < 4; ++k)
    {
        if (k)
            p = acc (a1 (p)) + acc (h);
        const Word t = dsp24::sext24 (triOf (a1 (p)) >> 24); // no limiting
        sum += mul (t, c);
    }
    s = a1 (p);
    const Acc a = rnd (sum);
    const Acc b = rnd (sum) + acc (y);
    y = lim (a);
    return lim (b >> 2);
}
} // namespace syd::osck
