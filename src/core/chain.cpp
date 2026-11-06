// The 96 kHz island: wiring of the Nord module classes (chain.h). The module classes do
// every conversion of raw values;
// this file only routes signals and writes parameters.
#include "core/chain.h"

#include "core/carrier_synth.h"
#include "core/synth_tables.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace syd
{
namespace
{
using dsp24::Acc;
using dsp24::Word;

constexpr Word gateHigh = Adsr::gateHigh;

// Saturating sum of two words (an accumulator add and a limited store).
constexpr Word satAdd (Word a, Word b) noexcept { return dsp24::accToWord (dsp24::accFromWord (a) + dsp24::accFromWord (b)); }

Adsr::Shape shapeOf (int v) noexcept { return static_cast<Adsr::Shape> (std::clamp (v, 0, 2)); }

void setEnv (Adsr& a, const EnvParams& e) noexcept
{
    a.setParams (shapeOf (e.shape), e.attack, e.decay, e.sustain, e.release, e.invert != 0);
}

void setComp (Compressor& c, const CompParams& p) noexcept
{
    c.setParam (Compressor::attack, p.attack);
    c.setParam (Compressor::release, p.release);
    c.setParam (Compressor::threshold, p.threshold);
    c.setParam (Compressor::ratio, p.ratio);
    c.setParam (Compressor::refLevel, p.refLevel);
    c.setParam (Compressor::limiter, p.limiter);
}

void setGate (Expander& e, const GateParams& p) noexcept
{
    e.setParam (Expander::attack, p.attack);
    e.setParam (Expander::release, p.release);
    e.setParam (Expander::threshold, p.threshold);
    e.setParam (Expander::ratio, p.ratio);
    e.setParam (Expander::gate, p.gate);
    e.setParam (Expander::gateHold, p.hold);
}

Word pick (const MultimodeOut& o, int mode) noexcept { return mode == pv::outBP ? o.bp : (mode == pv::outHP ? o.hp : o.lp); }

LfoSlave::Kind slaveKindOf (int v) noexcept
{
    switch (v)
    {
        case pv::slaveB: return LfoSlave::Kind::B;
        case pv::slaveC: return LfoSlave::Kind::C;
        case pv::slaveE: return LfoSlave::Kind::E;
        default: return LfoSlave::Kind::A;
    }
}

// midi.voices with the per-voice cap.
int effectiveVoices (const Patch& p) noexcept
{
    const int n = std::clamp (p.midiVoices, 1, Chain::maxVoices);
    return p.archSynthesis == pv::synthPerVoice ? std::min (n, Chain::maxPerVoiceVoices) : n;
}
} // namespace

// ---- Gain stages -----------------------------------------------------------------------

void GainStageProc::set (const GainStage& g) noexcept
{
    isOn = g.on;
    count = std::clamp (g.count, 0, GainStage::maxStages);
    for (int i = 0; i < count; ++i)
    {
        const auto& s = g.stages[static_cast<std::size_t> (i)];
        auto& d = stages[static_cast<std::size_t> (i)];
        d.law = s.law;
        const int v = std::clamp (s.value, 0, 127);
        d.value = v;
        switch (s.law)
        {
            case lawMixer:
                d.mixer.setParam (Mixer3::level1, v);
                d.mixer.setParam (Mixer3::level2, 0);
                d.mixer.setParam (Mixer3::level3, 0);
                break;
            case lawAmp: d.word = Amplifier::gainWord (v); break;
            case lawLevMult: d.word = LevMult::gainWord (v, 1); break;
            case lawXFade1:
            case lawXFade2:
                d.xfade.setParam (XFade::crossfade, v);
                d.xfade.setParam (XFade::mod, 0);
                break;
            case lawOutLevel: d.word = synth_tables::kOutLevel[v]; break;
            case lawPolyAreaIn: d.word = v != 0; break;
            case lawDb: d.gain = std::pow (10.0, s.value / 200.0); break;
            default: d.law = -1; break;
        }
    }
}

// Shifts of the Nord modules behind the laws: Mixer
// Level 5, Amplifier Gain 5, LevMult Gain 4, X-Fade Balance 4, 1/2 Outputs Level 6.
int GainStageProc::rampShift (int i) const noexcept
{
    if (i < 0 || i >= count)
        return 0;
    switch (stages[static_cast<std::size_t> (i)].law)
    {
        case lawMixer:
        case lawAmp: return 5;
        case lawLevMult:
        case lawXFade1:
        case lawXFade2: return 4;
        case lawOutLevel: return 6;
        default: return 0;
    }
}

Word GainStageProc::word (int i) const noexcept
{
    if (i < 0 || i >= count)
        return 0;
    const auto& d = stages[static_cast<std::size_t> (i)];
    switch (d.law)
    {
        case lawMixer: return d.mixer.word (Mixer3::level1);
        case lawAmp: return Amplifier::gainWord (d.value);
        case lawLevMult: return LevMult::gainWord (d.value, 1);
        case lawXFade1:
        case lawXFade2: return d.xfade.word (XFade::crossfade);
        case lawOutLevel: return synth_tables::kOutLevel[d.value];
        default: return d.value;
    }
}

void GainStageProc::setWord (int i, Word w) noexcept
{
    if (i < 0 || i >= count)
        return;
    auto& d = stages[static_cast<std::size_t> (i)];
    switch (d.law)
    {
        case lawMixer: d.mixer.setWord (Mixer3::level1, w); break;
        case lawAmp:
        case lawLevMult:
        case lawOutLevel: d.word = w; break;
        case lawXFade1:
        case lawXFade2: d.xfade.setWord (XFade::crossfade, w); break;
        default: break;
    }
}

Word GainStageProc::process (Word x) const noexcept
{
    using namespace dsp24;
    if (! isOn)
        return 0;
    for (int i = 0; i < count; ++i)
    {
        const auto& s = stages[static_cast<std::size_t> (i)];
        switch (s.law)
        {
            case lawMixer: x = s.mixer.processSample (x, 0, 0); break;
            case lawAmp: x = Amplifier::apply (x, s.word); break;
            case lawLevMult: x = LevMult::apply (x, s.word); break;
            case lawXFade1: x = s.xfade.processSample (x, 0, 0); break;
            case lawXFade2: x = s.xfade.processSample (0, x, 0); break;
            case lawOutLevel: x = accToWord (mpy (x, s.word)); break; // into an empty bus
            case lawPolyAreaIn: x = s.word != 0 ? accToWord (asl (accFromWord (x), 1)) : x; break;
            case lawDb: x = toWord (fromWord (x) * s.gain); break;
            default: break;
        }
    }
    return x;
}

// ---- Chain -----------------------------------------------------------------------------

Chain::Chain() noexcept
{
    commonAlloc.setNumVoices (1);
    alloc.setCommon (&commonAlloc);
    applyParams (cur, true);
    reset (defaultSeed);
}

void Chain::setPatch (const Patch& p) noexcept { applyParams (p, false); }

void Chain::setLfoKinds() noexcept
{
    // A slave LFO's start word is the 24-bit phase (A) or the high word of its 48-bit phase
    // (B, C, E), so a kind change restarts it from the stored start word.
    for (auto& v : voice)
        for (int k = 0; k < 2; ++k)
        {
            v.lfoS[k].setKind (slaveKindOf (cur.lfo[static_cast<std::size_t> (k)].slaveKind));
            v.lfoS[k].reset (v.lfoStart[k]);
        }
    for (auto& ob : outs)
        for (int k = 0; k < 2; ++k)
        {
            ob.olfoS[k].setKind (slaveKindOf (cur.olfo[static_cast<std::size_t> (k)].slaveKind));
            ob.olfoS[k].reset (ob.olfoStart[k]);
        }
}

void Chain::setVoiceCount (int count) noexcept
{
    count = std::clamp (count, 1, maxVoices);
    for (int i = count; i < maxVoices; ++i)
    {
        Voice& v = voice[static_cast<std::size_t> (i)];
        v.vca.reset();
        v.menv.reset();
        v.post.reset();
        v.vcaM.reset();
        v.vcaOut = v.menvOut = v.postOut = 0;
    }
    alloc.setNumVoices (count);
    numVoices = count;
}

// Morph words (patch.h, preset.h) of oscillator k (0, 1) or slave k - 2 (2..4), written
// after the whole-step values of that module.
void Chain::applyMorphWords (const Patch& p, int k, Voice& v) noexcept
{
    struct Idx
    {
        int pma1[2], pma2[2], pwma[2], pw[2], kbt[2], slvPw[3], slvPwma[3];
    };
    static const Idx idx = [] {
        Idx i {};
        const char* osc[2] = { "osc1", "osc2" };
        const char* slv[3] = { "slv1", "slv2", "slv3" };
        for (int n = 0; n < 2; ++n)
        {
            const std::string o = osc[n];
            i.pma1[n] = patchValueIndex ("route." + o + ".pitch1.amount");
            i.pma2[n] = patchValueIndex ("route." + o + ".pitch2.amount");
            i.pwma[n] = patchValueIndex ("route." + o + ".pwm.amount");
            i.pw[n] = patchValueIndex (o + ".pw");
            i.kbt[n] = patchValueIndex (o + ".kbt");
        }
        for (int n = 0; n < 3; ++n)
        {
            i.slvPw[n] = patchValueIndex (std::string (slv[n]) + ".pw");
            i.slvPwma[n] = patchValueIndex ("route." + std::string (slv[n]) + ".pwm.amount");
        }
        return i;
    }();
    for (const auto& mw : p.morphWords)
    {
        if (mw.index < 0)
            continue;
        if (k < 2)
        {
            const auto n = static_cast<std::size_t> (k);
            if (mw.index == idx.pma1[n])
            {
                v.oscA[k].setWord (OscA::Param::pma1, mw.word);
                v.oscB[k].setWord (OscB::Param::pma1, mw.word);
                v.mosc[k].setWord (MasterOsc::Param::pma1, mw.word);
                v.spec[k].setWord (SpectralOsc::Param::pma1, mw.word);
            }
            else if (mw.index == idx.pma2[n])
            {
                v.oscA[k].setWord (OscA::Param::pma2, mw.word);
                v.oscB[k].setWord (OscB::Param::pma2, mw.word);
                v.mosc[k].setWord (MasterOsc::Param::pma2, mw.word);
                v.spec[k].setWord (SpectralOsc::Param::pma2, mw.word);
            }
            else if (mw.index == idx.pwma[n])
            {
                v.oscA[k].setWord (OscA::Param::pwma, mw.word);
                v.oscB[k].setWord (OscB::Param::pwma, mw.word);
            }
            else if (mw.index == idx.pw[n])
                v.oscA[k].setWord (OscA::Param::pw, mw.word);
            else if (mw.index == idx.kbt[n])
            {
                v.oscA[k].setWord (OscA::Param::kbt, mw.word);
                v.oscB[k].setWord (OscB::Param::kbt, mw.word);
            }
        }
        else
        {
            const auto n = static_cast<std::size_t> (k - 2);
            if (mw.index == idx.slvPw[n])
                v.slvB[k - 2].setWord (OscSlvB::Param::pw, mw.word);
            else if (mw.index == idx.slvPwma[n])
                v.slvB[k - 2].setWord (OscSlvB::Param::pwma, mw.word);
        }
    }
}

void Chain::applyParams (const Patch& p, bool force) noexcept
{
    const Patch& o = cur;
#define CH(field) (force || p.field != o.field)

    // Global and MIDI
    if (CH (midiVoices) || CH (archSynthesis))
        setVoiceCount (effectiveVoices (p));
    if (CH (midiBendRange))
        alloc.setBendRange (p.midiBendRange);

    // Voice path
    if (CH (modGainL)) modGainL.set (p.modGainL);
    if (CH (modGainR)) modGainR.set (p.modGainR);
    for (int k = 0; k < 3; ++k)
        if (CH (modMixerLevel[static_cast<std::size_t> (k)]))
            modMix3.setParam (static_cast<Mixer3::Param> (k), p.modMixerLevel[static_cast<std::size_t> (k)]);
    if (CH (modXFade)) modXf.setParam (XFade::crossfade, p.modXFade);
    if (force) modXf.setParam (XFade::mod, 0);
    if (CH (modNoise1Color)) modNoise[0].setColor (p.modNoise1Color);
    if (CH (modNoise2Color)) modNoise[1].setColor (p.modNoise2Color);
    if (CH (vgGain)) vgGain.set (p.vgGain);
    if (CH (vfFreqB)) vfB.setParam (FilterB::frequency, p.vfFreqB);
    if (CH (vfFreqD)) vfD.setParam (FilterD::frequency, p.vfFreqD);
    if (CH (vfResD)) vfD.setParam (FilterD::resonance, p.vfResD);
    if (force)
    {
        vfD.setParam (FilterD::kbt, 0); // B4: KBT fixed at 0, note input 0
        vfD.setParam (FilterD::freqMod, 0);
    }
    if (CH (eqFreq)) eq.setParam (EqMid::midFreq, p.eqFreq);
    if (CH (eqGain)) eq.setParam (EqMid::gain, p.eqGain);
    if (CH (eqBw)) eq.setParam (EqMid::bandwidth, p.eqBw);
    if (CH (eqInLevel)) eq.setParam (EqMid::inputLevel, p.eqInLevel);
    if (CH (gateIn)) setGate (gateIn, p.gateIn);
    if (CH (compIn)) setComp (compIn, p.compIn);
    if (CH (vefAttack) || CH (vefRelease)) vef.setParams (p.vefAttack, p.vefRelease);
    if (CH (vuvLp)) uvLpF.setParam (FilterA::frequency, p.vuvLp);
    if (CH (vuvHp)) uvHpF.setParam (FilterB::frequency, p.vuvHp);
    if (CH (vuvAttack) || CH (vuvRelease))
    {
        uvLpEf.setParams (p.vuvAttack, p.vuvRelease);
        uvHpEf.setParams (p.vuvAttack, p.vuvRelease);
    }

    // Vocoder
    if (CH (vocEmphasis)) ana.setEmphasis (p.vocEmphasis != 0);
    for (int b = 0; b < 16; ++b)
        if (CH (vocBands[static_cast<std::size_t> (b)]))
        {
            const int src = p.vocBands[static_cast<std::size_t> (b)];
            sharedSyn.setBandSource (b, src);
            for (auto& v : voice)
                v.syn.setBandSource (b, src);
        }
    if (CH (vocLevel))
    {
        sharedSyn.setLevel (p.vocLevel);
        for (auto& v : voice)
            v.syn.setLevel (p.vocLevel);
    }

    // Carrier, per voice
    const bool morphChanged = force || p.morphWords != o.morphWords;
    const OscParams* oscs[2] = { &p.osc1, &p.osc2 };
    const OscParams* oldOscs[2] = { &o.osc1, &o.osc2 };
    for (int k = 0; k < 2; ++k)
    {
        const OscParams& q = *oscs[k];
        const OscParams& w = *oldOscs[k];
        if (! (force || morphChanged || ! (q == w)))
            continue;
        for (auto& v : voice)
        {
            auto& a = v.oscA[k];
            a.setParam (OscA::Param::coarse, q.coarse);
            a.setParam (OscA::Param::fine, q.fine);
            a.setParam (OscA::Param::kbt, q.kbt);
            a.setParam (OscA::Param::pw, q.pw);
            a.setParam (OscA::Param::waveform, q.wave);
            a.setParam (OscA::Param::pma1, q.pitch1.amount);
            a.setParam (OscA::Param::pma2, q.pitch2.amount);
            a.setParam (OscA::Param::pwma, q.pwm.amount);
            auto& b = v.oscB[k];
            b.setParam (OscB::Param::coarse, q.coarse);
            b.setParam (OscB::Param::fine, q.fine);
            b.setParam (OscB::Param::kbt, q.kbt);
            b.setParam (OscB::Param::waveform, q.wave);
            b.setParam (OscB::Param::pma1, q.pitch1.amount);
            b.setParam (OscB::Param::pma2, q.pitch2.amount);
            b.setParam (OscB::Param::pwma, q.pwm.amount);
            auto& m = v.mosc[k];
            m.setParam (MasterOsc::Param::coarse, q.coarse);
            m.setParam (MasterOsc::Param::fine, q.fine);
            m.setParam (MasterOsc::Param::kbt, q.kbt);
            m.setParam (MasterOsc::Param::pma1, q.pitch1.amount);
            m.setParam (MasterOsc::Param::pma2, q.pitch2.amount);
            auto& s = v.spec[k];
            s.setParam (SpectralOsc::Param::coarse, q.coarse);
            s.setParam (SpectralOsc::Param::fine, q.fine);
            s.setParam (SpectralOsc::Param::kbt, q.kbt);
            s.setParam (SpectralOsc::Param::shape, q.shape);
            s.setParam (SpectralOsc::Param::partials, q.partials);
            s.setParam (SpectralOsc::Param::pma1, q.pitch1.amount);
            s.setParam (SpectralOsc::Param::pma2, q.pitch2.amount);
            auto& fo = v.fo[k];
            fo.setParam (FormantOsc::Param::coarse, q.coarse);
            fo.setParam (FormantOsc::Param::fine, q.fine);
            fo.setParam (FormantOsc::Param::kbt, q.kbt);
            fo.setParam (FormantOsc::Param::pma1, q.pitch1.amount);
            fo.setParam (FormantOsc::Param::pma2, q.pitch2.amount);
            applyMorphWords (p, k, v);
        }
    }
    for (int j = 0; j < 3; ++j)
    {
        const auto& q = p.slv[static_cast<std::size_t> (j)];
        if (! (force || morphChanged || ! (q == o.slv[static_cast<std::size_t> (j)])))
            continue;
        for (auto& v : voice)
        {
            v.slvC[j].setParam (OscSlvC::Param::detune, q.detune);
            v.slvC[j].setParam (OscSlvC::Param::fine, q.fine);
            v.slvB[j].setParam (OscSlvB::Param::detune, q.detune);
            v.slvB[j].setParam (OscSlvB::Param::fine, q.fine);
            v.slvB[j].setParam (OscSlvB::Param::pw, q.pw);
            v.slvB[j].setParam (OscSlvB::Param::pwma, q.pwm.amount);
            v.slvE[j].setParam (OscSlvE::Param::detune, q.detune);
            v.slvE[j].setParam (OscSlvE::Param::fine, q.fine);
            applyMorphWords (p, 2 + j, v);
        }
    }
    for (int k = 0; k < 6; ++k)
    {
        const auto& q = p.sb[static_cast<std::size_t> (k)];
        if (! (force || ! (q == o.sb[static_cast<std::size_t> (k)])))
            continue;
        for (auto& v : voice)
        {
            v.sbank.setParam (OscSineBank::Param::detune, k, q.detune);
            v.sbank.setParam (OscSineBank::Param::fine, k, q.fine);
            v.sbank.setParam (OscSineBank::Param::level, k, q.level);
            v.sbank.setParam (OscSineBank::Param::mute, k, q.mute);
        }
    }
    if (CH (noiseColor))
        for (auto& v : voice)
            v.noise.setColor (p.noiseColor);
    if (CH (vuvNoiseColor))
        for (auto& v : voice)
            v.uvNoise.setColor (p.vuvNoiseColor);

    // Carrier mixers (stateless, shared by all voices)
    {
        const int levels[pv::numCarrierSources] = { p.osc1.level, p.osc2.level, p.slv[0].level, p.slv[1].level,
                                                    p.slv[2].level, p.noiseLevel, p.sbLevel, p.drumLevel,
                                                    p.nkeyLevel, p.vdivALevel, p.vdivBLevel, p.slv4.level, p.spkLevel,
                                                    p.subLevel[0], p.subLevel[1] };
        for (int k = 0; k < 3; ++k)
        {
            const int src = p.cmixSrc[static_cast<std::size_t> (k)];
            cmix3.setParam (static_cast<Mixer3::Param> (k), src >= 0 && src < pv::numCarrierSources ? levels[src] : 0);
        }
        for (int k = 0; k < 8; ++k)
        {
            const int src = p.cmix8Src[static_cast<std::size_t> (k)];
            cmix8.setParam (static_cast<Mixer8::Param> (k), src >= 0 && src < pv::numCarrierSources ? levels[src] : 0);
        }
        cmix8.setParam (Mixer8::minus6db, p.mixMinus6);
    }
    for (int k = 0; k < 3; ++k)
        uvMix.setParam (static_cast<Mixer3::Param> (k), p.vuvNoiseLevel[static_cast<std::size_t> (k)]);
    if (force)
    {
        // C8: X-Fade with knob 0 and MA 127 (as in unvoiced.pch).
        uvXf.setParam (XFade::crossfade, 0);
        uvXf.setParam (XFade::mod, 127);
    }

    // Carrier filter and shelving, per voice
    for (auto& v : voice)
    {
        if (CH (cfMode)) v.fE.setParam (FilterE::type, p.cfMode);
        if (CH (cfGc))
        {
            v.fE.setParam (FilterE::gainComp, p.cfGc);
            v.fC.setParam (FilterC::gainComp, p.cfGc);
        }
        if (CH (cfFreq))
        {
            v.fE.setParam (FilterE::frequency, p.cfFreq);
            v.fF.setParam (FilterF::frequency, p.cfFreq);
            v.fC.setParam (FilterC::frequency, p.cfFreq);
            v.fD.setParam (FilterD::frequency, p.cfFreq);
            v.fB.setParam (FilterB::frequency, p.cfFreq);
        }
        if (CH (cfKbt))
        {
            v.fE.setParam (FilterE::kbt, p.cfKbt);
            v.fF.setParam (FilterF::kbt, p.cfKbt);
            v.fD.setParam (FilterD::kbt, p.cfKbt);
        }
        if (CH (cfRes))
        {
            v.fE.setParam (FilterE::resonance, p.cfRes);
            if (force)
                v.fF.setParam (FilterF::resonance, p.cfRes);
            else
                v.fF.setValue (FilterF::resonance, p.cfRes); // the ramp kicks (chain_ramps.cpp)
            v.fC.setParam (FilterC::resonance, p.cfRes);
            v.fD.setParam (FilterD::resonance, p.cfRes);
        }
        if (CH (cfSlope))
        {
            v.fE.setParam (FilterE::slope, p.cfSlope);
            v.fF.setParam (FilterF::slope, p.cfSlope);
        }
        if (CH (cfFm1.amount))
        {
            v.fE.setParam (FilterE::freqMod1, p.cfFm1.amount);
            v.fF.setParam (FilterF::freqMod1, p.cfFm1.amount);
            v.fD.setParam (FilterD::freqMod, p.cfFm1.amount);
        }
        if (CH (cfFm2.amount))
        {
            v.fE.setParam (FilterE::freqMod2, p.cfFm2.amount);
            v.fF.setParam (FilterF::freqMod2, p.cfFm2.amount);
        }
        if (CH (cfResMod.amount)) v.fE.setParam (FilterE::resMod, p.cfResMod.amount);
        if (CH (cfVowelL)) v.fV.setParam (VocalFilter::vowel1, p.cfVowelL);
        if (CH (cfVowelM)) v.fV.setParam (VocalFilter::vowel2, p.cfVowelM);
        if (CH (cfVowelR)) v.fV.setParam (VocalFilter::vowel3, p.cfVowelR);
        if (CH (cfVowelIn)) v.fV.setParam (VocalFilter::level, p.cfVowelIn);
        if (CH (cfVowelSel)) v.fV.setParam (VocalFilter::navigator, p.cfVowelSel);
        if (CH (cfVowelNav.amount)) v.fV.setParam (VocalFilter::navMod, p.cfVowelNav.amount);
        if (CH (cfVowelFreq)) v.fV.setParam (VocalFilter::frequency, p.cfVowelFreq);
        if (CH (cfVowelFm.amount)) v.fV.setParam (VocalFilter::freqMod, p.cfVowelFm.amount);
        if (CH (cfVowelRes)) v.fV.setParam (VocalFilter::resonance, p.cfVowelRes);
        if (CH (shelfFreq)) v.shelf.setParam (EqShelving::freq, p.shelfFreq);
        if (CH (shelfGain)) v.shelf.setParam (EqShelving::gain, p.shelfGain);
        if (CH (shelfMode)) v.shelf.setParam (EqShelving::shelving, p.shelfMode);
        if (CH (shelfInLevel)) v.shelf.setParam (EqShelving::inputLevel, p.shelfInLevel);

        // Envelopes, LFOs, portamento
        if (CH (vca))
        {
            setEnv (v.vca, p.vca);
            v.vcaM.setParams (p.vca.attack, p.vca.decay, p.vca.sustain, p.vca.release, p.vca.invert != 0);
        }
        if (CH (drum))
        {
            const int d[DrumSynth::numParams] = { p.drum.osc1Pitch, p.drum.osc2Dtune, p.drum.osc1Decay, p.drum.osc2Decay,
                                                  p.drum.osc1Level, p.drum.osc2Level, p.drum.filtFreq, p.drum.filtRes,
                                                  p.drum.filtSwp, p.drum.filtDcy, p.drum.filtType, p.drum.bendAmt,
                                                  p.drum.bendDecay, p.drum.click, p.drum.noise, p.drum.mute };
            const int od[DrumSynth::numParams] = { o.drum.osc1Pitch, o.drum.osc2Dtune, o.drum.osc1Decay, o.drum.osc2Decay,
                                                   o.drum.osc1Level, o.drum.osc2Level, o.drum.filtFreq, o.drum.filtRes,
                                                   o.drum.filtSwp, o.drum.filtDcy, o.drum.filtType, o.drum.bendAmt,
                                                   o.drum.bendDecay, o.drum.click, o.drum.noise, o.drum.mute };
            for (int k = 0; k < DrumSynth::numParams; ++k)
                if (force || d[k] != od[k])
                    v.drum.setParam (static_cast<DrumSynth::Param> (k), d[k]);
        }
        if (CH (menv)) setEnv (v.menv, p.menv);
        if (CH (post)) setEnv (v.post, p.post);
        for (int k = 0; k < 2; ++k)
        {
            const auto& l = p.lfo[static_cast<std::size_t> (k)];
            const auto& ol = o.lfo[static_cast<std::size_t> (k)];
            if (force || l.rate != ol.rate)
            {
                v.lfoA[k].setParam (LfoA::Param::rate, l.rate);
                v.lfoS[k].setParam (LfoSlave::Param::rate, l.rate);
            }
            if (force || l.range != ol.range) v.lfoA[k].setParam (LfoA::Param::range, l.range);
            if (force || l.wave != ol.wave)
            {
                v.lfoA[k].setParam (LfoA::Param::waveform, l.wave);
                v.lfoS[k].setParam (LfoSlave::Param::waveform, l.wave);
            }
            if (force || l.phase != ol.phase)
            {
                v.lfoA[k].setParam (LfoA::Param::phase, l.phase);
                v.lfoS[k].setParam (LfoSlave::Param::phase, l.phase);
            }
            if (force || l.mono != ol.mono)
                v.lfoA[k].setParam (LfoA::Param::mono, l.mono); // on: phase 0 (the slave: at reset)
        }
        if (CH (portTime))
        {
            v.portA.setTime (p.portTime);
            v.portB.setTime (p.portTime);
        }
    }

    // Carrier sources and the shared synthesis input
    if (CH (carrierSynth)) carSynth.set (p.carrierSynth);
    if (CH (carrierScR)) carScR.set (p.carrierScR);
    if (CH (carrierMainL)) carMainL.set (p.carrierMainL);
    if (CH (voiceOutLevel)) voiceLevelWord = synth_tables::kOutLevel[std::clamp (p.voiceOutLevel, 0, 127)];

    // Output
    if (CH (post)) setEnv (postShared, p.post);
    if (CH (outvca)) for (auto& ob : outs) setEnv (ob.vca, p.outvca);
    if (CH (dryXFade)) dryXf.setParam (XFade::crossfade, p.dryXFade);
    if (force) dryXf.setParam (XFade::mod, 0);
    if (CH (dryLevelDry)) dryMix.setParam (Mixer3::level1, p.dryLevelDry);
    if (CH (dryLevelWet)) dryMix.setParam (Mixer3::level2, p.dryLevelWet);
    if (force) dryMix.setParam (Mixer3::level3, 0);
    if (CH (shelfFreq)) for (auto& ob : outs) ob.shelf.setParam (EqShelving::freq, p.shelfFreq);
    if (CH (shelfGain)) for (auto& ob : outs) ob.shelf.setParam (EqShelving::gain, p.shelfGain);
    if (CH (shelfMode)) for (auto& ob : outs) ob.shelf.setParam (EqShelving::shelving, p.shelfMode);
    if (CH (shelfInLevel)) for (auto& ob : outs) ob.shelf.setParam (EqShelving::inputLevel, p.shelfInLevel);
    if (CH (gateOut)) for (auto& ob : outs) setGate (ob.gate, p.gateOut);
    if (CH (odAmount)) for (auto& ob : outs) ob.od.setParam (Overdrive::overdrive, p.odAmount);
    if (CH (compOut)) for (auto& ob : outs) setComp (ob.comp, p.compOut);
    if (CH (phRate)) for (auto& ob : outs) ob.ph.setParam (Phaser::rate, p.phRate);
    if (CH (phLfo)) for (auto& ob : outs) ob.ph.setParam (Phaser::lfo, p.phLfo);
    if (CH (phCenter)) for (auto& ob : outs) ob.ph.setParam (Phaser::centerFreq, p.phCenter);
    if (CH (phFeedback)) for (auto& ob : outs) ob.ph.setParam (Phaser::feedback, p.phFeedback);
    if (CH (phPeaks)) for (auto& ob : outs) ob.ph.setParam (Phaser::peaks, p.phPeaks);
    if (CH (phSpread)) for (auto& ob : outs) ob.ph.setParam (Phaser::spread, p.phSpread);
    if (CH (phDepth)) for (auto& ob : outs) ob.ph.setParam (Phaser::depth, p.phDepth);
    if (CH (phInLevel)) for (auto& ob : outs) ob.ph.setParam (Phaser::inputLevel, p.phInLevel);
    if (CH (chDetune)) for (auto& ob : outs) ob.ch.setParam (StereoChorus::detune, p.chDetune);
    if (CH (chAmount)) for (auto& ob : outs) ob.ch.setParam (StereoChorus::amount, p.chAmount);
    if (CH (pgGain)) pg.set (p.pgGain);
    if (CH (outLevel)) outLevelWord = synth_tables::kOutLevel[std::clamp (p.outLevel, 0, 127)];

    // Blocks added for the exact presets
    if (CH (vphRate)) vph.setParam (Phaser::rate, p.vphRate);
    if (CH (vphLfo)) vph.setParam (Phaser::lfo, p.vphLfo);
    if (CH (vphCenter)) vph.setParam (Phaser::centerFreq, p.vphCenter);
    if (CH (vphFeedback)) vph.setParam (Phaser::feedback, p.vphFeedback);
    if (CH (vphPeaks)) vph.setParam (Phaser::peaks, p.vphPeaks);
    if (CH (vphSpread)) vph.setParam (Phaser::spread, p.vphSpread);
    if (CH (vphDepth)) vph.setParam (Phaser::depth, p.vphDepth);
    if (CH (vphInLevel)) vph.setParam (Phaser::inputLevel, p.vphInLevel);
    if (CH (phCfMod.amount)) for (auto& ob : outs) ob.ph.setParam (Phaser::cfMod, p.phCfMod.amount);
    if (CH (phSpreadMod.amount)) for (auto& ob : outs) ob.ph.setParam (Phaser::spreadMod, p.phSpreadMod.amount);
    if (CH (panPan)) pan.setParam (Pan::pan, p.panPan);
    if (CH (panMod.amount)) pan.setParam (Pan::panMod, p.panMod.amount);
    for (int k = 0; k < 2; ++k)
    {
        const auto& l = p.olfo[static_cast<std::size_t> (k)];
        const auto& ol = o.olfo[static_cast<std::size_t> (k)];
        if (force || l.rate != ol.rate)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::rate, l.rate);
            for (auto& ob : outs) ob.olfoC[k].setParam (LfoC::Param::rate, l.rate);
            for (auto& ob : outs) ob.olfoS[k].setParam (LfoSlave::Param::rate, l.rate);
        }
        if (force || l.range != ol.range)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::range, l.range);
            for (auto& ob : outs) ob.olfoC[k].setParam (LfoC::Param::range, l.range);
        }
        if (force || l.wave != ol.wave)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::waveform, l.wave);
            for (auto& ob : outs) ob.olfoC[k].setParam (LfoC::Param::waveform, l.wave);
            for (auto& ob : outs) ob.olfoS[k].setParam (LfoSlave::Param::waveform, l.wave);
        }
        if (force || l.phase != ol.phase)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::phase, l.phase);
            for (auto& ob : outs) ob.olfoS[k].setParam (LfoSlave::Param::phase, l.phase);
        }
        if (force || l.rateMod.amount != ol.rateMod.amount)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::rateMod, l.rateMod.amount);
            for (auto& ob : outs) ob.olfoC[k].setParam (LfoC::Param::rateMod, l.rateMod.amount);
        }
        if (force || l.mono != ol.mono)
        {
            for (auto& ob : outs) ob.olfoA[k].setParam (LfoA::Param::mono, l.mono);
            for (auto& ob : outs) ob.olfoC[k].setParam (LfoC::Param::mono, l.mono);
        }
    }
    if (CH (ringDepth)) ring.setParam (RingMod::depth, p.ringDepth);
    if (CH (ringDepthMod.amount)) ring.setParam (RingMod::depthMod, p.ringDepthMod.amount);
    if (CH (ringEfAttack) || CH (ringEfRelease)) ringEf.setParams (p.ringEfAttack, p.ringEfRelease);
    if (CH (ringOscCoarse)) for (auto& ob : outs) ob.ringOsc.setParam (OscC::Param::coarse, p.ringOscCoarse);
    if (CH (ringOscFine)) for (auto& ob : outs) ob.ringOsc.setParam (OscC::Param::fine, p.ringOscFine);
    if (CH (ringOscKbt)) for (auto& ob : outs) ob.ringOsc.setParam (OscC::Param::kbt, p.ringOscKbt);
    if (CH (ringOscPitch.amount)) for (auto& ob : outs) ob.ringOsc.setParam (OscC::Param::pma, p.ringOscPitch.amount);
    if (CH (ringPan)) ringPan.setParam (Pan::pan, p.ringPan);
    if (CH (ringPanMod.amount)) ringPan.setParam (Pan::panMod, p.ringPanMod.amount);
    if (CH (ringOutLevel)) ringLevelWord = synth_tables::kOutLevel[std::clamp (p.ringOutLevel, 0, 127)];
    if (CH (ptrkAttack) || CH (ptrkRelease)) ptrkEf.setParams (p.ptrkAttack, p.ptrkRelease);
    if (CH (ptrkGain)) ptrkGain.set (p.ptrkGain);
    if (CH (ptrkRange)) ptrkPg.setRange (p.ptrkRange);
    if (CH (ptrkSmooth)) ptrkSm.setTime (p.ptrkSmooth);
    // P2 blocks
    if (CH (foldWrap)) fold.setParam (WaveWrap::wrap, p.foldWrap);
    if (CH (foldSelfMod)) fold.setParam (WaveWrap::wrapMod, p.foldSelfMod);
    for (auto& v : voice)
    {
        if (CH (nkeyAttack)) v.nkeyExp.setParam (Expander::attack, p.nkeyAttack);
        if (CH (nkeyRelease)) v.nkeyExp.setParam (Expander::release, p.nkeyRelease);
        if (CH (nkeyThreshold)) v.nkeyExp.setParam (Expander::threshold, p.nkeyThreshold);
        if (CH (nkeyRatio)) v.nkeyExp.setParam (Expander::ratio, p.nkeyRatio);
        if (CH (nkeyGate)) v.nkeyExp.setParam (Expander::gate, p.nkeyGate);
        if (CH (nkeyHold)) v.nkeyExp.setParam (Expander::gateHold, p.nkeyHold);
        if (force) v.nkeyExp.setParam (Expander::scActive, 1);
        if (CH (nkeyFilterMode)) v.nkeyF.setParam (FilterE::type, p.nkeyFilterMode);
        if (CH (nkeyFilterGc)) v.nkeyF.setParam (FilterE::gainComp, p.nkeyFilterGc);
        if (CH (nkeyFilterFreq)) v.nkeyF.setParam (FilterE::frequency, p.nkeyFilterFreq);
        if (CH (nkeyFilterKbt)) v.nkeyF.setParam (FilterE::kbt, p.nkeyFilterKbt);
        if (CH (nkeyFilterRes)) v.nkeyF.setParam (FilterE::resonance, p.nkeyFilterRes);
        if (CH (nkeyFilterSlope)) v.nkeyF.setParam (FilterE::slope, p.nkeyFilterSlope);
        if (CH (vdivAFreq)) v.vdivF[0].setParam (FilterD::frequency, p.vdivAFreq);
        if (CH (vdivAKbt)) v.vdivF[0].setParam (FilterD::kbt, p.vdivAKbt);
        if (CH (vdivARes)) v.vdivF[0].setParam (FilterD::resonance, p.vdivARes);
        if (CH (vdivAFm.amount)) v.vdivF[0].setParam (FilterD::freqMod, p.vdivAFm.amount);
        if (CH (vdivBFreq)) v.vdivF[1].setParam (FilterD::frequency, p.vdivBFreq);
        if (CH (vdivBKbt)) v.vdivF[1].setParam (FilterD::kbt, p.vdivBKbt);
        if (CH (vdivBRes)) v.vdivF[1].setParam (FilterD::resonance, p.vdivBRes);
        if (CH (vdivBFm.amount)) v.vdivF[1].setParam (FilterD::freqMod, p.vdivBFm.amount);
    }
    if (CH (vdivTrimFreq)) vdivTrim.setParam (FilterC::frequency, p.vdivTrimFreq);
    if (CH (vdivTrimRes)) vdivTrim.setParam (FilterC::resonance, p.vdivTrimRes);
    if (CH (vdivTrimGc)) vdivTrim.setParam (FilterC::gainComp, p.vdivTrimGc);
    if (CH (vdivDivA)) vdivDiv[0].setDivider (p.vdivDivA);
    if (CH (vdivDivB)) vdivDiv[1].setDivider (p.vdivDivB);
    // Candidate blocks
    if (CH (omixLevelDry)) omix.setParam (Mixer3::level1, p.omixLevelDry);
    if (CH (omixLevelL)) omix.setParam (Mixer3::level2, p.omixLevelL);
    if (CH (omixLevelR)) omix.setParam (Mixer3::level3, p.omixLevelR);
    if (CH (spkShift)) spkGc.setShift (p.spkShift);
    for (int k = 0; k < 3; ++k)
        if (CH (fbLevel[static_cast<std::size_t> (k)]))
            fbMix.setParam (static_cast<Mixer3::Param> (k), p.fbLevel[static_cast<std::size_t> (k)]);
    if (CH (fbLevelHp)) fbOut.setParam (Mixer3::level1, p.fbLevelHp);
    if (CH (fbLevelBp)) fbOut.setParam (Mixer3::level2, p.fbLevelBp);
    if (CH (fbLevelLp)) fbOut.setParam (Mixer3::level3, p.fbLevelLp);
    for (int k = 0; k < 2; ++k)
    {
        const auto u = static_cast<std::size_t> (k);
        if (CH (dryHpFreq[u])) for (auto& ob : outs) ob.dryHp[k].setParam (FilterC::frequency, p.dryHpFreq[u]);
        if (CH (dryHpRes[u])) for (auto& ob : outs) ob.dryHp[k].setParam (FilterC::resonance, p.dryHpRes[u]);
        if (CH (dryHpGc[u])) for (auto& ob : outs) ob.dryHp[k].setParam (FilterC::gainComp, p.dryHpGc[u]);
    }
    if (CH (dryGain)) dryGainProc.set (p.dryGain);
    if (CH (dryVowelL)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::vowel1, p.dryVowelL);
    if (CH (dryVowelM)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::vowel2, p.dryVowelM);
    if (CH (dryVowelR)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::vowel3, p.dryVowelR);
    if (CH (dryVowelIn)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::level, p.dryVowelIn);
    if (CH (dryVowelSel)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::navigator, p.dryVowelSel);
    if (CH (dryVowelNav.amount)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::navMod, p.dryVowelNav.amount);
    if (CH (dryVowelFreq)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::frequency, p.dryVowelFreq);
    if (CH (dryVowelFm.amount)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::freqMod, p.dryVowelFm.amount);
    if (CH (dryVowelRes)) for (auto& ob : outs) ob.dryVowel.setParam (VocalFilter::resonance, p.dryVowelRes);
    if (CH (dryEnv)) for (auto& ob : outs) setEnv (ob.dryEnv, p.dryEnv);
    if (CH (ofcFreq)) for (auto& ob : outs) ob.ofcF.setParam (FilterC::frequency, p.ofcFreq);
    if (CH (ofcRes)) for (auto& ob : outs) ob.ofcF.setParam (FilterC::resonance, p.ofcRes);
    if (CH (ofcGc)) for (auto& ob : outs) ob.ofcF.setParam (FilterC::gainComp, p.ofcGc);
    if (CH (ofcLevelHp)) ofcMix.setParam (Mixer3::level1, p.ofcLevelHp);
    if (CH (ofcLevelBp)) ofcMix.setParam (Mixer3::level2, p.ofcLevelBp);
    if (CH (ofcLevelLp)) ofcMix.setParam (Mixer3::level3, p.ofcLevelLp);
    if (CH (polyLevelL)) polyMix.setParam (Mixer3::level1, p.polyLevelL);
    if (CH (polyLevelR)) polyMix.setParam (Mixer3::level2, p.polyLevelR);
    if (force) polyMix.setParam (Mixer3::level3, 0);
    for (auto& v : voice)
    {
        if (CH (noiseHpFreq)) v.noiseHp.setParam (FilterB::frequency, p.noiseHpFreq);
        if (CH (spkFreq)) v.spkF.setParam (FilterD::frequency, p.spkFreq);
        if (CH (spkKbt)) v.spkF.setParam (FilterD::kbt, p.spkKbt);
        if (CH (spkRes)) v.spkF.setParam (FilterD::resonance, p.spkRes);
        if (CH (spkFm.amount)) v.spkF.setParam (FilterD::freqMod, p.spkFm.amount);
        if (CH (cswLevel)) v.csw.setLevel (p.cswLevel);
        for (int k = 0; k < 2; ++k)
            if (CH (oscTimbre[static_cast<std::size_t> (k)]))
                v.fo[k].setParam (FormantOsc::Param::timbre, p.oscTimbre[static_cast<std::size_t> (k)]);
        for (int k = 0; k < 3; ++k)
        {
            const auto u = static_cast<std::size_t> (k);
            if (CH (fbFreq[u])) v.fbC[k].setParam (FilterC::frequency, p.fbFreq[u]);
            if (CH (fbRes[u])) v.fbC[k].setParam (FilterC::resonance, p.fbRes[u]);
            if (CH (fbGc[u])) v.fbC[k].setParam (FilterC::gainComp, p.fbGc[u]);
        }
        if (CH (fbDFreq)) v.fbD.setParam (FilterD::frequency, p.fbDFreq);
        if (CH (fbDKbt)) v.fbD.setParam (FilterD::kbt, p.fbDKbt);
        if (CH (fbDRes)) v.fbD.setParam (FilterD::resonance, p.fbDRes);
        if (force) v.fbD.setParam (FilterD::freqMod, 0);
    }

    applyArchiveParams (p, force); // web archive candidates (chain_archive.cpp)
    applyMoreParams (p, force);    // later candidates (chain_more.cpp)

    const bool kindsChanged = ! force && (p.lfo[0].slaveKind != o.lfo[0].slaveKind || p.lfo[1].slaveKind != o.lfo[1].slaveKind
                                          || p.olfo[0].slaveKind != o.olfo[0].slaveKind
                                          || p.olfo[1].slaveKind != o.olfo[1].slaveKind);
