// Blocks added for the presets converted from web archive patches: parameter writes,
// start values and the parameter ramp slots of these blocks. The signal flow itself is
// in chain.cpp, at the places documented there.
#include "core/chain.h"

#include <algorithm>
#include <array>

namespace syd
{
namespace
{
using dsp24::Word;

// The master word that a slave oscillator with an unpatched Mst input reads. It is the
// MasterOsc Slv word at E4.
constexpr Word noMasterWord = 0x01C20C;

// The ramp slots of the archive blocks, appended to the chain's table in this order
// (chain_ramps.cpp, K::arc).
enum ArcSlot
{
    aSlv4Fine, aSlv4Pw, aSlv4Pwma, aFma1, aFma2, aFma3, aFma4, aVfFFreq, aVfFKbt, aVfFRes,
    aPost0, aPost1, aPost2, aPost3, aDryFreq, aDryKbt, aDryRes, aVptFreq, aVptRes, aVptEfAtt, aVptEfRel,
    aVptPort, aVuvXf, aVuvMod, numArcSlots
};
} // namespace
static_assert (numArcSlots == Chain::archiveRampSlots);

int archiveRampSlotCount() noexcept { return numArcSlots; }
bool archiveMixerMorphWord (const Patch& p, int k, dsp24::Word& w) noexcept;

const char* archiveRampSlotName (int a) noexcept
{
    static const char* names[numArcSlots] = {
        "slv4.fine", "slv4.pw", "slv4.pwma", "slv1.fma", "slv2.fma", "slv3.fma", "slv4.fma", "vf.freqF", "vf.kbtF",
        "vf.resF", "vg.postGain[0]", "vg.postGain[1]", "vg.postGain[2]", "vg.postGain[3]", "dryf.freq", "dryf.kbt",
        "dryf.res", "vpt.filterFreq", "vpt.filterRes", "vpt.efAttack", "vpt.efRelease", "vpt.portTime", "vuv.xfade", "vuv.mod",
    };
    return a >= 0 && a < numArcSlots ? names[a] : "";
}

Word Chain::slaveMaster (const SlaveParams& q, const Voice& v) const noexcept
{
    if (q.master == pv::slaveNoMaster)
        return noMasterWord;
    return v.slv[q.master != 0 ? 1 : 0];
}

void Chain::applyArchiveParams (const Patch& p, bool force) noexcept
{
    const Patch& o = cur;
#define CH(field) (force || p.field != o.field)
    for (auto& v : voice)
    {
        for (int j = 0; j < 3; ++j)
            if (CH (slv[static_cast<std::size_t> (j)].fma.amount))
                v.slvC[j].setParam (OscSlvC::Param::fma, p.slv[static_cast<std::size_t> (j)].fma.amount);
        if (force || ! (p.slv4 == o.slv4))
        {
            const auto& q = p.slv4;
            v.slvC[3].setParam (OscSlvC::Param::detune, q.detune);
            v.slvC[3].setParam (OscSlvC::Param::fine, q.fine);
            v.slvC[3].setParam (OscSlvC::Param::fma, q.fma.amount);
            v.slvB[3].setParam (OscSlvB::Param::detune, q.detune);
            v.slvB[3].setParam (OscSlvB::Param::fine, q.fine);
            v.slvB[3].setParam (OscSlvB::Param::pw, q.pw);
            v.slvB[3].setParam (OscSlvB::Param::pwma, q.pwm.amount);
        }
    }
    if (CH (vfFreqF)) vfF.setParam (FilterF::frequency, p.vfFreqF);
    if (CH (vfKbtF)) vfF.setParam (FilterF::kbt, p.vfKbtF);
    if (CH (vfResF))
    {
        if (force)
            vfF.setParam (FilterF::resonance, p.vfResF);
        else
            vfF.setValue (FilterF::resonance, p.vfResF); // the ramp kicks
    }
    if (CH (vfSlopeF)) vfF.setParam (FilterF::slope, p.vfSlopeF);
    if (force)
    {
        vfF.setParam (FilterF::freqMod1, 0); // FM inputs unconnected in the candidates
        vfF.setParam (FilterF::freqMod2, 0);
    }
    if (CH (vgPostGain)) vgPost.set (p.vgPostGain);
    if (CH (dryfMode)) for (auto& f : dryF) f.setParam (FilterE::type, p.dryfMode);
    if (CH (dryfGc)) for (auto& f : dryF) f.setParam (FilterE::gainComp, p.dryfGc);
    if (CH (dryfFreq)) for (auto& f : dryF) f.setParam (FilterE::frequency, p.dryfFreq);
    if (CH (dryfKbt)) for (auto& f : dryF) f.setParam (FilterE::kbt, p.dryfKbt);
    if (CH (dryfRes)) for (auto& f : dryF) f.setParam (FilterE::resonance, p.dryfRes);
    if (CH (dryfSlope)) for (auto& f : dryF) f.setParam (FilterE::slope, p.dryfSlope);
    if (CH (vptFilterFreq)) vptF.setParam (FilterC::frequency, p.vptFilterFreq);
    if (CH (vptFilterRes)) vptF.setParam (FilterC::resonance, p.vptFilterRes);
    if (CH (vptFilterGc)) vptF.setParam (FilterC::gainComp, p.vptFilterGc);
    if (CH (vptEfAttack) || CH (vptEfRelease)) vptEf.setParams (p.vptEfAttack, p.vptEfRelease);
    if (CH (vptPortTime)) vptPort.setTime (p.vptPortTime);
    if (CH (vuvXFade)) uvXf.setParam (XFade::crossfade, p.vuvXFade);
    if (CH (vuvMod)) uvXf.setParam (XFade::mod, p.vuvMod);
#undef CH
    // Morph words on carrier Mixer3 levels (TAB32 between whole steps, UnvoicedVocoder02):
    // the mixer levels are written in every applyParams() call, so these too.
    if (p.cmixType == pv::cmixMixer3)
        for (int k = 0; k < 3; ++k)
        {
            Word w = 0;
            if (archiveMixerMorphWord (p, k, w))
                cmix3.setWord (static_cast<Mixer3::Param> (k), w);
        }
}

bool archiveMixerMorphWord (const Patch& p, int k, dsp24::Word& w) noexcept
{
    static const auto idx = [] {
        std::array<int, pv::numCarrierSources> i {};
        const char* names[pv::numCarrierSources] = { "osc1.level", "osc2.level", "slv1.level", "slv2.level",
                                                     "slv3.level", "noise.level", "sb.level", "drum.level",
                                                     "nkey.level", "vdiv.aLevel", "vdiv.bLevel", "slv4.level",
                                                     "spk.level", "sub.levelA", "sub.levelB" };
        for (int n = 0; n < pv::numCarrierSources; ++n)
            i[static_cast<std::size_t> (n)] = patchValueIndex (names[n]);
        return i;
    }();
    const int src = p.cmixSrc[static_cast<std::size_t> (k)];
    if (src < 0 || src >= pv::numCarrierSources)
        return false;
    for (const auto& mw : p.morphWords)
        if (mw.index >= 0 && mw.index == idx[static_cast<std::size_t> (src)])
        {
            w = mw.word;
            return true;
        }
    return false;
}

void Chain::resetArchive() noexcept
{
    vfF.reset();
    for (auto& f : dryF)
        f.reset();
    vptF.reset();
    vptEf.reset();
    vptPort.reset();
    vptOut = 0;
}

int Chain::archiveRampShift (int a) const noexcept
{
    const Patch& p = cur;
    switch (a)
    {
        case aSlv4Fine: return p.slv4.type != pv::slvOff ? 4 : 0;
        case aSlv4Pw:
        case aSlv4Pwma: return p.slv4.type == pv::slvPulse ? 4 : 0;
        case aFma1:
        case aFma2:
        case aFma3:
        case aFma4:
        {
            const int j = a - aFma1;
            const auto& q = j < 3 ? p.slv[static_cast<std::size_t> (j)] : p.slv4;
            return q.type == pv::slvSaw ? 5 : 0; // OscSlvC FM amount
        }
        case aVfFFreq:
        case aVfFKbt:
        case aVfFRes: return p.vfType == pv::vfFilterF ? 4 : 0;
        case aPost0:
        case aPost1:
        case aPost2:
        case aPost3: return vgPost.on() ? vgPost.rampShift (a - aPost0) : 0;
        case aDryFreq:
        case aDryKbt:
        case aDryRes: return p.dryMode != pv::dryOff && p.drySource == pv::dryFilterE ? 4 : 0;
        case aVptFreq:
        case aVptRes:
        case aVptEfAtt:
        case aVptEfRel:
        case aVptPort: return p.vptOn ? 4 : 0;
        case aVuvXf: return p.vuvOn ? 4 : 0;  // X-Fade Balance 4, Balance MA 6
        case aVuvMod: return p.vuvOn ? 6 : 0;
        default: return 0;
    }
}

Word Chain::archiveRampTarget (int a) const noexcept
{
    const Voice& v = voice[0];
    switch (a)
    {
        case aSlv4Fine:
            return cur.slv4.type == pv::slvSaw ? v.slvC[3].word (OscSlvC::Param::fine) : v.slvB[3].word (OscSlvB::Param::fine);
        case aSlv4Pw: return v.slvB[3].word (OscSlvB::Param::pw);
        case aSlv4Pwma: return v.slvB[3].word (OscSlvB::Param::pwma);
        case aFma1:
        case aFma2:
        case aFma3:
        case aFma4: return v.slvC[a - aFma1].word (OscSlvC::Param::fma);
        case aVfFFreq: return vfF.word (FilterF::frequency);
        case aVfFKbt: return vfF.word (FilterF::kbt);
        case aVfFRes: return vfF.word (FilterF::resonance);
        case aPost0:
        case aPost1:
        case aPost2:
        case aPost3: return vgPost.word (a - aPost0);
        case aDryFreq: return dryF[0].word (FilterE::frequency);
        case aDryKbt: return dryF[0].word (FilterE::kbt);
        case aDryRes: return dryF[0].word (FilterE::resonance);
        case aVptFreq: return vptF.word (FilterC::frequency);
        case aVptRes: return vptF.word (FilterC::resonance);
        case aVptEfAtt: return vptEf.word (false);
        case aVptEfRel: return vptEf.word (true);
        case aVptPort: return vptPort.word();
        case aVuvXf: return uvXf.word (XFade::crossfade);
        case aVuvMod: return uvXf.word (XFade::mod);
        default: return 0;
    }
}

void Chain::archiveRampWrite (int a, Word w) noexcept
{
    switch (a)
    {
        case aSlv4Fine:
            for (auto& v : voice)
            {
                if (cur.slv4.type == pv::slvSaw)
                    v.slvC[3].setWord (OscSlvC::Param::fine, w);
                else
                    v.slvB[3].setWord (OscSlvB::Param::fine, w);
            }
            break;
        case aSlv4Pw:
            for (auto& v : voice)
                v.slvB[3].setWord (OscSlvB::Param::pw, w);
            break;
        case aSlv4Pwma:
            for (auto& v : voice)
                v.slvB[3].setWord (OscSlvB::Param::pwma, w);
            break;
        case aFma1:
        case aFma2:
        case aFma3:
        case aFma4:
            for (auto& v : voice)
                v.slvC[a - aFma1].setWord (OscSlvC::Param::fma, w);
            break;
        case aVfFFreq: vfF.setWord (FilterF::frequency, w); break;
        case aVfFKbt: vfF.setWord (FilterF::kbt, w); break;
        case aVfFRes: vfF.setWord (FilterF::resonance, w); break;
        case aPost0:
        case aPost1:
        case aPost2:
        case aPost3: vgPost.setWord (a - aPost0, w); break;
        case aDryFreq: for (auto& f : dryF) f.setWord (FilterE::frequency, w); break;
        case aDryKbt: for (auto& f : dryF) f.setWord (FilterE::kbt, w); break;
        case aDryRes: for (auto& f : dryF) f.setWord (FilterE::resonance, w); break;
        case aVptFreq: vptF.setWord (FilterC::frequency, w); break;
        case aVptRes: vptF.setWord (FilterC::resonance, w); break;
        case aVptEfAtt: vptEf.setWord (false, w); break;
        case aVptEfRel: vptEf.setWord (true, w); break;
        case aVptPort: vptPort.setWord (w); break;
        case aVuvXf: uvXf.setWord (XFade::crossfade, w); break;
        case aVuvMod: uvXf.setWord (XFade::mod, w); break;
        default: break;
    }
}
} // namespace syd
