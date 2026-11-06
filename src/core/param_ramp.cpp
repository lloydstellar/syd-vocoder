// The parameter ramp queue (param_ramp.h).
#include "core/param_ramp.h"

namespace syd
{
void ParamRamp::clear() noexcept
{
    e = {};
    k = 0;
    nextSample = 0;
}

// Scan the entries from 24 down to 0. The same parameter: new target, the
// ramp continues. Else the lowest free entry. None free: entry 0 is written at its
// target and taken over.
ParamRamp::Flush ParamRamp::queue (int id, Word target, int shift) noexcept
{
    int freeAt = -1;
    for (int i = numEntries - 1; i >= 0; --i)
    {
        auto& en = e[static_cast<std::size_t> (i)];
        if (en.id == id)
        {
            en.target = target;
            return {};
        }
        if (en.id < 0)
            freeAt = i;
    }
    Flush f;
    if (freeAt < 0)
    {
        f = { e[0].id, e[0].target };
        freeAt = 0;
    }
    e[static_cast<std::size_t> (freeAt)] = { id, shift, target };
    return f;
}

bool ParamRamp::busy (int id) const noexcept
{
    for (const auto& en : e)
        if (en.id == id)
            return true;
    return false;
}

void ParamRamp::cancel (int id) noexcept
{
    for (auto& en : e)
        if (en.id == id)
            en.id = -1;
}

int ParamRamp::count() const noexcept
{
    int n = 0;
    for (const auto& en : e)
        n += en.id >= 0;
    return n;
}
} // namespace syd