#undef CH
    cur = p;
    if (kindsChanged)
        setLfoKinds();
    rampAfterApply (force);
}

void Chain::reset (uint32_t seed) noexcept
{
    // Module states as after a patch load.
    for (auto& v : voice)
    {
        v.fE.reset();
        v.fF.reset();
        v.fC.reset();
        v.fD.reset();
        v.fV.reset();
        v.fB.reset();
        v.shelf.reset();
        v.vca.reset();
        v.menv.reset();
        v.post.reset();
        v.vcaM.reset();
        v.drum.reset();
        v.nkeyF.reset();
        v.nkeyExp.reset();
        v.vdivF[0].reset();
        v.vdivF[1].reset();
        v.noiseHp.reset();
        v.spkSh.reset();
        v.spkF.reset();
        v.spkInv = 0;
        v.csw.reset();
        for (auto& f : v.fbC)
            f.reset();
        v.fbD.reset();
        v.portA.reset();
        v.portB.reset();
        v.syn.reset();
        for (auto& s : v.mosc)
            s = MasterOsc {};
        v.lfoOut[0] = v.lfoOut[1] = v.menvOut = v.vcaOut = v.postOut = v.portOut = 0;
        v.slv[0] = v.slv[1] = 0;
    }
    vfB.reset();
    vfD.reset();
    eq.reset();
    gateIn.reset();
    compIn.reset();
    vef.reset();
    uvLpF.reset();
    uvHpF.reset();
    uvLpEf.reset();
    uvHpEf.reset();
    ana.reset();
    sharedSyn.reset();
    postShared.reset();
    for (auto& ob : outs)
    {
        ob.vca.reset();
        ob.shelf.reset();
        ob.gate.reset();
        ob.od.reset();
        ob.comp.reset();
        ob.ph.reset();
        ob.env = ob.olfoOut[0] = ob.olfoOut[1] = ob.olfoSlv[0] = ob.olfoSlv[1] = 0;
        ob.dryHp[0].reset();
        ob.dryHp[1].reset();
        ob.dryVowel.reset();
        ob.dryEnv.reset();
        ob.dryEnvOut = 0;
        ob.ofcF.reset();
    }
    vph.reset();
    ringEf.reset();
    ptrkEf.reset();
    ptrkSm.reset();
    vdivTrim.reset();
    vdivDiv[0].reset();
    vdivDiv[1].reset();
    alloc.reset (cur.midiStartKey.data()); // unplayed voices: the patch's start keys
    commonAlloc.reset();

    // Random start values from the Nord's LCG, in a fixed order. Osc 1
    // first, so that the first 32 values are the oscillator phases as in CarrierSynth.
    uint32_t x = seed;
    auto next = [&x] { return x = CarrierSynth::lcgNext (x); };
    for (auto& v : voice)
    {
        const Word ph1 = CarrierSynth::phaseFromLcg (next());
        v.oscA[0].reset (ph1);
        v.oscB[0].reset (ph1);
        v.spec[0].reset (ph1);
        v.fo[0].reset (ph1);
    }
    for (auto& v : voice)
    {
        const Word ph2 = CarrierSynth::phaseFromLcg (next());
        v.oscA[1].reset (ph2);
        v.oscB[1].reset (ph2);
        v.spec[1].reset (ph2);
        v.fo[1].reset (ph2);
    }
    for (auto& v : voice)
        for (int j = 0; j < 3; ++j)
        {
            const Word phs = CarrierSynth::phaseFromLcg (next());
            v.slvC[j].reset (phs);
            v.slvB[j].reset (phs);
            v.slvE[j].reset (phs);
        }
    for (auto& v : voice)
    {
        v.noise.reset (next() & 0xffffff);
        v.uvNoise.reset (next() & 0xffffff);
    }
    for (auto& v : voice)
        for (int k = 0; k < 2; ++k)
        {
            const Word phl = CarrierSynth::phaseFromLcg (next());
            const Word start = cur.lfo[static_cast<std::size_t> (k)].mono != 0 ? 0 : phl;
            v.lfoStart[k] = start;
            v.lfoA[k].reset (start);
        }
    modNoise[0].reset (next() & 0xffffff);
    modNoise[1].reset (next() & 0xffffff);
    // Output section k: chorus phase, the two output LFO phases, the ring OscC phase.
    auto outStart = [&] (OutBlocks& ob, uint32_t chorusWord) {
        ob.ch.reset ((chorusWord >> 8) & 0xffffff);
        for (int k = 0; k < 2; ++k)
        {
            const Word phl = CarrierSynth::phaseFromLcg (next());
            ob.olfoStart[k] = cur.olfo[static_cast<std::size_t> (k)].mono != 0 ? 0 : phl;
            ob.olfoA[k].reset (ob.olfoStart[k]);
            ob.olfoC[k].reset (ob.olfoStart[k]);
        }
        ob.ringOsc.reset (CarrierSynth::phaseFromLcg (next()));
    };
    // Section 0; its values were appended for the exact-preset blocks after the chorus
    // phase, so the values above do not move.
    outStart (outs[0], next());
    for (auto& v : voice)
    {
        Word phs[OscSineBank::partials] {};
        for (auto& w : phs)
            w = CarrierSynth::phaseFromLcg (next());
        v.sbank.reset (phs);
    }
    // Sections 1..15 (per-voice synthesis): appended after everything else.
    for (int k = 1; k < numOuts; ++k)
        outStart (outs[static_cast<std::size_t> (k)], next());
    // Web archive candidates: the slave 4 phase per voice, appended.
    for (auto& v : voice)
    {
        const Word phs = CarrierSynth::phaseFromLcg (next());
        v.slvC[3].reset (phs);
        v.slvB[3].reset (phs);
    }
    // Later candidates: the C14 carrier chorus phase per voice, appended.
    for (auto& v : voice)
        v.cch.reset ((next() >> 8) & 0xffffff);
    resetArchive();
    resetMore();
    setLfoKinds(); // slave LFOs: kind, then the start phase

    applyParams (cur, true);

    busPrev = 0;
    vefAudio = vefCtl = uvCtl = postSharedOut = 0;
    ringEfOut = ptrkOut = voiceIn = 0;
    voiceB2 = vdivTrimOut = vdivDivOut[0] = vdivDivOut[1] = 0;
    wetPrev = 0;
    n = 0;
    phase = 0;
}

