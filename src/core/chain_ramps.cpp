// The parameter ramp on the chain (core/param_ramp.h): which parameters of the chain's
// Nord modules the Nord ramps, with which shift, and where their words go.
//
// A slot is one ramp entry of the Nord: one parameter of one module (coarse and fine of
// an oscillator share the fine entry, as the Nord queues coarse as fine). A slot is active
// only when its module is in the patch (oscillator type, filter type, block on); an
// inactive slot follows its words at once. The slot order is fixed (the test vectors
// depend on it) and only decides the queue order of parameters that change in the same
// setPatch() call.
#include "core/chain.h"

#include "core/synth_tables.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace syd
{
const char* archiveRampSlotName (int a) noexcept; // chain_archive.cpp
const char* moreRampSlotName (int a) noexcept;    // chain_more.cpp
bool archiveMixerMorphWord (const Patch& p, int k, dsp24::Word& w) noexcept;

namespace
{
using dsp24::Word;

enum class K : uint8_t
{
    gain,      // a: gain stage (GainSel), b: stage
    modMix,    // a: input
    modXf,
    modNoise,  // a: noise 1/2
    vfB,
    vfDFreq,
    vfDRes,
    eqIn,
    gateInAtt,
    gateInRel,
    compInAtt,
    compInRel,
    vefAtt,
    vefRel,
    uvLp,
    uvHp,
    uvLpEfAtt,
    uvLpEfRel,
    uvHpEfAtt,
    uvHpEfRel,
    vocLevel,
    osc,       // a: oscillator, b: OscP
    slv,       // a: slave, b: SlvP
    sb,        // a: partial, b: 0 fine, 1 level
    noise,
    uvNoise,
    cmix3,     // a: input
    cmix8,     // a: input
    uvMix,     // a: input
    cf,        // a: CfP
    shelf,     // a: 0 freq, 1 gain, 2 input level
    drum,      // a: DrumSynth::Param
    lfo,       // a: LFO, b: 0 rate, 1 phase
    port,
    voiceLevel,
    dryXf,
    dryMix,    // a: 0 dry, 1 wet
    gateOutAtt,
    gateOutRel,
    od,
    compOutAtt,
    compOutRel,
    ph,        // a: PhP
    chDetune,
    chAmount,
    outLevel,
    vph,       // a: PhP
    pan,
    panMod,
    olfo,      // a: LFO, b: 0 rate, 1 phase, 2 rate mod
    ringDepth,
    ringDepthMod,
    ringEfAtt,
    ringEfRel,
    ringOscFine,
    ringOscPma,
    ringPan,
    ringPanMod,
    ringLevel,
    ptrkEfAtt,
    ptrkEfRel,
    ptrkSmooth,
    constant,  // a: route (routeList order)
    // Blocks B6, C9, C10
    fold,      // a: 0 Wrap gain, 1 Wrap MA
    nkeyExp,   // a: 0 attack, 1 release (per voice)
    nkeyF,     // a: 0 freq, 1 KBT, 2 resonance (per voice FilterE)
    vdivTrim,  // a: 0 freq, 1 resonance (FilterC)
    vdivF,     // a: FilterD A/B, b: 0 freq, 1 KBT, 2 resonance, 3 Freq MA (per voice)
    arc,       // a: web archive block slot (chain_archive.cpp)
    // Candidate blocks
    omix,      // a: O13 output mixer input 0 dry, 1 left, 2 right
    noiseHp,   // the FilterB on the C2 noise (per voice)
    spkF,      // a: C11 spike FilterD 0 freq, 1 KBT, 2 resonance, 3 Freq MA (per voice)
    csw,       // C12 4-1Switch level (per voice)
    polyMix,   // a: shared input Mixer (3) 0 L, 1 R
    fbC,       // a: formant bank FilterC 0..2, b: 0 freq, 1 resonance (per voice)
    fbD,       // a: formant bank FilterD 0 freq, 1 KBT, 2 resonance (per voice)
    fbMix,     // a: formant bank mixer level 0..2, then 3..5 the HP, BP, LP mixer
    dryHp,     // a: O2 dry highpass 0/1, b: 0 freq, 1 resonance
    dryVowel,  // a: 0 Level, 1 Navigator, 2 Frequency, 3 Resonance of the dry VocalFilter
    ofc,       // a: O14 FilterC 0 freq, 1 resonance
    ofcMix,    // a: O14 mixer level 0 HP, 1 BP, 2 LP
    more,      // a: slot of the later candidate blocks (chain_more.cpp)
};

enum GainSel { gModL, gModR, gVg, gCarSynth, gCarScR, gCarMainL, gPg, gPtrk, gDry, numGainSel };
enum OscP { oFine, oKbt, oPw, oPma1, oPma2, oPwma, oShape, numOscP };
enum SlvP { sFine, sPw, sPwma, numSlvP };
enum CfP { cFreq, cKbt, cRes, cFm1, cFm2, cResMod, cVLevel, cVNav, cVFreq, cVRes, numCfP };
enum PhP { pRate, pCfMod, pCenter, pSpreadMod, pFeedback, pSpread, pDepth, pInLevel, numPhP };

constexpr int numRoutes = 30;
constexpr DrumSynth::Param drumParams[] = {
    DrumSynth::Param::osc1Pitch, DrumSynth::Param::osc2Dtune, DrumSynth::Param::osc1Decay, DrumSynth::Param::osc2Decay,
    DrumSynth::Param::osc1Level, DrumSynth::Param::osc2Level, DrumSynth::Param::filtFreq,  DrumSynth::Param::filtRes,
    DrumSynth::Param::filtSwp,   DrumSynth::Param::filtDcy,   DrumSynth::Param::bendAmt,   DrumSynth::Param::bendDecay,
    DrumSynth::Param::click,     DrumSynth::Param::noise,
};

struct Slot
{
    K k;
    int8_t a = 0, b = 0;
};

struct Table
{
    std::array<Slot, 384> s {};
    int n = 0;
    constexpr void add (K k, int a = 0, int b = 0) { s[static_cast<std::size_t> (n++)] = { k, static_cast<int8_t> (a), static_cast<int8_t> (b) }; }
};

constexpr Table makeTable()
{
    Table t;
    for (int g = 0; g < numGainSel; ++g)
        for (int i = 0; i < GainStage::maxStages; ++i)
            t.add (K::gain, g, i);
    for (int i = 0; i < 3; ++i)
        t.add (K::modMix, i);
    t.add (K::modXf);
    t.add (K::modNoise, 0);
    t.add (K::modNoise, 1);
    t.add (K::vfB);
    t.add (K::vfDFreq);
    t.add (K::vfDRes);
    t.add (K::eqIn);
    t.add (K::gateInAtt);
    t.add (K::gateInRel);
    t.add (K::compInAtt);
    t.add (K::compInRel);
    t.add (K::vefAtt);
    t.add (K::vefRel);
    t.add (K::uvLp);
    t.add (K::uvHp);
    t.add (K::uvLpEfAtt);
    t.add (K::uvLpEfRel);
    t.add (K::uvHpEfAtt);
    t.add (K::uvHpEfRel);
    t.add (K::vocLevel);
    for (int k = 0; k < 2; ++k)
        for (int p = 0; p < numOscP; ++p)
            t.add (K::osc, k, p);
    for (int j = 0; j < 3; ++j)
        for (int p = 0; p < numSlvP; ++p)
            t.add (K::slv, j, p);
    for (int k = 0; k < 6; ++k)
    {
        t.add (K::sb, k, 0);
        t.add (K::sb, k, 1);
    }
    t.add (K::noise);
    t.add (K::uvNoise);
    for (int i = 0; i < 3; ++i)
        t.add (K::cmix3, i);
    for (int i = 0; i < 8; ++i)
        t.add (K::cmix8, i);
    for (int i = 0; i < 3; ++i)
        t.add (K::uvMix, i);
    for (int p = 0; p < numCfP; ++p)
        t.add (K::cf, p);
    for (int p = 0; p < 3; ++p)
        t.add (K::shelf, p);
    for (std::size_t i = 0; i < std::size (drumParams); ++i)
        t.add (K::drum, static_cast<int> (i));
    for (int k = 0; k < 2; ++k)
    {
        t.add (K::lfo, k, 0);
        t.add (K::lfo, k, 1);
    }
    t.add (K::port);
    t.add (K::voiceLevel);
    t.add (K::dryXf);
    t.add (K::dryMix, 0);
    t.add (K::dryMix, 1);
    t.add (K::gateOutAtt);
    t.add (K::gateOutRel);
    t.add (K::od);
    t.add (K::compOutAtt);
    t.add (K::compOutRel);
    for (int p = 0; p < numPhP; ++p)
        t.add (K::ph, p);
    t.add (K::chDetune);
    t.add (K::chAmount);
    t.add (K::outLevel);
    for (int p = 0; p < numPhP; ++p)
        if (p != pCfMod && p != pSpreadMod)
            t.add (K::vph, p);
    t.add (K::pan);
    t.add (K::panMod);
    for (int k = 0; k < 2; ++k)
        for (int p = 0; p < 3; ++p)
            t.add (K::olfo, k, p);
    t.add (K::ringDepth);
    t.add (K::ringDepthMod);
    t.add (K::ringEfAtt);
    t.add (K::ringEfRel);
    t.add (K::ringOscFine);
    t.add (K::ringOscPma);
    t.add (K::ringPan);
    t.add (K::ringPanMod);
    t.add (K::ringLevel);
    t.add (K::ptrkEfAtt);
    t.add (K::ptrkEfRel);
    t.add (K::ptrkSmooth);
    for (int r = 0; r < numRoutes; ++r)
        t.add (K::constant, r);
    t.add (K::fold, 0);
    t.add (K::fold, 1);
    t.add (K::nkeyExp, 0);
    t.add (K::nkeyExp, 1);
    for (int a = 0; a < 3; ++a)
        t.add (K::nkeyF, a);
    t.add (K::vdivTrim, 0);
    t.add (K::vdivTrim, 1);
    for (int k = 0; k < 2; ++k)
        for (int b = 0; b < 4; ++b)
            t.add (K::vdivF, k, b);
    for (int a = 0; a < Chain::archiveRampSlots; ++a) // web archive candidates
        t.add (K::arc, a);
    for (int a = 0; a < 3; ++a)
        t.add (K::omix, a);
    t.add (K::noiseHp);
    for (int a = 0; a < 4; ++a)
        t.add (K::spkF, a);
    t.add (K::csw);
    t.add (K::polyMix, 0);
    t.add (K::polyMix, 1);
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 2; ++b)
            t.add (K::fbC, a, b);
    for (int a = 0; a < 3; ++a)
        t.add (K::fbD, a);
    for (int a = 0; a < 6; ++a)
        t.add (K::fbMix, a);
    for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b)
            t.add (K::dryHp, a, b);
    for (int a = 0; a < 4; ++a)
        t.add (K::dryVowel, a);
    t.add (K::ofc, 0);
    t.add (K::ofc, 1);
    for (int a = 0; a < 3; ++a)
        t.add (K::ofcMix, a);
    for (int a = 0; a < Chain::moreRampSlots; ++a) // later candidate blocks
        t.add (K::more, a);
    return t;
}

