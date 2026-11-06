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
    mVfAFreq, mSubOffsetA, mSubOffsetB, mVcaSmooth,
    numMoreSlots
};

constexpr EqShelving::Param nshelfParam[] = { EqShelving::freq, EqShelving::gain, EqShelving::inputLevel };
} // namespace
static_assert (numMoreSlots == Chain::moreRampSlots);

const char* moreRampSlotName (int a) noexcept
{
    static const char* names[numMoreSlots] = { "nshelf.freq", "nshelf.gain", "nshelf.inLevel", "oeq.inLevel",
                                               "vf.freqA", "sub.offsetA", "sub.offsetB", "vca.smooth" };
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

// The C5 VCA: the ADSR or Mod-Env word as gain, or a GainControl with the smoothed gate.
Word Chain::carrierVca (Word s, const Voice& v) const noexcept
{
    return cur.vcaModule == pv::envSmoothGate ? vcaGc.processSample (s, v.vcaOut) : Adsr::vca (s, v.vcaOut);
}

void Chain::applyMoreParams (const Patch& p, bool force) noexcept
{
    const Patch& o = cur;
#define CH(field) (force || p.field != o.field)
    if (CH (vfFreqA)) vfA.setParam (FilterA::frequency, p.vfFreqA);
    for (int k = 0; k < 2; ++k)
    {
        const auto u = static_cast<std::size_t> (k);
        if (CH (subOffset[u]) || CH (subUnipolar[u]))
            subAdd[k].setParams (p.subOffset[u], p.subUnipolar[u]);
    }
    if (CH (vcaShift)) vcaGc.setShift (p.vcaShift);
    for (auto& v : voice)
        if (CH (vcaSmooth)) v.vcaSm.setTime (p.vcaSmooth);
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
    vfA.reset();
    for (auto& v : voice)
    {
        v.noiseShelf.reset();
        v.subSh[0].reset();
        v.subSh[1].reset();
        v.subInv[0] = v.subInv[1] = 0;
        v.vcaSm.reset();
    }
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
        case mVfAFreq: return p.vfType == pv::vfFilterA ? 4 : 0;          // FilterA Frequency 4
        case mSubOffsetA:
        case mSubOffsetB: return p.subOn != 0 ? 4 : 0;                    // LevAdd Offset 4
        case mVcaSmooth: return p.vcaOn != 0 && p.vcaModule == pv::envSmoothGate ? 5 : 0; // Smooth Time 5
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
        case mVfAFreq: return vfA.word (FilterA::frequency);
        case mSubOffsetA:
        case mSubOffsetB: return subAdd[a - mSubOffsetA].word();
        case mVcaSmooth: return v.vcaSm.word();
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
        case mVfAFreq: vfA.setWord (FilterA::frequency, w); break;
        case mSubOffsetA:
        case mSubOffsetB: subAdd[a - mSubOffsetA].setWord (w); break;
        case mVcaSmooth:
            for (auto& v : voice)
                v.vcaSm.setWord (w);
            break;
        default: break;
    }
}
} // namespace syd