Word Chain::noteSignal (int v) const noexcept
{
    const int octave = (std::clamp (cur.midiOctaveShift, 0, 4) - 2) * 12 * 0x8000;
    return OscA::noteSignal (alloc.key (v), alloc.bendOffset() + octave);
}

Word Chain::routeValue (const Route& r, const Voice& v) const noexcept
{
    switch (r.src)
    {
        case pv::srcLfo1: return v.lfoOut[0];
        case pv::srcLfo2: return v.lfoOut[1];
        case pv::srcVoiceEnv: return vefAudio;
        case pv::srcModEnv: return v.menvOut;
        case pv::srcVcaEnv: return v.vcaOut;
        case pv::srcOutEnv: return outOf (v).env;
        case pv::srcPortamento: return v.portOut;
        case pv::srcConst: return constWord (r);
        case pv::srcOutLfo1: return outOf (v).olfoOut[0];
        case pv::srcOutLfo2: return outOf (v).olfoOut[1];
        case pv::srcRingEnv: return ringEfOut;
        case pv::srcPitchTrack: return ptrkOut;
        case pv::srcVoiceIn: return voiceIn;
        case pv::srcVoicePitch: return vptOut;
        case pv::srcVoiceEnvSmooth: return vsmOut; // later candidates
        default: return 0;
    }
}