constexpr Table table = makeTable();
static_assert (table.n <= 384);

const Slot& slotAt (int i) noexcept { return table.s[static_cast<std::size_t> (i)]; }

// The routes of the patch in a fixed order (Constant slots).
std::array<const Route*, numRoutes> routeList (const Patch& p) noexcept
{
    return { &p.osc1.pitch1, &p.osc1.pitch2, &p.osc1.pwm, &p.osc1.sync, &p.osc2.pitch1, &p.osc2.pitch2, &p.osc2.pwm,
             &p.osc2.sync, &p.slv[0].pwm, &p.slv[1].pwm, &p.slv[2].pwm, &p.cfFm1, &p.cfFm2, &p.cfResMod,
             &p.cfVowelNav, &p.cfVowelFm, &p.phCfMod, &p.phSpreadMod, &p.panMod, &p.olfo[0].rateMod,
             &p.olfo[1].rateMod, &p.ringDepthMod, &p.ringOscPitch, &p.ringPanMod, &p.sbSync, &p.vdivAFm, &p.vdivBFm,
             &p.spkFm, &p.dryVowelNav, &p.dryVowelFm };
}

const char* const routeNames[numRoutes] = {
    "osc1.pitch1", "osc1.pitch2", "osc1.pwm", "osc1.sync", "osc2.pitch1", "osc2.pitch2", "osc2.pwm",
    "osc2.sync", "slv1.pwm", "slv2.pwm", "slv3.pwm", "cf.fm1", "cf.fm2", "cf.resMod",
    "cf.vowelNav", "cf.vowelFm", "ph.cfMod", "ph.spreadMod", "pan.mod", "olfo1.rateMod",
    "olfo2.rateMod", "ring.depthMod", "ring.oscPitch", "ring.panMod", "sb.sync", "vdiv.aFm", "vdiv.bFm",
    "spk.fm", "dry.vowelNav", "dry.vowelFm",
};

// Patch value indices of the morph targets (Patch::morphWords) that replace a slot's word.
struct MorphIdx
{
    int pma1[2], pma2[2], pwma[2], pw[2], kbt[2], slvPw[3], slvPwma[3];
};

