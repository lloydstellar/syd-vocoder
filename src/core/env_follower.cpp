// EnvFollower and Smooth. The coefficients come from the lookup tables in
// carrier_tables.inc.
#include "core/env_follower.h"

#include "core/carrier_tables.h"
#include "core/osc_kernels.h"

namespace syd
{
using namespace osck;
namespace ct = carrier_tables;

void EnvFollower::setParams (int attack, int release) noexcept
{
    setAttack (attack);
    setRelease (release);
}

void EnvFollower::setAttack (int attack) noexcept
{
    x0 = ct::kEnvFollowRelease[0]; // fixed 40 ms peak release
    attackValue = clamp127 (attack);
    x1 = ct::kEnvFollowAttack[attackValue];
}

void EnvFollower::setRelease (int release) noexcept
{
    x0 = ct::kEnvFollowRelease[0];
    releaseValue = clamp127 (release);
    x2 = ct::kEnvFollowRelease[releaseValue];
}

EnvFollower::Word EnvFollower::word (bool release) const noexcept
{
    return release ? ct::kEnvFollowRelease[releaseValue] : ct::kEnvFollowAttack[attackValue];
}

void EnvFollower::setWord (bool release, Word w) noexcept
{
    (release ? x2 : x1) = w;
}

EnvFollower::Word EnvFollower::processSample (Word in) noexcept
{
    // Peak stage: instant rise, fixed release.
    Acc a = acc (in < 0 ? -int64_t { in } : in) - acc (peak);
    const Word d = lim (a);
    a = a >= 0 ? acc (peak) + acc (d) : acc (peak) - mul (x0, d);
    peak = lim (a);
    // Attack/release one-pole toward the peak stage's accumulator.
    a = a - acc (env);
    const Word d2 = lim (a);
    const bool falling = a < 0;
    a = acc (env);
    a = falling ? a - mul (x2, d2) : a - mul (d2, x1);
    env = lim (a);
    return env;
}

void Smooth::setTime (int time) noexcept
{
    timeValue = clamp127 (time);
    k = ct::kSmoothCoef[timeValue];
}

Smooth::Word Smooth::word() const noexcept { return ct::kSmoothCoef[timeValue]; }

Smooth::Word Smooth::tick (Word in) noexcept
{
    state = lim (acc (state) - mul (state, k) + mul (in, k));
    return state;
}
} // namespace syd