const Chain::OutBlocks& Chain::outOf (const Voice& v) const noexcept
{
    if (cur.archSynthesis == pv::synthShared)
        return outs[0];
    const auto i = static_cast<std::size_t> (&v - voice.data());
    return outs[i < outs.size() ? i : 0];
}

void Chain::tickOutputLfos() noexcept
{
    // Per output section; output LFO 1 first: a slave LFO 2 reads LFO 1's Slv word of the
    // same tick.
    const int sections = cur.archSynthesis == pv::synthShared ? 1 : numVoices;
    for (int i = 0; i < sections; ++i)
    {
        OutBlocks& ob = outs[static_cast<std::size_t> (i)];
        for (int k = 0; k < 2; ++k)
        {
            const auto& l = cur.olfo[static_cast<std::size_t> (k)];
            const Word rateIn = routeValue (l.rateMod, voice[static_cast<std::size_t> (i)]);
            switch (l.type)
            {
                case pv::olfoLfoA:
                    ob.olfoOut[k] = ob.olfoA[k].tick (rateIn, 0, 0);
                    ob.olfoSlv[k] = ob.olfoA[k].slv();
                    break;
                case pv::olfoLfoC:
                    ob.olfoOut[k] = ob.olfoC[k].tick (rateIn);
                    ob.olfoSlv[k] = ob.olfoC[k].slv();
                    break;
                case pv::olfoSlave:
                    ob.olfoOut[k] = ob.olfoS[k].tick (k == 1 && l.master == 1 ? ob.olfoSlv[0] : LfoSlave::defaultMaster, 0);
                    ob.olfoSlv[k] = 0;
                    break;
                default: break;
            }
        }
    }
}