const MorphIdx& morphIdx()
{
    static const MorphIdx idx = [] {
        MorphIdx i {};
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
    return idx;
}

bool morphWordOf (const Patch& p, int index, Word& w) noexcept
{
    if (index < 0)
        return false;
    for (const auto& mw : p.morphWords)
        if (mw.index == index)
        {
            w = mw.word;
            return true;
        }
    return false;
}

OscA::Param oscAParam (int p) noexcept
{
    constexpr OscA::Param m[] = { OscA::Param::fine, OscA::Param::kbt, OscA::Param::pw, OscA::Param::pma1,
                                  OscA::Param::pma2, OscA::Param::pwma, OscA::Param::waveform };
    return m[p];
}
OscB::Param oscBParam (int p) noexcept
{
    constexpr OscB::Param m[] = { OscB::Param::fine, OscB::Param::kbt, OscB::Param::waveform, OscB::Param::pma1,
                                  OscB::Param::pma2, OscB::Param::pwma, OscB::Param::waveform };
    return m[p];
}
MasterOsc::Param moscParam (int p) noexcept
{
    constexpr MasterOsc::Param m[] = { MasterOsc::Param::fine, MasterOsc::Param::kbt, MasterOsc::Param::fine,
                                       MasterOsc::Param::pma1, MasterOsc::Param::pma2, MasterOsc::Param::fine,
                                       MasterOsc::Param::fine };
    return m[p];
}
SpectralOsc::Param specParam (int p) noexcept
{
    constexpr SpectralOsc::Param m[] = { SpectralOsc::Param::fine, SpectralOsc::Param::kbt, SpectralOsc::Param::mute,
                                         SpectralOsc::Param::pma1, SpectralOsc::Param::pma2, SpectralOsc::Param::mute,
                                         SpectralOsc::Param::shape };
    return m[p];
}
Phaser::Param phParam (int p) noexcept
{
    constexpr Phaser::Param m[] = { Phaser::rate,     Phaser::cfMod,  Phaser::centerFreq, Phaser::spreadMod,
                                    Phaser::feedback, Phaser::spread, Phaser::depth,      Phaser::inputLevel };
    return m[p];
}

// Shift of an oscillator parameter per type, 0 = not ramped.
FormantOsc::Param foParam (int p) noexcept
{
    constexpr FormantOsc::Param m[] = { FormantOsc::Param::fine, FormantOsc::Param::kbt, FormantOsc::Param::fine,
                                        FormantOsc::Param::pma1, FormantOsc::Param::pma2, FormantOsc::Param::fine,
                                        FormantOsc::Param::fine };
    return m[p];
}

int oscShift (int type, int p) noexcept
{
    switch (type)
    {
        case pv::oscA: { constexpr int s[] = { 4, 5, 5, 5, 5, 5, 0 }; return s[p]; }
        case pv::oscB: { constexpr int s[] = { 4, 4, 0, 4, 4, 5, 0 }; return s[p]; }
        case pv::oscMaster: { constexpr int s[] = { 4, 4, 0, 4, 4, 0, 0 }; return s[p]; }
        case pv::oscSpectral: { constexpr int s[] = { 4, 0, 0, 4, 4, 0, 4 }; return s[p]; }
        case pv::oscFormant: { constexpr int s[] = { 4, 0, 0, 4, 4, 0, 0 }; return s[p]; } // KBT at once
        default: return 0;
    }
}

// Filter parameter per carrier filter type: the module's Param, or -1 (not in that module
// or not ramped).
int cfParam (int type, int p) noexcept
{
    switch (type)
    {
        case pv::cfFilterE:
        {
            constexpr int m[] = { FilterE::frequency, FilterE::kbt, FilterE::resonance, FilterE::freqMod1,
                                  FilterE::freqMod2, FilterE::resMod, -1, -1, -1, -1 };
            return m[p];
        }
        case pv::cfFilterF:
        {
            constexpr int m[] = { FilterF::frequency, FilterF::kbt, FilterF::resonance, FilterF::freqMod1,
                                  FilterF::freqMod2, -1, -1, -1, -1, -1 };
            return m[p];
        }
        case pv::cfFilterC:
        {
            constexpr int m[] = { FilterC::frequency, -1, FilterC::resonance, -1, -1, -1, -1, -1, -1, -1 };
            return m[p];
        }
        case pv::cfFilterD:
        {
            constexpr int m[] = { FilterD::frequency, FilterD::kbt, FilterD::resonance, FilterD::freqMod, -1, -1, -1, -1, -1, -1 };
            return m[p];
        }
        case pv::cfVowel:
        {
            constexpr int m[] = { -1, -1, -1, -1, -1, -1, VocalFilter::level, VocalFilter::navigator,
                                  VocalFilter::frequency, VocalFilter::resonance };
            return m[p];
        }
        case pv::cfFilterB: return p == cFreq ? FilterB::frequency : -1; // shift 4, as B4
        default: return -1;
    }
}

constexpr EqShelving::Param shelfParam[] = { EqShelving::freq, EqShelving::gain, EqShelving::inputLevel };
constexpr FilterE::Param nkeyParam[] = { FilterE::frequency, FilterE::kbt, FilterE::resonance };
constexpr VocalFilter::Param dryVowelParam[] = { VocalFilter::level, VocalFilter::navigator, VocalFilter::frequency,
                                                  VocalFilter::resonance };
constexpr FilterD::Param vdivParam[] = { FilterD::frequency, FilterD::kbt, FilterD::resonance, FilterD::freqMod };
} // namespace

int Chain::rampSlotCount() noexcept { return table.n; }

