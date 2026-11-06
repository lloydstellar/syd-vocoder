// ADSR-Env and Mod-Env. The lookup tables are in synth_tables.inc.
#include "core/adsr.h"

#include "core/synth_tables.h"

#include <algorithm>

namespace syd
{
namespace
{
using dsp24::Acc;
namespace t = synth_tables;

constexpr Acc mul (Acc x, Acc y) noexcept { return x * y * 2; }

// Rising edge through zero.
constexpr bool risingEdge (Adsr::Word now, Adsr::Word prev) noexcept
{
    return now > 0 && static_cast<Acc> (now) * prev <= 0;
}
} // namespace

void Adsr::setParams (Shape attackShape, int attack, int decay, int sustain, int release, bool invert) noexcept
{
    attack = std::clamp (attack, 0, 127);
    decay = std::clamp (decay, 0, 127);
    sustain = std::clamp (sustain, 0, 127);
    release = std::clamp (release, 0, 127);
    switch (attackShape)
    {
        case Shape::lin: records[0] = { t::kEnvAttackLin[attack] >> 1, 0, 0x7fffff }; break;
        case Shape::exp: records[0] = { t::kEnvAttackExpB[attack], 0x400000, t::kEnvAttackExpC[attack] }; break;
        case Shape::log:
        default: records[0] = { t::kEnvAttackLogT[attack], t::kEnvAttackLogK[attack], 0 }; break;
    }
    const Word sus = sustain == 127 ? 0x3fffff : sustain << 15;
    records[1] = { sus, t::kEnvDecayCoef[decay], 0 };
    records[2] = { 0, t::kEnvDecayCoef[release], 0 };
    gain = invert ? -0x200000 : 0x200000;
    offset = invert ? 0x200000 : 0;
}

void Adsr::reset() noexcept
{
    levelWord = 0;
    seg = 0;
    prevRetrig = 0;
    prevGate = 0;
}

Adsr::Word Adsr::tick (Word gate, Word retrig, Word amp) noexcept
{
    int s = seg;
    if (risingEdge (retrig, prevRetrig))
        s = 0;
    prevRetrig = retrig;
    if (prevGate <= 0)
        s = 0;
    prevGate = gate;
    if (gate <= 0)
        s = 2;
    const Record& r = records[s];
    // L' = 2 s0 (1 - s1) + s1 L + s2 L; the segment ends when the result leaves [-1, 1).
    Acc a = ((Acc { r.s0 } << 24) - mul (r.s0, r.s1)) * 2;
    a += mul (r.s1, levelWord) + mul (r.s2, levelWord);
    if (dsp24::accOverflows (a))
        s = std::min (s + 1, 2); // never more than release
    levelWord = dsp24::accToWord (a);
    seg = s;
    const Word x1 = dsp24::accToWord ((Acc { offset } << 24) + mul (levelWord, gain));
    return dsp24::accToWord (mul (x1, amp) * 4);
}

// ---- Mod-Env (type 23) -----------------------------------------------------------------

void ModEnv::setParams (int attack, int decay, int sustain, int release, bool invert) noexcept
{
    // The time values index the attack and decay/release tables directly (kEnvAttackLin
    // and kEnvDecayCoef); with unconnected mod inputs the index is v.
    coef[0] = t::kEnvAttackLin[std::clamp (attack, 0, 127)];
    coef[1] = t::kEnvDecayCoef[std::clamp (decay, 0, 127)];
    coef[2] = t::kEnvDecayCoef[std::clamp (release, 0, 127)];
    sustain = std::clamp (sustain, 0, 127);
    const Word w = sustain == 127 ? 0x200000 : sustain << 14;
    sus = dsp24::accToWord ((Acc { w } << 24) * 4);
    gain = invert ? -0x200000 : 0x200000;
    offset = invert ? 0x200000 : 0;
}

void ModEnv::reset() noexcept
{
    levelWord = 0;
    seg = 2;
    prevRetrig = 0;
    prevGate = 0;
}

ModEnv::Word ModEnv::tick (Word gate, Word retrig, Word amp) noexcept
{
    int s = seg;
    if (risingEdge (retrig, prevRetrig))
        s = 0;
    prevRetrig = retrig;
    if (prevGate <= 0)
        s = 0;
    prevGate = gate;
    if (gate <= 0)
        s = 2;
    // Record words r5..r8: attack (0.5, 0, 0.5, 0), decay (0, 0.5, 0, 0.5), release
    // (0, 0.5, 0, 0); L' = 2 (L x0 + c r7 + r8 y1), x0 = r5 + c r6, y1 = (1 - c) S.
    constexpr Word half = 0x400000;
    const Word c = coef[s];
    const Word r5 = s == 0 ? half : 0, r6 = s == 0 ? 0 : half, r7 = s == 0 ? half : 0, r8 = s == 1 ? half : 0;
    const Word omc = dsp24::accToWord ((Acc { 0x800000 } - c) << 24);
    const Word y1 = dsp24::accToWord (mul (omc, sus));
    const Word x0 = dsp24::accToWord ((Acc { r5 } << 24) + mul (c, r6));
    const Acc a = (mul (levelWord, x0) + mul (c, r7) + mul (r8, y1)) * 2;
    if (dsp24::accOverflows (a))
        s = std::min (s + 1, 2); // only the attack can leave [-1, 1)
    levelWord = dsp24::accToWord (a);
    seg = s;
    const Word x1 = dsp24::accToWord ((Acc { offset } << 24) + mul (gain, levelWord));
    return dsp24::accToWord (mul (x1, amp) * 4);
}
} // namespace syd