void Chain::controlTick() noexcept
{
    // Runs between the block counter 4 sample and the next one.
    vefCtl = vef.value();
    if (cur.vsmOn != 0)
        vsmOut = vsmSm.tick (Amplifier::apply (vefCtl, vsmAmpW)); // later candidates: the smoothed voice envelope
    // Blocks added for further presets.
    tickOutputLfos();
    if (cur.ptrkOn != 0)
        ptrkOut = ptrkSm.tick (ptrkPg.tick (ptrkGain.process (ptrkEf.value())));
    if (cur.vuvOn != 0)
        uvCtl = CompareAB::tick (uvHpEf.value(), uvLpEf.value()); // high (noise) when HP env >= LP env
    if (cur.vdivOn != 0)
        for (int k = 0; k < 2; ++k)
            vdivDivOut[k] = vdivDiv[k].tick (vdivTrimOut); // C10: clock = the trim filter's last output
    if (cur.vptOn != 0)
        vptOut = vptPort.tick (vptEf.value()); // voice level path (web archive candidates)
    // The common area's Keyboard gate: its single voice with the mono rules,
    // read once per tick like the voice gates.
    const Word commonGate = commonAlloc.tickGate (0);
    const Word vefGate = vefCtl > 0 ? gateHigh : 0;
    const bool shared = cur.archSynthesis == pv::synthShared;
    // The keyboard gates as the envelopes see them at this tick, once per voice.
    std::array<Word, maxVoices> gates {};
    for (int i = 0; i < numVoices; ++i)
        gates[static_cast<std::size_t> (i)] = alloc.tickGate (i);
    if (cur.outvcaOn != 0)
    {
        // O4 per output section: the voice's keyboard gate in per-voice synthesis (poly
        // area), any key held in shared synthesis (common area, an assumption).
        const int sections = shared ? 1 : numVoices;
        for (int i = 0; i < sections; ++i)
        {
            const Word kg = shared ? commonGate : gates[static_cast<std::size_t> (i)];
            auto& ob = outs[static_cast<std::size_t> (i)];
            ob.env = ob.vca.tick (cur.outvcaGate == pv::gateVoiceEnv ? vefGate : kg);
        }
    }
    if (cur.dryEnvOn != 0)
    {
        // Candidate blocks: the dry path's ADSR per output section, with the gate of O4.
        const int sections = shared ? 1 : numVoices;
        for (int i = 0; i < sections; ++i)
        {
            auto& ob = outs[static_cast<std::size_t> (i)];
            ob.dryEnvOut = ob.dryEnv.tick (shared ? commonGate : gates[static_cast<std::size_t> (i)]);
        }
    }
    // O1 on the output (after O3, O13 or before O2) or after the synthesis
    const bool postAfterShelf = cur.postPosition != pv::postAfterSynth;
    if (shared && cur.postOn != 0 && ! postAfterShelf)
        postSharedOut = postShared.tick (commonGate);

    for (int i = 0; i < numVoices; ++i)
    {
        Voice& v = voice[static_cast<std::size_t> (i)];
        const Word g = gates[static_cast<std::size_t> (i)];
        const Word note = noteSignal (i);
        if (cur.portMode == pv::portA)
            v.portOut = v.portA.tick (note);
        else if (cur.portMode == pv::portB)
            v.portOut = v.portB.tick (note, alloc.gate (i) ? gateHigh : 0);
        for (int k = 0; k < 2; ++k)
        {
            const auto& l = cur.lfo[static_cast<std::size_t> (k)];
            if (l.on == 0)
                continue;
            const Word rst = l.resetOnGate != 0 ? g : 0;
            Word y = l.mode == pv::lfoSlave ? v.lfoS[k].tick (lfoMaster (l, v), rst) : v.lfoA[k].tick (0, 0, rst);
            if (l.unipolar != 0)
                y = Diode::process (y, 2);
            v.lfoOut[k] = y;
        }
        if (cur.menvOn != 0)
            v.menvOut = v.menv.tick (g);
        if (cur.vcaOn != 0)
        {
            const Word vg = cur.vcaGate == pv::gateVoiceEnv ? vefGate : g;
            v.vcaOut = cur.vcaModule == pv::envModEnv     ? v.vcaM.tick (vg)
                       : cur.vcaModule == pv::envSmoothGate ? v.vcaSm.tick (vg) // later candidates
                                                            : v.vca.tick (vg);
        }
        if (cur.drumOn != 0)
            v.drum.controlTick (g, DrumSynth::velUnpatched, note);
        if (cur.spkOn != 0)
            v.spkInv = LogicInv::tick (v.spkSh.value()); // C11: the S&H output of the last sample
        if (cur.subOn != 0)
            for (int k = 0; k < 2; ++k)
                v.subInv[k] = LogicInv::tick (v.subSh[k].value()); // C13: the toggles' last outputs
        if (! shared && cur.postOn != 0)
            v.postOut = v.post.tick (g); // O1 per voice, after the synthesis or after O3
    }
    // O1 on the output in shared synthesis (after O3, or a candidate position): one
    // envelope with the common area's gate.
    if (shared && cur.postOn != 0 && postAfterShelf)
        postSharedOut = postShared.tick (commonGate);
}