const char* Chain::rampSlotName (int slot) noexcept
{
    static const auto names = [] {
        std::array<std::array<char, 32>, 384> n {};
        static const char* gains[numGainSel] = { "mod.gainL", "mod.gainR", "vg.gain", "carrier.synthGain",
                                                  "carrier.scR", "carrier.mainL", "pg.gain", "ptrk.gain", "dry.gain" };
        static const char* oscp[numOscP] = { "fine", "kbt", "pw", "pma1", "pma2", "pwma", "shape" };
        static const char* slvp[numSlvP] = { "fine", "pw", "pwma" };
        static const char* cfp[numCfP] = { "freq", "kbt", "res", "fm1", "fm2", "resMod", "vowelIn", "vowelSel",
                                           "vowelFreq", "vowelRes" };
        static const char* php[numPhP] = { "rate", "cfMod", "center", "spreadMod", "feedback", "spread", "depth",
                                           "inLevel" };
        static const char* drum[] = { "osc1Pitch", "osc2Dtune", "osc1Decay", "osc2Decay", "osc1Level", "osc2Level",
                                      "filtFreq", "filtRes", "filtSwp", "filtDcy", "bendAmt", "bendDecay", "click",
                                      "noise" };
        static const char* shelfp[] = { "freq", "gain", "inLevel" };
        static const char* lfop[] = { "rate", "phase", "rateMod" };
        static const char* fixed[] = {
            "", "", "mod.xfade", "", "vf.freqB", "vf.freqD", "vf.resD", "eq.inLevel", "gate.in.attack",
            "gate.in.release", "comp.in.attack", "comp.in.release", "vef.attack", "vef.release", "vuv.lp", "vuv.hp",
            "vuv.lpEf.attack", "vuv.lpEf.release", "vuv.hpEf.attack", "vuv.hpEf.release", "voc.level", "", "", "",
            "noise.color", "vuv.noiseColor", "", "", "", "", "", "", "", "port.time", "voice.outLevel", "dry.xfade",
            "", "gate.out.attack", "gate.out.release", "od.amount", "comp.out.attack", "comp.out.release", "",
            "ch.detune", "ch.amount", "out.level", "", "pan.pan", "pan.mod", "", "ring.depth", "ring.depthMod",
            "ring.efAttack", "ring.efRelease", "ring.oscFine", "ring.oscPitch", "ring.pan", "ring.panMod",
            "ring.outLevel", "ptrk.attack", "ptrk.release", "ptrk.smooth", "" };
        for (int i = 0; i < table.n; ++i)
        {
            const Slot& s = table.s[static_cast<std::size_t> (i)];
            auto* b = n[static_cast<std::size_t> (i)].data();
            const auto sz = n[0].size();
            switch (s.k)
            {
                case K::gain: std::snprintf (b, sz, "%s[%d]", gains[s.a], s.b); break;
                case K::modMix: std::snprintf (b, sz, "mod.mixer.level%d", s.a + 1); break;
                case K::modNoise: std::snprintf (b, sz, "mod.noise%d.color", s.a + 1); break;
                case K::osc: std::snprintf (b, sz, "osc%d.%s", s.a + 1, oscp[s.b]); break;
                case K::slv: std::snprintf (b, sz, "slv%d.%s", s.a + 1, slvp[s.b]); break;
                case K::sb: std::snprintf (b, sz, "sb.partial%d.%s", s.a + 1, s.b ? "level" : "fine"); break;
                case K::cmix3: std::snprintf (b, sz, "cmix3.level%d", s.a + 1); break;
                case K::cmix8: std::snprintf (b, sz, "cmix8.level%d", s.a + 1); break;
                case K::uvMix: std::snprintf (b, sz, "vuv.noiseLevel%d", s.a + 1); break;
                case K::cf: std::snprintf (b, sz, "cf.%s", cfp[s.a]); break;
                case K::shelf: std::snprintf (b, sz, "shelf.%s", shelfp[s.a]); break;
                case K::drum: std::snprintf (b, sz, "drum.%s", drum[s.a]); break;
                case K::lfo: std::snprintf (b, sz, "lfo%d.%s", s.a + 1, lfop[s.b]); break;
                case K::dryMix: std::snprintf (b, sz, "dry.level%s", s.a ? "Wet" : "Dry"); break;
                case K::ph: std::snprintf (b, sz, "ph.%s", php[s.a]); break;
                case K::vph: std::snprintf (b, sz, "vph.%s", php[s.a]); break;
                case K::olfo: std::snprintf (b, sz, "olfo%d.%s", s.a + 1, lfop[s.b]); break;
                case K::constant: std::snprintf (b, sz, "route.%s.constLevel", routeNames[s.a]); break;
                case K::fold: std::snprintf (b, sz, "%s", s.a ? "fold.selfMod" : "fold.wrap"); break;
                case K::nkeyExp: std::snprintf (b, sz, "%s", s.a ? "nkey.release" : "nkey.attack"); break;
                case K::nkeyF:
                {
                    static const char* n3[] = { "nkey.filterFreq", "nkey.filterKbt", "nkey.filterRes" };
                    std::snprintf (b, sz, "%s", n3[s.a]);
                    break;
                }
                case K::vdivTrim: std::snprintf (b, sz, "%s", s.a ? "vdiv.trimRes" : "vdiv.trimFreq"); break;
                case K::vdivF:
                {
                    static const char* n4[] = { "Freq", "Kbt", "Res", "Fm" };
                    std::snprintf (b, sz, "vdiv.%c%s", s.a ? 'b' : 'a', n4[s.b]);
                    break;
                }
                case K::arc: std::snprintf (b, sz, "%s", archiveRampSlotName (s.a)); break;
                case K::more: std::snprintf (b, sz, "%s", moreRampSlotName (s.a)); break;
                case K::omix:
                {
                    static const char* n3[] = { "omix.levelDry", "omix.levelL", "omix.levelR" };
                    std::snprintf (b, sz, "%s", n3[s.a]);
                    break;
                }
                case K::spkF:
                {
                    static const char* n4[] = { "spk.freq", "spk.kbt", "spk.res", "spk.fm" };
                    std::snprintf (b, sz, "%s", n4[s.a]);
                    break;
                }
                case K::polyMix: std::snprintf (b, sz, "%s", s.a ? "voice.polyLevelR" : "voice.polyLevelL"); break;
                case K::noiseHp: std::snprintf (b, sz, "noise.hpFreq"); break;
                case K::fbC: std::snprintf (b, sz, "fbank.%s%d", s.b ? "res" : "freq", s.a + 1); break;
                case K::dryHp: std::snprintf (b, sz, "dry.hp%d%s", s.a + 1, s.b ? "Res" : "Freq"); break;
                case K::ofc: std::snprintf (b, sz, "%s", s.a ? "ofc.res" : "ofc.freq"); break;
                case K::ofcMix:
                {
                    static const char* n3[] = { "ofc.levelHp", "ofc.levelBp", "ofc.levelLp" };
                    std::snprintf (b, sz, "%s", n3[s.a]);
                    break;
                }
                case K::dryVowel:
                {
                    static const char* n4[] = { "dry.vowelIn", "dry.vowelSel", "dry.vowelFreq", "dry.vowelRes" };
                    std::snprintf (b, sz, "%s", n4[s.a]);
                    break;
                }
                case K::fbD:
                {
                    static const char* n3[] = { "fbank.dFreq", "fbank.dKbt", "fbank.dRes" };
                    std::snprintf (b, sz, "%s", n3[s.a]);
                    break;
                }
                case K::fbMix:
                {
                    static const char* n6[] = { "fbank.level1", "fbank.level2", "fbank.level3", "fbank.levelHp",
                                                "fbank.levelBp", "fbank.levelLp" };
                    std::snprintf (b, sz, "%s", n6[s.a]);
                    break;
                }
                case K::csw: std::snprintf (b, sz, "csw.level"); break;
                default: std::snprintf (b, sz, "%s", fixed[static_cast<int> (s.k)]); break;
            }
        }
        return n;
    }();
    return slot >= 0 && slot < table.n ? names[static_cast<std::size_t> (slot)].data() : "";
}

