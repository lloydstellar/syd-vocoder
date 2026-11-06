// Numeric tables used by the carrier-side modules (oscillators, noise, LFOs, envelope
// follower, Smooth; generated data in carrier_tables.inc). The pitch and envelope tables
// shared with the first carrier synth are in synth_tables.h.
#pragma once

#include <cstdint>

namespace syd::carrier_tables
{
#include "core/carrier_tables.inc"
} // namespace syd::carrier_tables