Word Chain::voiceCarrier (int i) noexcept
{
    Voice& v = voice[static_cast<std::size_t> (i)];
    const Word note = noteSignal (i);
    const bool tick = phase == 0;
    Word src[pv::numCarrierSources] {};

    const OscParams* oscs[2] = { &cur.osc1, &cur.osc2 };
    for (int k = 0; k < 2; ++k)
    {
        const OscParams& q = *oscs[k];
        switch (q.type)
        {
            case pv::oscMaster:
                if (tick)
                    v.mosc[k].controlTick (note, routeValue (q.pitch1, v), routeValue (q.pitch2, v));
                v.slv[k] = v.mosc[k].slv();
                break;
            case pv::oscA:
                src[k] = v.oscA[k].processSample (note, routeValue (q.pitch1, v), routeValue (q.pitch2, v),
                                                  routeValue (q.pwm, v), routeValue (q.sync, v), 0);
                v.slv[k] = v.oscA[k].slv();
                break;
            case pv::oscB:
                if (tick)
                    v.oscB[k].controlTick (note, routeValue (q.pitch1, v), routeValue (q.pitch2, v), routeValue (q.pwm, v));
                src[k] = v.oscB[k].processSample (0);
                v.slv[k] = v.oscB[k].slv();
                break;
            case pv::oscSpectral:
                if (tick)
                    v.spec[k].controlTick (note, routeValue (q.pitch1, v), routeValue (q.pitch2, v), 0);
                src[k] = v.spec[k].processSample (0);
                v.slv[k] = v.spec[k].slv();
                break;
            case pv::oscFormant: // candidate presets: the control part runs as MasterOsc's
                if (tick)
                    v.fo[k].controlTick (note, routeValue (q.pitch1, v), routeValue (q.pitch2, v), 0);
                src[k] = v.fo[k].processSample();
                v.slv[k] = v.fo[k].slv();
                break;
            default: v.slv[k] = 0; break;
        }
    }
    for (int j = 0; j < 3; ++j)
    {
        const auto& q = cur.slv[static_cast<std::size_t> (j)];
        const Word mst = slaveMaster (q, v);
        if (q.type == pv::slvSaw)
            src[2 + j] = v.slvC[j].processSample (mst, routeValue (q.fma, v));
        else if (q.type == pv::slvPulse)
            src[2 + j] = v.slvB[j].processSample (mst, routeValue (q.pwm, v));
        else if (q.type == pv::slvSine)
            src[2 + j] = v.slvE[j].processSample (mst, 0);
    }
    if (cur.slv4.type == pv::slvSaw) // slave 4 (web archive candidates)
        src[pv::csrcSlv4] = v.slvC[3].processSample (slaveMaster (cur.slv4, v), routeValue (cur.slv4.fma, v));
    else if (cur.slv4.type == pv::slvPulse)
        src[pv::csrcSlv4] = v.slvB[3].processSample (slaveMaster (cur.slv4, v), routeValue (cur.slv4.pwm, v));
    if (cur.noiseOn != 0)
    {
        src[pv::csrcNoise] = v.noise.processSample();
        if (cur.noiseHpOn != 0)
            src[pv::csrcNoise] = v.noiseHp.processSample (src[pv::csrcNoise]); // candidate: FilterB on the noise
        if (cur.nshelfOn != 0)
            src[pv::csrcNoise] = v.noiseShelf.processSample (src[pv::csrcNoise]); // later candidate: EqShelving
    }
    if (cur.spkOn != 0)
    {
        // C11 spike pulse: the toggle samples the LogicInv word on a rising trigger.
        const int t = cur.spkTrig;
        const Word sq = v.spkSh.processSample (t >= 0 && t < pv::numCarrierSources ? src[t] : 0, v.spkInv);
        const Word hp = v.spkF.processSample (sq, note, routeValue (cur.spkFm, v)).hp;
        src[pv::csrcSpike] = spkGc.processSample (hp, sq);
    }
    if (cur.subOn != 0)
    {
        // C13 sub-octave squares (later candidates): toggle A on the trigger source, toggle B
        // on toggle A's output of this sample, each through its LevAdd.
        const int t = cur.subTrig;
        const Word a = v.subSh[0].processSample (t >= 0 && t < pv::numCarrierSources ? src[t] : 0, v.subInv[0]);
        const Word b = v.subSh[1].processSample (a, v.subInv[1]);
        src[pv::csrcSubA] = subAdd[0].processSample (a);
        src[pv::csrcSubB] = subAdd[1].processSample (b);
    }
    if (cur.drumOn != 0)
        src[pv::csrcDrum] = v.drum.processSample();
    // P2 blocks: C9 noise key (the C2 noise gated by the filtered voice), C10 voice divider.
    if (cur.nkeyOn != 0)
    {
        const Word sc = v.nkeyF.processSample (voiceB2, note, 0, 0, 0);
        src[pv::csrcNoiseKey] = v.nkeyExp.processSample (src[pv::csrcNoise], 0, sc).left;
    }
    if (cur.vdivOn != 0)
    {
        src[pv::csrcDivA] = v.vdivF[0].processSample (vdivDivOut[0], note, routeValue (cur.vdivAFm, v)).lp;
        src[pv::csrcDivB] = v.vdivF[1].processSample (vdivDivOut[1], note, routeValue (cur.vdivBFm, v)).lp;
    }
    if (cur.sbOn != 0)
    {
        // Mix input: a source computed above in this sample (feed-forward).
        const int mi = cur.sbMixin;
        const Word mixin = mi >= 0 && mi < pv::csrcSineBank ? src[mi] : 0;
        src[pv::csrcSineBank] = v.sbank.processSample (v.slv[cur.sbMaster != 0 ? 1 : 0], mixin, routeValue (cur.sbSync, v));
    }

    Word s = 0;
    switch (cur.cmixType)
    {
        case pv::cmixMixer3:
        {
            Word in[3] {};
            for (int k = 0; k < 3; ++k)
            {
                const int c = cur.cmixSrc[static_cast<std::size_t> (k)];
                in[k] = c >= 0 && c < pv::numCarrierSources ? src[c] : 0;
            }
            s = cmix3.processSample (in[0], in[1], in[2]);
            break;
        }
        case pv::cmixMixer8:
        {
            Word in8[8] {};
            for (int k = 0; k < 8; ++k)
            {
                const int c = cur.cmix8Src[static_cast<std::size_t> (k)];
                in8[k] = c >= 0 && c < pv::numCarrierSources ? src[c] : 0;
            }
            s = cmix8.processSample (in8);
            break;
        }
        default:
            s = cur.cmixDirect >= 0 && cur.cmixDirect < pv::numCarrierSources ? src[cur.cmixDirect] : 0;
            break;
    }

    if (cur.cswOn != 0)
        s = v.csw.processSample (s); // C12: 4-1Switch after the mixer
    if (cur.vuvOn != 0)
    {
        const Word nz = v.uvNoise.processSample();
        const Word un = cur.vuvNoiseDirect != 0 ? nz : uvMix.processSample (nz, nz, nz);
        s = cur.vuvSwap != 0 ? uvXf.processSample (un, s, uvCtl) : uvXf.processSample (s, un, uvCtl);
    }
    if (cur.cchOn != 0)
    {
        // C14 carrier chorus (later candidates): its two outputs summed in a Mixer (3).
        const auto y = v.cch.processSample (s);
        s = cchMix.processSample (y.left, y.right, 0);
    }

    const bool vca = cur.vcaOn != 0;
    if (vca && cur.vcaPosition == pv::vcaBeforeFilter)
        s = carrierVca (s, v);
    switch (cur.cfType)
    {
        case pv::cfFilterE:
            s = v.fE.processSample (s, note, routeValue (cur.cfFm1, v), routeValue (cur.cfFm2, v), routeValue (cur.cfResMod, v));
            break;
        case pv::cfFilterF: s = v.fF.processSample (s, note, routeValue (cur.cfFm1, v), routeValue (cur.cfFm2, v)); break;
        case pv::cfFilterC: s = pick (v.fC.processSample (s), cur.cfMode); break;
        case pv::cfFilterD: s = pick (v.fD.processSample (s, note, routeValue (cur.cfFm1, v)), cur.cfMode); break;
        case pv::cfVowel: s = v.fV.processSample (s, routeValue (cur.cfVowelNav, v), routeValue (cur.cfVowelFm, v)); break;
        case pv::cfFilterB: s = v.fB.processSample (s); break;
        case pv::cfFormantBank:
        {
            // C4 formant bank: three FilterC bandpasses in parallel, a Mixer3, a FilterD
            // and a Mixer3 of its HP, BP and LP outputs.
            const Word b1 = v.fbC[0].processSample (s).bp;
            const Word b2 = v.fbC[1].processSample (s).bp;
            const Word b3 = v.fbC[2].processSample (s).bp;
            const auto d = v.fbD.processSample (fbMix.processSample (b1, b2, b3), note, 0);
            s = fbOut.processSample (d.hp, d.bp, d.lp);
            break;
        }
        default: break;
    }
    if (cur.shelfPosition == pv::shelfCarrier)
        s = v.shelf.processSample (s);
    if (vca && cur.vcaPosition != pv::vcaBeforeFilter)
        s = carrierVca (s, v);
    return s;
}