// ---- Shift (0: the slot's module is not in the patch, or the parameter is not ramped) ----
int Chain::rampShift (int slot) const noexcept
{
    const Slot& s = slotAt (slot);
    const Patch& p = cur;
    switch (s.k)
    {
        case K::gain:
        {
            const GainStageProc* g[numGainSel] = { &modGainL, &modGainR, &vgGain, &carSynth, &carScR, &carMainL, &pg, &ptrkGain, &dryGainProc };
            const GainStageProc& st = *g[s.a];
            if (! st.on())
                return 0;
            if ((s.a == gModL || s.a == gModR) && p.modMix != pv::modDirect)
                return 0;
            if (s.a == gPtrk && ! p.ptrkOn)
                return 0;
            if (s.a == gDry && p.dryMode == pv::dryOff)
                return 0;
            return st.rampShift (s.b);
        }
        case K::modMix: return p.modMix == pv::modMixer3 ? 5 : 0;
        case K::modXf: return p.modMix == pv::modXFade ? 4 : 0;
        case K::modNoise: return p.modMix == pv::modMixer3 ? 5 : 0;
        case K::vfB: return p.vfType == pv::vfFilterB ? 4 : 0;
        case K::vfDFreq:
        case K::vfDRes: return p.vfType == pv::vfFilterD ? 4 : 0;
        case K::eqIn: return p.eqOn ? 4 : 0;
        case K::gateInAtt:
        case K::gateInRel: return p.gateIn.on ? 4 : 0;
        case K::compInAtt:
        case K::compInRel: return p.compIn.on ? 4 : 0;
        case K::vefAtt:
        case K::vefRel: return 4;
        case K::uvLp:
        case K::uvHp:
        case K::uvLpEfAtt:
        case K::uvLpEfRel:
        case K::uvHpEfAtt:
        case K::uvHpEfRel: return p.vuvOn ? 4 : 0;
        case K::vocLevel: return 5;
        case K::osc: return oscShift ((s.a == 0 ? p.osc1 : p.osc2).type, s.b);
        case K::slv:
        {
            const int t = p.slv[static_cast<std::size_t> (s.a)].type;
            if (t == pv::slvSaw || t == pv::slvSine) // OscSlvC, OscSlvE: detune as fine, shift 4
                return s.b == sFine ? 4 : 0;
            return t == pv::slvPulse ? 4 : 0;
        }
        case K::sb: return p.sbOn ? 4 : 0;
        case K::noise: return p.noiseOn ? 5 : 0;
        case K::uvNoise: return p.vuvOn ? 5 : 0;
        case K::cmix3: return p.cmixType == pv::cmixMixer3 ? 5 : 0;
        case K::cmix8: return p.cmixType == pv::cmixMixer8 ? 5 : 0;
        case K::uvMix: return p.vuvOn ? 5 : 0;
        case K::cf: return cfParam (p.cfType, s.a) >= 0 ? 4 : 0;
        case K::shelf: return p.shelfPosition != pv::shelfOff ? 5 : 0;
        case K::drum: return p.drumOn ? 4 : 0;
        case K::lfo:
        {
            const auto& l = p.lfo[static_cast<std::size_t> (s.a)];
            if (! l.on)
                return 0;
            if (l.mode == pv::lfoSlave && s.b == 1 && l.slaveKind != pv::slaveA)
                return 0;
            return 4;
        }
        case K::port: return p.portMode != pv::portOff ? 4 : 0;
        case K::voiceLevel: return 6;
        case K::dryXf: return p.dryMode == pv::dryXFade ? 4 : 0;
        case K::dryMix: return p.dryMode == pv::dryMixer3 ? 5 : 0;
        case K::gateOutAtt:
        case K::gateOutRel: return p.gateOut.on ? 4 : 0;
        case K::od: return p.odOn ? 5 : 0;
        case K::compOutAtt:
        case K::compOutRel: return p.compOut.on ? 4 : 0;
        case K::ph: return p.phOn ? 4 : 0;
        case K::chDetune:
        case K::chAmount: return p.chOn ? 4 : 0;
        case K::outLevel: return 6;
        case K::vph: return p.vphOn ? 4 : 0;
        case K::pan:
        case K::panMod: return p.panOn ? 5 : 0;
        case K::olfo:
        {
            const auto& l = p.olfo[static_cast<std::size_t> (s.a)];
            switch (l.type)
            {
                case pv::olfoLfoA: return s.b == 2 ? 5 : 4;
                case pv::olfoLfoC: return s.b == 1 ? 0 : 4;
                case pv::olfoSlave: return s.b == 0 || (s.b == 1 && l.slaveKind == pv::slaveA) ? 4 : 0;
                default: return 0;
            }
        }
        case K::ringDepth:
        case K::ringDepthMod:
        case K::ringEfAtt:
        case K::ringEfRel:
        case K::ringOscFine:
        case K::ringOscPma: return p.ringOn ? 4 : 0;
        case K::ringPan:
        case K::ringPanMod: return p.ringOn ? 5 : 0;
        case K::ringLevel: return p.ringOn ? 6 : 0;
        case K::ptrkEfAtt:
        case K::ptrkEfRel: return p.ptrkOn ? 4 : 0;
        case K::ptrkSmooth: return p.ptrkOn ? 5 : 0;
        case K::constant:
        {
            const Route* r = routeList (p)[static_cast<std::size_t> (s.a)];
            return r->src == pv::srcConst ? 4 : 0;
        }
        case K::fold: return p.foldOn ? 5 : 0;
        case K::nkeyExp:
        case K::nkeyF: return p.nkeyOn ? 4 : 0;
        case K::vdivTrim:
        case K::vdivF: return p.vdivOn ? 4 : 0;
        case K::arc: return archiveRampShift (s.a);
        case K::more: return moreRampShift (s.a);
        case K::omix: return p.omixOn ? 5 : 0; // Mixer (3) levels, as the dry Mixer3
        case K::noiseHp: return p.noiseOn && p.noiseHpOn ? 4 : 0;
        case K::spkF: return p.spkOn ? 4 : 0;
        case K::csw: return p.cswOn ? 6 : 0;
        case K::polyMix: return p.polyMixOn && p.archSynthesis == pv::synthShared ? 5 : 0;
        case K::fbC:
        case K::fbD: return p.cfType == pv::cfFormantBank ? 4 : 0;
        case K::fbMix: return p.cfType == pv::cfFormantBank ? 5 : 0;
        case K::dryHp: return p.dryMode != pv::dryOff && s.a < p.dryHpStages ? 4 : 0;
        case K::dryVowel: return p.dryMode != pv::dryOff && p.dryVowelOn ? 4 : 0;
        case K::ofc: return p.ofcOn ? 4 : 0;
        case K::ofcMix: return p.ofcOn ? 5 : 0;
    }
    return 0;
}

