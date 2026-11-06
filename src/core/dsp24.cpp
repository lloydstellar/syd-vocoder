#include "core/dsp24.h"

#include <cmath>

namespace syd::dsp24
{
Word toWord (double x) noexcept
{
    // Python's round() rounds half to even; std::nearbyint does the same in the
    // default floating-point rounding mode.
    const double r = std::nearbyint (x * q23);
    if (r < wordMin)
        return wordMin;
    if (r > wordMax)
        return wordMax;
    return static_cast<Word> (r);
}
} // namespace syd::dsp24