Word Chain::modSource (int s, Word nordL, Word nordR, Word n1, Word n2) const noexcept
{
    switch (s)
    {
        case pv::modSrcVoiceL: return nordL;
        case pv::modSrcVoiceR: return nordR;
        case pv::modSrcNoise1: return n1;
        case pv::modSrcNoise2: return n2;
        default: return 0;
    }
}

// One output section: O2 .. O10 and the autopan, the words before O11.
StereoWord Chain::outputChain (OutBlocks& ob, const Voice& v, Word postOut, Word x, Word processed, Word nordL) noexcept
{
    using namespace dsp24;
    if (cur.oeqOn != 0)
        x = ob.oeq.processSample (x); // later candidate: the output EqMid, first in the section
    if (cur.compOut.on != 0 && cur.compOutPosition == 1)
        x = ob.comp.processSample (x, 0).left; // candidate: O7 on the wet input of O2
    if (cur.postOn != 0 && cur.postPosition == pv::postBeforeDry)
        x = Adsr::vca (x, postOut); // candidate: O1 after it
    if (cur.ofcOn != 0)
    {
        const auto o = ob.ofcF.processSample (x); // candidate: O14 output FilterC, its three outputs mixed
        x = ofcMix.processSample (o.hp, o.bp, o.lp);
    }
    if (cur.dryMode != pv::dryOff)
    {
        // dryFilterE (web archive candidates): the section's own FilterE, KBT on its voice's note.
        const auto sec = static_cast<std::size_t> (&ob - outs.data());
        Word dry = cur.drySource == pv::dryProcessed ? processed
                   : cur.drySource == pv::dryFilterE
                       ? dryF[sec].processSample (nordL, noteSignal (static_cast<int> (sec)), 0, 0, 0)
                   : cur.drySource == pv::dryCarrier ? carIn[sec] // later candidates
                                                     : nordL;
        for (int k = 0; k < std::min (cur.dryHpStages, 2); ++k)
            dry = ob.dryHp[k].processSample (dry).hp; // candidate: FilterC highpasses on the dry path
        dry = dryGainProc.process (dry);
        if (cur.dryVowelOn != 0) // candidate: VocalFilter on the dry path
            dry = ob.dryVowel.processSample (dry, routeValue (cur.dryVowelNav, v), routeValue (cur.dryVowelFm, v));
        if (cur.dryEnvOn != 0)
            dry = Adsr::vca (dry, ob.dryEnvOut);
        const Word a = cur.dryWetFirst != 0 ? x : dry, b = cur.dryWetFirst != 0 ? dry : x;
        x = cur.dryMode == pv::dryXFade ? dryXf.processSample (a, b, routeValue (cur.dryXfMod, v))
                                        : dryMix.processSample (a, b, 0);
    }
    if (cur.oswOn != 0)
        x = ob.osw.processSample (x); // O16 (later candidates): the 1-4Switch's selected output
    if (cur.ogcOn != 0)
        x = ogc.processSample (x, routeValue (Route { .src = cur.ogcCtl }, v)); // then the GainControl
    if (cur.shelfPosition == pv::shelfOutput)
        x = ob.shelf.processSample (x);
    if (cur.postOn != 0 && cur.postPosition == pv::postAfterShelf)
        x = Adsr::vca (x, postOut);
    if (cur.outvcaOn != 0)
        x = Adsr::vca (x, ob.env);
    const bool gateOn = cur.gateOut.on != 0;
    if (gateOn && cur.gateOut.position == pv::gatePre)
        x = ob.gate.processSample (x, 0).left;
    if (cur.odOn != 0)
        x = ob.od.processSample (x, 0);
    if (cur.compOut.on != 0 && cur.compOutPosition == 0)
        x = ob.comp.processSample (x, 0).left;
    if (cur.phOn != 0)
        x = ob.ph.processSample (x, routeValue (cur.phCfMod, v), routeValue (cur.phSpreadMod, v));
    StereoWord y { x, x };
    if (cur.chOn != 0)
        y = ob.ch.processSample (x);
    if (gateOn && cur.gateOut.position == pv::gatePost)
        y = ob.gate.processSample (y.left, y.right);
    if (cur.omixOn != 0)
    {
        // O13 output mixer (candidate blocks): raw voice, left, right in one Mixer (3);
        // the chain is mono from here on. O1 after it when post.position says so.
        Word mx = omix.processSample (nordL, y.left, y.right);
        if (cur.postOn != 0 && cur.postPosition == pv::postAfterOmix)
            mx = Adsr::vca (mx, postOut);
        y = { mx, mx };
    }
    y.left = pg.process (y.left);
    y.right = pg.process (y.right);
    if (cur.panOn != 0)
        y = pan.processSample (y.left, routeValue (cur.panMod, v)); // mono in: the left channel
    return y;
}

