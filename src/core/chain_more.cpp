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
    mVsh1Freq, mVsh1Gain, mVsh1In, mVsh2Freq, mVsh2Gain, mVsh2In, mCchDetune, mCchAmount, mCchLevelL, mCchLevelR,
    mOswLevel, mDryXfMod, mVsmAmp, mVsmTime,
    numMoreSlots
};

constexpr EqShelving::Param nshelfParam[] = { EqShelving::freq, EqShelving::gain, EqShelving::inputLevel };
} // namespace
static_assert (numMoreSlots == Chain::moreRampSlots);

const char* moreRampSlotName (int a) noexcept
{
    static const char* names[numMoreSlots] = { "nshelf.freq", "nshelf.gain", "nshelf.inLevel", "oeq.inLevel",
                                               "vf.freqA", "sub.offsetA", "sub.offsetB", "vca.smooth",
                                               "vsh1.freq", "vsh1.gain", "vsh1.inLevel", "vsh2.freq", "vsh2.gain",
                                               "vsh2.inLevel", "cch.detune", "cch.amount", "cch.levelL", "cch.levelR",
                                               "osw.level", "dry.xfadeMod", "vsm.amp", "vsm.time" };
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
    for (int k = 0; k < 2; ++k)
    {
        const auto u = static_cast<std::size_t> (k);
        if (CH (vshFreq[u])) vsh[k].setParam (EqShelving::freq, p.vshFreq[u]);
        if (CH (vshGain[u])) vsh[k].setParam (EqShelving::gain, p.vshGain[u]);
        if (CH (vshMode[u])) vsh[k].setParam (EqShelving::shelving, p.vshMode[u]);
        if (CH (vshInLevel[u])) vsh[k].setParam (EqShelving::inputLevel, p.vshInLevel[u]);
    }
    for (auto& v : voice)
    {
        if (CH (cchDetune)) v.cch.setParam (StereoChorus::detune, p.cchDetune);
        if (CH (cchAmount)) v.cch.setParam (StereoChorus::amount, p.cchAmount);
    }
    if (CH (cchLevelL)) cchMix.setParam (Mixer3::level1, p.cchLevelL);
    if (CH (cchLevelR)) cchMix.setParam (Mixer3::level2, p.cchLevelR);
    if (force) cchMix.setParam (Mixer3::level3, 0);
    for (auto& ob : outs)
        if (CH (oswLevel)) ob.osw.setLevel (p.oswLevel);
    if (CH (ogcShift)) ogc.setShift (p.ogcShift);
    if (CH (vsmAmp)) vsmAmpW = Amplifier::gainWord (p.vsmAmp);
    if (CH (vsmTime)) vsmSm.setTime (p.vsmTime);
    if (CH (dryXfMod.amount)) dryXf.setParam (XFade::mod, p.dryXfMod.amount); // after chain.cpp's MA 0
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
    vsh[0].reset();
    vsh[1].reset();
    carIn.fill (0);
    vsmSm.reset();
    vsmOut = 0;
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
        case mVsh1Freq:
        case mVsh1Gain:
        case mVsh1In: return p.vshOn[0] != 0 ? 5 : 0; // EqShelving: Freq, Gain, Input Lvl 5
        case mVsh2Freq:
        case mVsh2Gain:
        case mVsh2In: return p.vshOn[1] != 0 ? 5 : 0;
        case mCchDetune:
        case mCchAmount: return p.cchOn != 0 ? 4 : 0;  // StereoChorus: Detune, Amount 4
        case mCchLevelL:
        case mCchLevelR: return p.cchOn != 0 ? 5 : 0;  // Mixer (3) levels 5
        case mOswLevel: return p.oswOn != 0 ? 4 : 0;   // 1-4Switch level 4
        case mDryXfMod: return p.dryMode == pv::dryXFade ? 6 : 0; // X-Fade Balance MA 6
        case mVsmAmp: return p.vsmOn != 0 ? 5 : 0;     // Amplifier Gain 5
        case mVsmTime: return p.vsmOn != 0 ? 5 : 0;    // Smooth Time 5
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
        case mVsh1Freq:
        case mVsh1Gain:
        case mVsh1In: return vsh[0].word (nshelfParam[a - mVsh1Freq]);
        case mVsh2Freq:
        case mVsh2Gain:
        case mVsh2In: return vsh[1].word (nshelfParam[a - mVsh2Freq]);
        case mCchDetune: return v.cch.word (StereoChorus::detune);
        case mCchAmount: return v.cch.word (StereoChorus::amount);
        case mCchLevelL: return cchMix.word (Mixer3::level1);
        case mCchLevelR: return cchMix.word (Mixer3::level2);
        case mOswLevel: return outs[0].osw.word();
        case mDryXfMod: return dryXf.word (XFade::mod);
        case mVsmAmp: return Amplifier::gainWord (cur.vsmAmp);
        case mVsmTime: return vsmSm.word();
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
        case mVsh1Freq:
        case mVsh1Gain:
        case mVsh1In: vsh[0].setWord (nshelfParam[a - mVsh1Freq], w); break;
        case mVsh2Freq:
        case mVsh2Gain:
        case mVsh2In: vsh[1].setWord (nshelfParam[a - mVsh2Freq], w); break;
        case mCchDetune:
        case mCchAmount:
            for (auto& v : voice)
                v.cch.setWord (a == mCchDetune ? StereoChorus::detune : StereoChorus::amount, w);
            break;
        case mCchLevelL: cchMix.setWord (Mixer3::level1, w); break;
        case mCchLevelR: cchMix.setWord (Mixer3::level2, w); break;
        case mOswLevel:
            for (auto& ob : outs)
                ob.osw.setWord (w);
            break;
        case mDryXfMod: dryXf.setWord (XFade::mod, w); break;
        case mVsmAmp: vsmAmpW = w; break;
        case mVsmTime: vsmSm.setWord (w); break;
        default: break;
    }
}
} // namespace syd