// ---- Target: the parameter word computed from the whole values (voice 0 stands for all) ----
Word Chain::rampTarget (int slot) const noexcept
{
    const Slot& s = slotAt (slot);
    const Patch& p = cur;
    const Voice& v = voice[0];
    const auto& mi = morphIdx();
    switch (s.k)
    {
        case K::gain:
        {
            const GainStageProc* g[numGainSel] = { &modGainL, &modGainR, &vgGain, &carSynth, &carScR, &carMainL, &pg, &ptrkGain, &dryGainProc };
            return g[s.a]->word (s.b);
        }
        case K::modMix: return modMix3.word (static_cast<Mixer3::Param> (s.a));
        case K::modXf: return modXf.word (XFade::crossfade);
        case K::modNoise: return modNoise[s.a].colorWord();
        case K::vfB: return vfB.word (FilterB::frequency);
        case K::vfDFreq: return vfD.word (FilterD::frequency);
        case K::vfDRes: return vfD.word (FilterD::resonance);
        case K::eqIn: return eq.word (EqMid::inputLevel);
        case K::gateInAtt: return gateIn.word (Expander::attack);
        case K::gateInRel: return gateIn.word (Expander::release);
        case K::compInAtt: return compIn.word (Compressor::attack);
        case K::compInRel: return compIn.word (Compressor::release);
        case K::vefAtt: return vef.word (false);
        case K::vefRel: return vef.word (true);
        case K::uvLp: return uvLpF.word (FilterA::frequency);
        case K::uvHp: return uvHpF.word (FilterB::frequency);
        case K::uvLpEfAtt: return uvLpEf.word (false);
        case K::uvLpEfRel: return uvLpEf.word (true);
        case K::uvHpEfAtt: return uvHpEf.word (false);
        case K::uvHpEfRel: return uvHpEf.word (true);
        case K::vocLevel: return sharedSyn.levelWord();
        case K::osc:
        {
            const int k = s.a;
            Word w = 0;
            const int idx[numOscP] = { -1, mi.kbt[k], mi.pw[k], mi.pma1[k], mi.pma2[k], mi.pwma[k], -1 };
            if (morphWordOf (p, idx[s.b], w))
                return w;
            switch ((k == 0 ? p.osc1 : p.osc2).type)
            {
                case pv::oscA: return v.oscA[k].word (oscAParam (s.b));
                case pv::oscB: return v.oscB[k].word (oscBParam (s.b));
                case pv::oscMaster: return v.mosc[k].word (moscParam (s.b));
                case pv::oscSpectral: return v.spec[k].word (specParam (s.b));
                case pv::oscFormant: return v.fo[k].word (foParam (s.b));
                default: return 0;
            }
        }
        case K::slv:
        {
            const int j = s.a;
            Word w = 0;
            if (s.b == sPw && morphWordOf (p, mi.slvPw[j], w))
                return w;
            if (s.b == sPwma && morphWordOf (p, mi.slvPwma[j], w))
                return w;
            if (p.slv[static_cast<std::size_t> (j)].type == pv::slvSaw)
                return v.slvC[j].word (OscSlvC::Param::fine);
            if (p.slv[static_cast<std::size_t> (j)].type == pv::slvSine)
                return v.slvE[j].word (OscSlvE::Param::fine);
            constexpr OscSlvB::Param m[] = { OscSlvB::Param::fine, OscSlvB::Param::pw, OscSlvB::Param::pwma };
            return v.slvB[j].word (m[s.b]);
        }
        case K::sb: return v.sbank.word (s.b ? OscSineBank::Param::level : OscSineBank::Param::fine, s.a);
        case K::noise: return v.noise.colorWord();
        case K::uvNoise: return v.uvNoise.colorWord();
        case K::cmix3:
        {
            Word w = 0; // a Morph word on the level (web archive candidates)
            if (archiveMixerMorphWord (p, s.a, w))
                return w;
            return cmix3.word (static_cast<Mixer3::Param> (s.a));
        }
        case K::cmix8: return cmix8.word (static_cast<Mixer8::Param> (s.a));
        case K::uvMix: return uvMix.word (static_cast<Mixer3::Param> (s.a));
        case K::cf:
        {
            const int q = cfParam (p.cfType, s.a);
            switch (p.cfType)
            {
                case pv::cfFilterE: return q >= 0 ? v.fE.word (static_cast<FilterE::Param> (q)) : 0;
                case pv::cfFilterF: return q >= 0 ? v.fF.word (static_cast<FilterF::Param> (q)) : 0;
                case pv::cfFilterC: return q >= 0 ? v.fC.word (static_cast<FilterC::Param> (q)) : 0;
                case pv::cfFilterD: return q >= 0 ? v.fD.word (static_cast<FilterD::Param> (q)) : 0;
                case pv::cfVowel: return q >= 0 ? v.fV.word (static_cast<VocalFilter::Param> (q)) : 0;
                case pv::cfFilterB: return q >= 0 ? v.fB.word (static_cast<FilterB::Param> (q)) : 0;
                default: return 0;
            }
        }
        case K::shelf:
            return p.shelfPosition == pv::shelfOutput ? outs[0].shelf.word (shelfParam[s.a]) : v.shelf.word (shelfParam[s.a]);
        case K::drum: return v.drum.word (drumParams[s.a]);
        case K::lfo:
        {
            const auto& l = p.lfo[static_cast<std::size_t> (s.a)];
            if (l.mode == pv::lfoSlave)
                return v.lfoS[s.a].word (s.b ? LfoSlave::Param::phase : LfoSlave::Param::rate);
            return v.lfoA[s.a].word (s.b ? LfoA::Param::phase : LfoA::Param::rate);
        }
        case K::port: return p.portMode == pv::portB ? v.portB.word() : v.portA.word();
        case K::voiceLevel: return synth_tables::kOutLevel[std::clamp (p.voiceOutLevel, 0, 127)];
        case K::dryXf: return dryXf.word (XFade::crossfade);
        case K::dryMix: return dryMix.word (s.a ? Mixer3::level2 : Mixer3::level1);
        case K::gateOutAtt: return outs[0].gate.word (Expander::attack);
        case K::gateOutRel: return outs[0].gate.word (Expander::release);
        case K::od: return outs[0].od.word (Overdrive::overdrive);
        case K::compOutAtt: return outs[0].comp.word (Compressor::attack);
        case K::compOutRel: return outs[0].comp.word (Compressor::release);
        case K::ph: return outs[0].ph.word (phParam (s.a));
        case K::chDetune: return outs[0].ch.word (StereoChorus::detune);
        case K::chAmount: return outs[0].ch.word (StereoChorus::amount);
        case K::outLevel: return synth_tables::kOutLevel[std::clamp (p.outLevel, 0, 127)];
        case K::vph: return vph.word (phParam (s.a));
        case K::pan: return pan.word (Pan::pan);
        case K::panMod: return pan.word (Pan::panMod);
        case K::olfo:
        {
            const auto& l = p.olfo[static_cast<std::size_t> (s.a)];
            const int k = s.a;
            switch (l.type)
            {
                case pv::olfoLfoA:
                {
                    constexpr LfoA::Param m[] = { LfoA::Param::rate, LfoA::Param::phase, LfoA::Param::rateMod };
                    return outs[0].olfoA[k].word (m[s.b]);
                }
                case pv::olfoLfoC: return outs[0].olfoC[k].word (s.b == 2 ? LfoC::Param::rateMod : LfoC::Param::rate);
                case pv::olfoSlave: return outs[0].olfoS[k].word (s.b == 1 ? LfoSlave::Param::phase : LfoSlave::Param::rate);
                default: return 0;
            }
        }
        case K::ringDepth: return ring.word (RingMod::depth);
        case K::ringDepthMod: return ring.word (RingMod::depthMod);
        case K::ringEfAtt: return ringEf.word (false);
        case K::ringEfRel: return ringEf.word (true);
        case K::ringOscFine: return outs[0].ringOsc.word (OscC::Param::fine);
        case K::ringOscPma: return outs[0].ringOsc.word (OscC::Param::pma);
        case K::ringPan: return ringPan.word (Pan::pan);
        case K::ringPanMod: return ringPan.word (Pan::panMod);
        case K::ringLevel: return synth_tables::kOutLevel[std::clamp (p.ringOutLevel, 0, 127)];
        case K::ptrkEfAtt: return ptrkEf.word (false);
        case K::ptrkEfRel: return ptrkEf.word (true);
        case K::ptrkSmooth: return ptrkSm.word();
        case K::constant:
        {
            const Route* r = routeList (p)[static_cast<std::size_t> (s.a)];
            return Constant::value (r->constLevel, r->constUnipolar != 0);
        }
        case K::fold: return fold.word (s.a ? WaveWrap::wrapMod : WaveWrap::wrap);
        case K::nkeyExp: return v.nkeyExp.word (s.a ? Expander::release : Expander::attack);
        case K::nkeyF: return v.nkeyF.word (nkeyParam[s.a]);
        case K::vdivTrim: return vdivTrim.word (s.a ? FilterC::resonance : FilterC::frequency);
        case K::vdivF: return v.vdivF[s.a].word (vdivParam[s.b]);
        case K::arc: return archiveRampTarget (s.a);
        case K::more: return moreRampTarget (s.a);
        case K::omix: return omix.word (static_cast<Mixer3::Param> (s.a));
        case K::noiseHp: return v.noiseHp.word (FilterB::frequency);
        case K::spkF: return v.spkF.word (vdivParam[s.a]);
        case K::csw: return v.csw.word();
        case K::polyMix: return polyMix.word (s.a ? Mixer3::level2 : Mixer3::level1);
        case K::fbC: return v.fbC[s.a].word (s.b ? FilterC::resonance : FilterC::frequency);
        case K::fbD: return v.fbD.word (vdivParam[s.a]);
        case K::fbMix: return s.a < 3 ? fbMix.word (static_cast<Mixer3::Param> (s.a)) : fbOut.word (static_cast<Mixer3::Param> (s.a - 3));
        case K::dryHp: return outs[0].dryHp[s.a].word (s.b ? FilterC::resonance : FilterC::frequency);
        case K::dryVowel: return outs[0].dryVowel.word (dryVowelParam[s.a]);
        case K::ofc: return outs[0].ofcF.word (s.a ? FilterC::resonance : FilterC::frequency);
        case K::ofcMix: return ofcMix.word (static_cast<Mixer3::Param> (s.a));
    }
    return 0;
}