StereoWord Chain::processSample (Word inL, Word inR) noexcept
{
    using namespace dsp24;
    inL = Vocoder::clampWord (inL);
    inR = Vocoder::clampWord (inR);

    // Parameter ramp: one pass per ramp tick (core/param_ramp.h), before the sample.
    if (ramp.due (n))
        ramp.pass (rampCur.data(), [this] (int id, Word w) { rampWrite (id, w); });

    // ---- Voice path (B2 .. B8) and the analysis ----
    const Word nordL = inL;
    const Word nordR = cur.ioVoiceInput == pv::voiceStereo ? inR : 0;
    Word m = 0;
    switch (cur.modMix)
    {
        case pv::modMixer3:
        {
            Word n1 = 0, n2 = 0;
            const auto& s = cur.modMixerSrc;
            if (s[0] == pv::modSrcNoise1 || s[1] == pv::modSrcNoise1 || s[2] == pv::modSrcNoise1)
                n1 = modNoise[0].processSample();
            if (s[0] == pv::modSrcNoise2 || s[1] == pv::modSrcNoise2 || s[2] == pv::modSrcNoise2)
                n2 = modNoise[1].processSample();
            m = modMix3.processSample (modSource (s[0], nordL, nordR, n1, n2), modSource (s[1], nordL, nordR, n1, n2),
                                       modSource (s[2], nordL, nordR, n1, n2));
            break;
        }
        case pv::modXFade: m = modXf.processSample (nordL, nordR, 0); break;
        default:
            m = modGainL.process (nordL);
            if (modGainR.on())
                m = satAdd (m, modGainR.process (nordR));
            break;
    }
    voiceB2 = m; // the B2 output (C9 noise key sidechain)
    if (cur.vgPosition == 0)
        m = vgGain.process (m);
    if (cur.vefTap == pv::vefAfterB3)
        vefAudio = vef.processSample (m);
    voiceIn = nordL;
    if (cur.vfType == pv::vfFilterB)
        m = vfB.processSample (m);
    else if (cur.vfType == pv::vfFilterD)
        m = pick (vfD.processSample (m, 0, 0), cur.vfOutD);
    else if (cur.vfType == pv::vfFilterF)
        m = vfF.processSample (m, noteSignal (0), 0, 0); // B4 FilterF, KBT on voice 0's note
    else if (cur.vfType == pv::vfFilterA)
        m = vfA.processSample (m); // B4 FilterA (later candidates)
    if (cur.ptrkOn != 0)
        ptrkEf.processSample (m); // pitch tracker: on the B4 output (Kurt Voco)
    if (cur.eqOn != 0)
        m = eq.processSample (m);
    if (cur.vgPosition != 0)
        m = vgGain.process (m); // candidate: B3 after B5 (Vocoder02)
    for (int k = 0; k < 2; ++k)
        if (cur.vshOn[static_cast<std::size_t> (k)] != 0)
            m = vsh[k].processSample (m); // B5b voice shelving (later candidates)
    if (cur.foldOn != 0)
        m = fold.processSample (m, m); // B6: WaveWrap with its mod input on its own input (Cylon)
    m = vgPost.process (m); // web archive candidates: gain after B5/B6 (unity by default)
    if (cur.vefTap == pv::vefAfterPostGain)
        vefAudio = vef.processSample (m);
    if (cur.vptOn != 0)
        vptEf.processSample (pick (vptF.processSample (nordL), cur.vptFilterOut)); // voice level path
    if (cur.vuvOn != 0)
    {
        uvLpEf.processSample (uvLpF.processSample (nordL));
        uvHpEf.processSample (uvHpF.processSample (nordL));
    }
    // B7/B8 link: the right channel carries the vocoder output of the previous sample
    // (the B7 default, no zero-delay loop).
    Word r = wetPrev;
    bool linked = false;
    if (cur.gateIn.on != 0)
    {
        const auto y = gateIn.processSample (m, cur.gateIn.link != 0 ? r : 0);
        m = y.left;
        if (cur.gateIn.link != 0)
        {
            r = y.right;
            linked = true;
        }
    }
    if (cur.compIn.on != 0)
    {
        const auto y = compIn.processSample (m, cur.compIn.link != 0 ? r : 0);
        m = y.left;
        if (cur.compIn.link != 0)
        {
            r = y.right;
            linked = true;
        }
    }
    const Word processed = m;
    if (cur.vdivOn != 0)
        vdivTrimOut = vdivTrim.processSample (processed).lp; // C10 trim filter, read by the ClkDivs at the tick
    if (cur.ringOn != 0)
        ringEfOut = ringEf.processSample (processed);
    if (cur.vphOn != 0)
        m = vph.processSample (m); // voice phaser before the analysis (syncVocoder)
    const bool latch = ana.processAudio (m);

    // ---- Carriers and synthesis ----
    const bool extUsed = carScR.on() || carMainL.on();
    Word ext = 0;
    if (carScR.on())
        ext = carScR.process (inR);
    if (carMainL.on())
        ext = satAdd (ext, carMainL.process (nordL));
    const bool synthOn = carSynth.on();
    const bool monitor = cur.vocMonitor != 0;
    const bool postSynth = cur.postOn != 0 && cur.postPosition == pv::postAfterSynth;
    Word wet = 0;
    std::array<Word, numOuts> wets {};
    if (cur.archSynthesis == pv::synthShared)
    {
        const Word polyIn = cur.voicePlus6 != 0 ? accToWord (asl (accFromWord (busPrev), 1)) : busPrev;
        Word bus = 0;
        if (synthOn)
            for (int i = 0; i < numVoices; ++i)
                bus = accToWord (mac (accFromWord (bus), carSynth.process (voiceCarrier (i)), voiceLevelWord));
        busPrev = bus;
        Word c = cur.polyMixOn != 0 ? polyMix.processSample (polyIn, polyIn, 0) : polyIn; // L = R
        if (extUsed)
            c = satAdd (c, ext);
        carIn[0] = c;
        Word y = sharedSyn.processAudio (c, latch);
        if (monitor)
            y = m;
        if (postSynth)
            y = Adsr::vca (y, postSharedOut);
        wet = y;
        wets[0] = y;
        if (latch)
        {
            ana.controlTick();
            sharedSyn.controlTick (ana);
        }
    }
    else
    {
        for (int i = 0; i < numVoices; ++i)
        {
            Voice& v = voice[static_cast<std::size_t> (i)];
            Word c = synthOn ? carSynth.process (voiceCarrier (i)) : 0;
            if (extUsed)
                c = satAdd (c, ext);
            carIn[static_cast<std::size_t> (i)] = c;
            Word y = v.syn.processAudio (c, latch);
            if (monitor)
                y = m;
            if (postSynth)
                y = Adsr::vca (y, v.postOut);
            wets[static_cast<std::size_t> (i)] = y;
            wet = satAdd (wet, y);
        }
        if (latch)
        {
            ana.controlTick();
            for (int i = 0; i < numVoices; ++i)
                voice[static_cast<std::size_t> (i)].syn.controlTick (ana);
        }
    }

    // ---- Output chain (O2 .. O11), one section per voice in per-voice synthesis ----
    // Each section adds into the bus through its 2Output Level (mac, saturated at each
    // store), voice by voice; the ring path's 2Output after the main one (order choice 10).
    const bool sharedOut = cur.archSynthesis == pv::synthShared;
    const int sections = sharedOut ? 1 : numVoices;
    StereoWord y { 0, 0 };
    for (int i = 0; i < sections; ++i)
    {
        OutBlocks& ob = outs[static_cast<std::size_t> (i)];
        const Voice& v = voice[static_cast<std::size_t> (i)];
        const Word x = linked ? r : wets[static_cast<std::size_t> (i)];
        const auto o = outputChain (ob, v, sharedOut ? postSharedOut : v.postOut, x, processed, nordL);
        y.left = accToWord (mac (accFromWord (y.left), o.left, outLevelWord));
        y.right = accToWord (mac (accFromWord (y.right), o.right, outLevelWord));
        if (cur.ringOn != 0)
        {
            // Ring path (2vocringmod): its 2Output adds into the bus after the main output.
            const Word osc = ob.ringOsc.processSample (noteSignal (i), routeValue (cur.ringOscPitch, v));
            const Word rr = ring.processSample (processed, osc, routeValue (cur.ringDepthMod, v));
            const auto pr = ringPan.processSample (rr, routeValue (cur.ringPanMod, v));
            y.left = accToWord (mac (accFromWord (y.left), pr.left, ringLevelWord));
            y.right = accToWord (mac (accFromWord (y.right), pr.right, ringLevelWord));
        }
    }

    wetPrev = wet;
    if (phase == 3) // block counter 4: the control code runs after this sample
        controlTick();
    ++n;
    phase = (phase + 1) & 3;
    return y;
}
} // namespace syd
