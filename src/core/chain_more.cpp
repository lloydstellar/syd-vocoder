// Blocks added for the later candidate presets: parameter writes, start values and the
// parameter ramp slots of these blocks. The signal flow itself is in chain.cpp, at the
// places documented there.
#include "core/chain.h"

namespace syd
{
namespace
{
using dsp24::Word;

// The ramp slots of these blocks, appended to the chain's table in this order
// (chain_ramps.cpp, K::more).
enum MoreSlot
{
    mNshelfFreq, mNshelfGain, mNshelfIn, mOeqIn,
    numMoreSlots
};

constexpr EqShelving::Param nshelfParam[] = { EqShelving::freq, EqShelving::gain, EqShelving::inputLevel };
} // namespace
static_assert (numMoreSlots == Chain::moreRampSlots);

const char* moreRampSlotName (int a) noexcept
{
    static const char* names[numMoreSlots] = { "nshelf.freq", "nshelf.gain", "nshelf.inLevel", "oeq.inLevel" };
    return a >= 0 && a < numMoreSlots ? names[a] : "";
}

// The master word of a slave LFO: the default word, or the Slv word of one of its voice's
// oscillators as that oscillator left it in the last sample.
Word Chain::lfoMaster (const LfoParams& l, const Voice& v) const noexcept
{
    if (l.master == pv::lfoMasterOsc1)
        return v.slv[0];
    if (l.master == pv::lfoMasterOsc2)
        return v.slv[1];
    return LfoSlave::defaultMaster;
}

void Chain::applyMoreParams (const Patch& p, bool force) noexcept
{
    const Patch& o = cur;
#define CH(field) (force || p.field != o.field)
    for (auto& v : voice)
    {
        if (CH (nshelfFreq)) v.noiseShelf.setParam (EqShelving::freq, p.nshelfFreq);
        if (CH (nshelfGain)) v.noiseShelf.setParam (EqShelving::gain, p.nshelfGain);
        if (CH (nshelfMode)) v.noiseShelf.setParam (EqShelving::shelving, p.nshelfMode);
        if (CH (nshelfInLevel)) v.noiseShelf.setParam (EqShelving::inputLevel, p.nshelfInLevel);
    }
    for (auto& ob : outs)
    {
        if (CH (oeqFreq)) ob.oeq.setParam (EqMid::midFreq, p.oeqFreq);
        if (CH (oeqGain)) ob.oeq.setParam (EqMid::gain, p.oeqGain);
        if (CH (oeqBw)) ob.oeq.setParam (EqMid::bandwidth, p.oeqBw);
        if (CH (oeqInLevel)) ob.oeq.setParam (EqMid::inputLevel, p.oeqInLevel);
    }
#undef CH
}

void Chain::resetMore() noexcept
{
    for (auto& v : voice)
        v.noiseShelf.reset();
    for (auto& ob : outs)
        ob.oeq.reset();
}

int Chain::moreRampShift (int a) const noexcept
{
    const Patch& p = cur;
    switch (a)
    {
        case mNshelfFreq:
        case mNshelfGain:
        case mNshelfIn: return p.noiseOn != 0 && p.nshelfOn != 0 ? 5 : 0; // EqShelving: Freq, Gain, Input Lvl 5
        case mOeqIn: return p.oeqOn != 0 ? 4 : 0;                          // EqMid: Input Lvl 4, the others at once
        default: return 0;
    }
}

Word Chain::moreRampTarget (int a) const noexcept
{
    const Voice& v = voice[0];
    switch (a)
    {
        case mNshelfFreq:
        case mNshelfGain:
        case mNshelfIn: return v.noiseShelf.word (nshelfParam[a - mNshelfFreq]);
        case mOeqIn: return outs[0].oeq.word (EqMid::inputLevel);
        default: return 0;
    }
}

void Chain::moreRampWrite (int a, Word w) noexcept
{
    switch (a)
    {
        case mNshelfFreq:
        case mNshelfGain:
        case mNshelfIn:
            for (auto& v : voice)
                v.noiseShelf.setWord (nshelfParam[a - mNshelfFreq], w);
            break;
        case mOeqIn:
            for (auto& ob : outs)
                ob.oeq.setWord (EqMid::inputLevel, w);
            break;
        default: break;
    }
}
} // namespace syd