// ---- Write: the word to every instance of the slot's module ----
void Chain::rampWrite (int slot, Word w) noexcept
{
    const Slot& s = slotAt (slot);
    const Patch& p = cur;
    switch (s.k)
    {
        case K::gain:
        {
            GainStageProc* g[numGainSel] = { &modGainL, &modGainR, &vgGain, &carSynth, &carScR, &carMainL, &pg, &ptrkGain, &dryGainProc };
            g[s.a]->setWord (s.b, w);
            break;
        }
        case K::modMix: modMix3.setWord (static_cast<Mixer3::Param> (s.a), w); break;
        case K::modXf: modXf.setWord (XFade::crossfade, w); break;
        case K::modNoise: modNoise[s.a].setColorWord (w); break;
        case K::vfB: vfB.setWord (FilterB::frequency, w); break;
        case K::vfDFreq: vfD.setWord (FilterD::frequency, w); break;
        case K::vfDRes: vfD.setWord (FilterD::resonance, w); break;
        case K::eqIn: eq.setWord (EqMid::inputLevel, w); break;
        case K::gateInAtt: gateIn.setWord (Expander::attack, w); break;
        case K::gateInRel: gateIn.setWord (Expander::release, w); break;
        case K::compInAtt: compIn.setWord (Compressor::attack, w); break;
        case K::compInRel: compIn.setWord (Compressor::release, w); break;
        case K::vefAtt: vef.setWord (false, w); break;
        case K::vefRel: vef.setWord (true, w); break;
        case K::uvLp: uvLpF.setWord (FilterA::frequency, w); break;
        case K::uvHp: uvHpF.setWord (FilterB::frequency, w); break;
        case K::uvLpEfAtt: uvLpEf.setWord (false, w); break;
        case K::uvLpEfRel: uvLpEf.setWord (true, w); break;
        case K::uvHpEfAtt: uvHpEf.setWord (false, w); break;
        case K::uvHpEfRel: uvHpEf.setWord (true, w); break;
        case K::vocLevel:
            sharedSyn.setLevelWord (w);
            for (auto& v : voice)
                v.syn.setLevelWord (w);
            break;
        case K::osc:
        {
            const int k = s.a;
            const int type = (k == 0 ? p.osc1 : p.osc2).type;
            for (auto& v : voice)
                switch (type)
                {
                    case pv::oscA: v.oscA[k].setWord (oscAParam (s.b), w); break;
                    case pv::oscB: v.oscB[k].setWord (oscBParam (s.b), w); break;
                    case pv::oscMaster: v.mosc[k].setWord (moscParam (s.b), w); break;
                    case pv::oscSpectral: v.spec[k].setWord (specParam (s.b), w); break;
                    case pv::oscFormant: v.fo[k].setWord (foParam (s.b), w); break;
                    default: break;
                }
            break;
        }
        case K::slv:
        {
            const int j = s.a;
            const bool saw = p.slv[static_cast<std::size_t> (j)].type == pv::slvSaw;
            const bool sine = p.slv[static_cast<std::size_t> (j)].type == pv::slvSine;
            constexpr OscSlvB::Param m[] = { OscSlvB::Param::fine, OscSlvB::Param::pw, OscSlvB::Param::pwma };
            for (auto& v : voice)
            {
                if (saw)
                    v.slvC[j].setWord (OscSlvC::Param::fine, w);
                else if (sine)
                    v.slvE[j].setWord (OscSlvE::Param::fine, w);
                else
                    v.slvB[j].setWord (m[s.b], w);
            }
            break;
        }
        case K::sb:
            for (auto& v : voice)
                v.sbank.setWord (s.b ? OscSineBank::Param::level : OscSineBank::Param::fine, s.a, w);
            break;
        case K::noise:
            for (auto& v : voice)
                v.noise.setColorWord (w);
            break;
        case K::uvNoise:
            for (auto& v : voice)
                v.uvNoise.setColorWord (w);
            break;
        case K::cmix3: cmix3.setWord (static_cast<Mixer3::Param> (s.a), w); break;
        case K::cmix8: cmix8.setWord (static_cast<Mixer8::Param> (s.a), w); break;
        case K::uvMix: uvMix.setWord (static_cast<Mixer3::Param> (s.a), w); break;
        case K::cf:
        {
            const int q = cfParam (p.cfType, s.a);
            if (q < 0)
                break;
            for (auto& v : voice)
                switch (p.cfType)
                {
                    case pv::cfFilterE: v.fE.setWord (static_cast<FilterE::Param> (q), w); break;
                    case pv::cfFilterF: v.fF.setWord (static_cast<FilterF::Param> (q), w); break;
                    case pv::cfFilterC: v.fC.setWord (static_cast<FilterC::Param> (q), w); break;
                    case pv::cfFilterD: v.fD.setWord (static_cast<FilterD::Param> (q), w); break;
                    case pv::cfVowel: v.fV.setWord (static_cast<VocalFilter::Param> (q), w); break;
                    case pv::cfFilterB: v.fB.setWord (static_cast<FilterB::Param> (q), w); break;
                    default: break;
                }
            break;
        }
        case K::shelf:
            if (p.shelfPosition == pv::shelfOutput)
                for (auto& ob : outs)
                    ob.shelf.setWord (shelfParam[s.a], w);
            else
                for (auto& v : voice)
                    v.shelf.setWord (shelfParam[s.a], w);
            break;
        case K::drum:
            for (auto& v : voice)
                v.drum.setWord (drumParams[s.a], w);
            break;
        case K::lfo:
        {
            const bool slave = p.lfo[static_cast<std::size_t> (s.a)].mode == pv::lfoSlave;
            for (auto& v : voice)
            {
                if (slave)
                    v.lfoS[s.a].setWord (s.b ? LfoSlave::Param::phase : LfoSlave::Param::rate, w);
                else
                    v.lfoA[s.a].setWord (s.b ? LfoA::Param::phase : LfoA::Param::rate, w);
            }
            break;
        }
        case K::port:
            for (auto& v : voice)
            {
                if (p.portMode == pv::portB)
                    v.portB.setWord (w);
                else
                    v.portA.setWord (w);
            }
            break;
        case K::voiceLevel: voiceLevelWord = w; break;
        case K::dryXf: dryXf.setWord (XFade::crossfade, w); break;
        case K::dryMix: dryMix.setWord (s.a ? Mixer3::level2 : Mixer3::level1, w); break;
        case K::gateOutAtt: for (auto& ob : outs) ob.gate.setWord (Expander::attack, w); break;
        case K::gateOutRel: for (auto& ob : outs) ob.gate.setWord (Expander::release, w); break;
        case K::od: for (auto& ob : outs) ob.od.setWord (Overdrive::overdrive, w); break;
        case K::compOutAtt: for (auto& ob : outs) ob.comp.setWord (Compressor::attack, w); break;
        case K::compOutRel: for (auto& ob : outs) ob.comp.setWord (Compressor::release, w); break;
        case K::ph: for (auto& ob : outs) ob.ph.setWord (phParam (s.a), w); break;
        case K::chDetune: for (auto& ob : outs) ob.ch.setWord (StereoChorus::detune, w); break;
        case K::chAmount: for (auto& ob : outs) ob.ch.setWord (StereoChorus::amount, w); break;
        case K::outLevel: outLevelWord = w; break;
        case K::vph: vph.setWord (phParam (s.a), w); break;
        case K::pan: pan.setWord (Pan::pan, w); break;
        case K::panMod: pan.setWord (Pan::panMod, w); break;
        case K::olfo:
        {
            const int k = s.a;
            switch (p.olfo[static_cast<std::size_t> (k)].type)
            {
                case pv::olfoLfoA:
                {
                    constexpr LfoA::Param m[] = { LfoA::Param::rate, LfoA::Param::phase, LfoA::Param::rateMod };
                    for (auto& ob : outs)
                        ob.olfoA[k].setWord (m[s.b], w);
                    break;
                }
                case pv::olfoLfoC: for (auto& ob : outs) ob.olfoC[k].setWord (s.b == 2 ? LfoC::Param::rateMod : LfoC::Param::rate, w); break;
                case pv::olfoSlave: for (auto& ob : outs) ob.olfoS[k].setWord (s.b == 1 ? LfoSlave::Param::phase : LfoSlave::Param::rate, w); break;
                default: break;
            }
            break;
        }
        case K::ringDepth: ring.setWord (RingMod::depth, w); break;
        case K::ringDepthMod: ring.setWord (RingMod::depthMod, w); break;
        case K::ringEfAtt: ringEf.setWord (false, w); break;
        case K::ringEfRel: ringEf.setWord (true, w); break;
        case K::ringOscFine: for (auto& ob : outs) ob.ringOsc.setWord (OscC::Param::fine, w); break;
        case K::ringOscPma: for (auto& ob : outs) ob.ringOsc.setWord (OscC::Param::pma, w); break;
        case K::ringPan: ringPan.setWord (Pan::pan, w); break;
        case K::ringPanMod: ringPan.setWord (Pan::panMod, w); break;
        case K::ringLevel: ringLevelWord = w; break;
        case K::ptrkEfAtt: ptrkEf.setWord (false, w); break;
        case K::ptrkEfRel: ptrkEf.setWord (true, w); break;
        case K::ptrkSmooth: ptrkSm.setWord (w); break;
        case K::constant: constWords[static_cast<std::size_t> (s.a)] = w; break;
        case K::fold: fold.setWord (s.a ? WaveWrap::wrapMod : WaveWrap::wrap, w); break;
        case K::nkeyExp:
            for (auto& v : voice)
                v.nkeyExp.setWord (s.a ? Expander::release : Expander::attack, w);
            break;
        case K::nkeyF:
            for (auto& v : voice)
                v.nkeyF.setWord (nkeyParam[s.a], w);
            break;
        case K::vdivTrim: vdivTrim.setWord (s.a ? FilterC::resonance : FilterC::frequency, w); break;
        case K::vdivF:
            for (auto& v : voice)
                v.vdivF[s.a].setWord (vdivParam[s.b], w);
            break;
        case K::arc: archiveRampWrite (s.a, w); break;
        case K::more: moreRampWrite (s.a, w); break;
        case K::omix: omix.setWord (static_cast<Mixer3::Param> (s.a), w); break;
        case K::noiseHp:
            for (auto& v : voice)
                v.noiseHp.setWord (FilterB::frequency, w);
            break;
        case K::spkF:
            for (auto& v : voice)
                v.spkF.setWord (vdivParam[s.a], w);
            break;
        case K::csw:
            for (auto& v : voice)
                v.csw.setWord (w);
            break;
        case K::polyMix: polyMix.setWord (s.a ? Mixer3::level2 : Mixer3::level1, w); break;
        case K::fbC:
            for (auto& v : voice)
                v.fbC[s.a].setWord (s.b ? FilterC::resonance : FilterC::frequency, w);
            break;
        case K::fbD:
            for (auto& v : voice)
                v.fbD.setWord (vdivParam[s.a], w);
            break;
        case K::fbMix:
            if (s.a < 3)
                fbMix.setWord (static_cast<Mixer3::Param> (s.a), w);
            else
                fbOut.setWord (static_cast<Mixer3::Param> (s.a - 3), w);
            break;
        case K::dryHp: for (auto& ob : outs) ob.dryHp[s.a].setWord (s.b ? FilterC::resonance : FilterC::frequency, w); break;
        case K::dryVowel: for (auto& ob : outs) ob.dryVowel.setWord (dryVowelParam[s.a], w); break;
        case K::ofc: for (auto& ob : outs) ob.ofcF.setWord (s.a ? FilterC::resonance : FilterC::frequency, w); break;
        case K::ofcMix: ofcMix.setWord (static_cast<Mixer3::Param> (s.a), w); break;
    }
}

