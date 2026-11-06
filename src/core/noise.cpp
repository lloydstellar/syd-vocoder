// Noise. The Color coefficient comes from the lookup table kNoiseColor
// (carrier_tables.inc).
#include "core/noise.h"

#include "core/carrier_tables.h"
#include "core/osc_kernels.h"

namespace syd
{
using namespace osck;

void Noise::setColor (int c) noexcept
{
    color = clamp127 (c);
    setColorWord (color);
}

void Noise::setColorWord (Word w) noexcept
{
    const int v = clamp127 (w);
    x1 = carrier_tables::kNoiseColor[127 - v];
    x2 = (0x7FFFFF - x1) >> 2;
    x3 = (v * v * v) << 2;
}

void Noise::reset (uint32_t seed) noexcept
{
    lfsr = seed & 0xffffff;
    y1 = 0;
}

Noise::Word Noise::processSample() noexcept
{
    uint32_t s = lfsr;
    const bool carry = (s >> 23) & 1;
    s = (s << 1) & 0xffffff;
    if (carry)
        s ^= lfsrMask;
    lfsr = s;
    const Acc b = mul (x1, y1) + mul (x2, dsp24::sext24 (s));
    const Word x0 = lim (b);
    y1 = x0;
    const Acc a = shl56 (mul (x3, x0), 5);
    return lim (b + a);
}
} // namespace syd