// The Constant word a route reads (routeValue, source Const).
Word Chain::constWord (const Route& r) const noexcept
{
    const auto list = routeList (cur);
    for (int i = 0; i < numRoutes; ++i)
        if (list[static_cast<std::size_t> (i)] == &r)
            return constWords[static_cast<std::size_t> (i)];
    return Constant::value (r.constLevel, r.constUnipolar != 0);
}

// After applyParams(): queue the changed words and
// write the current word of every ramping parameter back, because a module's setParam
// recomputes all its words. A patch load (force) writes every word and clears the queue.
void Chain::rampAfterApply (bool force) noexcept
{
    const int n = table.n;
    if (force || ! rampOn)
    {
        ramp.clear();
        for (int i = 0; i < n; ++i)
        {
            const Word w = rampTarget (i);
            rampCur[static_cast<std::size_t> (i)] = rampLast[static_cast<std::size_t> (i)] = w;
            if (slotAt (i).k == K::constant)
                rampWrite (i, w);
        }
        return;
    }
    for (int i = 0; i < n; ++i)
    {
        const auto si = static_cast<std::size_t> (i);
        const Word w = rampTarget (i);
        const int shift = rampShift (i);
        if (shift == 0)
        {
            ramp.cancel (i); // the module left the patch (a structural change)
            rampCur[si] = rampLast[si] = w;
            if (slotAt (i).k == K::constant)
                rampWrite (i, w);
            continue;
        }
        if (w == rampLast[si])
            continue;
        rampLast[si] = w;
        const auto f = ramp.queue (i, w, shift);
        if (f.id >= 0)
            rampWrite (f.id, f.target);
    }
    for (int e = 0; e < ParamRamp::numEntries; ++e)
        if (const int id = ramp.entry (e); id >= 0)
            rampWrite (id, rampCur[static_cast<std::size_t> (id)]);
}
} // namespace syd
