#include "core/patch.h"

#include <charconv>
#include <string>

namespace syd
{
Patch initPatch() noexcept
{
    Patch p;
    p.archSynthesis = pv::synthShared;
    p.midiVoices = 4;
    p.osc1 = OscParams {}; // OscA saw, coarse/fine/KBT 64
    p.vca = EnvParams { .shape = 0, .attack = 23, .decay = 77, .sustain = 127, .release = 51 }; // WP Vocoder
    p.voiceOutLevel = 127;
    p.voicePlus6 = 0;
    p.vocLevel = 98;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    return p;
}

namespace
{
struct Field
{
    std::string_view name;
    int* (*intField) (Patch&);
    GainStage* (*gainField) (Patch&);
};

#define FI(n, expr) Field { n, [] (Patch& p) -> int* { return &(expr); }, nullptr }
#define FG(n, expr) Field { n, nullptr, [] (Patch& p) -> GainStage* { return &(expr); } }
#define FROUTE(n, r) FI (n ".src", r.src), FI (n ".amount", r.amount), FI (n ".constLevel", r.constLevel), \
                     FI (n ".constUnipolar", r.constUnipolar)
#define FENV(n, e) FI (n ".shape", e.shape), FI (n ".attack", e.attack), FI (n ".decay", e.decay), \
                   FI (n ".sustain", e.sustain), FI (n ".release", e.release), FI (n ".invert", e.invert)
#define FCOMP(n, c) FI (n ".on", c.on), FI (n ".attack", c.attack), FI (n ".release", c.release), \
                    FI (n ".threshold", c.threshold), FI (n ".ratio", c.ratio), FI (n ".refLevel", c.refLevel), \
                    FI (n ".limiter", c.limiter), FI (n ".link", c.link)
#define FGATE(n, g) FI (n ".on", g.on), FI (n ".attack", g.attack), FI (n ".release", g.release), \
                    FI (n ".threshold", g.threshold), FI (n ".ratio", g.ratio), FI (n ".gate", g.gate), \
                    FI (n ".hold", g.hold), FI (n ".link", g.link), FI (n ".position", g.position)
#define FOSC(n, o) FI (n ".type", o.type), FI (n ".wave", o.wave), FI (n ".coarse", o.coarse), FI (n ".fine", o.fine), \
                   FI (n ".kbt", o.kbt), FI (n ".pw", o.pw), FI (n ".shape", o.shape), FI (n ".partials", o.partials), \
                   FI (n ".level", o.level), FROUTE ("route." n ".pitch1", o.pitch1), \
                   FROUTE ("route." n ".pitch2", o.pitch2), FROUTE ("route." n ".pwm", o.pwm), \
                   FROUTE ("route." n ".sync", o.sync)
#define FSLV(n, k) FI (n ".type", p.slv[k].type), FI (n ".master", p.slv[k].master), FI (n ".detune", p.slv[k].detune), \
                   FI (n ".fine", p.slv[k].fine), FI (n ".pw", p.slv[k].pw), FI (n ".level", p.slv[k].level), \
                   FROUTE ("route." n ".pwm", p.slv[k].pwm)
#define FLFO(n, k) FI (n ".on", p.lfo[k].on), FI (n ".mode", p.lfo[k].mode), FI (n ".rate", p.lfo[k].rate), \
                   FI (n ".range", p.lfo[k].range), FI (n ".wave", p.lfo[k].wave), FI (n ".phase", p.lfo[k].phase), \
                   FI (n ".mono", p.lfo[k].mono), FI (n ".unipolar", p.lfo[k].unipolar), \
                   FI (n ".resetOnGate", p.lfo[k].resetOnGate), FI (n ".slaveKind", p.lfo[k].slaveKind)
#define FOLFO(n, k) FI (n ".type", p.olfo[k].type), FI (n ".slaveKind", p.olfo[k].slaveKind), \
                    FI (n ".master", p.olfo[k].master), FI (n ".rate", p.olfo[k].rate), FI (n ".range", p.olfo[k].range), \
                    FI (n ".wave", p.olfo[k].wave), FI (n ".phase", p.olfo[k].phase), FI (n ".mono", p.olfo[k].mono), \
                    FROUTE ("route." n ".rateMod", p.olfo[k].rateMod)
#define FSB(k) FI ("sb.partial" #k ".detune", p.sb[k - 1].detune), FI ("sb.partial" #k ".fine", p.sb[k - 1].fine), \
               FI ("sb.partial" #k ".level", p.sb[k - 1].level), FI ("sb.partial" #k ".mute", p.sb[k - 1].mute)
#define FB(k) FI ("voc.band" #k, p.vocBands[k - 1])
#define FKEY(k) FI ("midi.startKey" #k, p.midiStartKey[k - 1])

const Field fields[] = {
    FI ("io.voiceInput", p.ioVoiceInput),
    FI ("hw.character", p.hwCharacter), FI ("hw.inputDrive", p.hwInputDrive), FI ("hw.adcNoise", p.hwAdcNoise),
    FI ("hw.dryDroop", p.hwDryDroop), FI ("hw.masterVolume", p.hwMasterVolume),
    FI ("arch.synthesis", p.archSynthesis),
    FI ("midi.voices", p.midiVoices), FI ("midi.bendRange", p.midiBendRange), FI ("midi.octaveShift", p.midiOctaveShift),
    FKEY (1), FKEY (2), FKEY (3), FKEY (4), FKEY (5), FKEY (6), FKEY (7), FKEY (8), FKEY (9), FKEY (10), FKEY (11),
    FKEY (12), FKEY (13), FKEY (14), FKEY (15), FKEY (16), FKEY (17), FKEY (18), FKEY (19), FKEY (20), FKEY (21),
    FKEY (22), FKEY (23), FKEY (24), FKEY (25), FKEY (26), FKEY (27), FKEY (28), FKEY (29), FKEY (30), FKEY (31),
    FKEY (32),

    FI ("mod.mix", p.modMix), FG ("mod.gainL", p.modGainL), FG ("mod.gainR", p.modGainR),
    FI ("mod.mixer.src1", p.modMixerSrc[0]), FI ("mod.mixer.src2", p.modMixerSrc[1]), FI ("mod.mixer.src3", p.modMixerSrc[2]),
    FI ("mod.mixer.level1", p.modMixerLevel[0]), FI ("mod.mixer.level2", p.modMixerLevel[1]),
    FI ("mod.mixer.level3", p.modMixerLevel[2]), FI ("mod.xfade", p.modXFade),
    FI ("mod.noise1.color", p.modNoise1Color), FI ("mod.noise2.color", p.modNoise2Color),
    FG ("vg.gain", p.vgGain),
    FI ("vf.type", p.vfType), FI ("vf.freqB", p.vfFreqB), FI ("vf.freqD", p.vfFreqD), FI ("vf.resD", p.vfResD),
    FI ("vf.outD", p.vfOutD),
    FI ("eq.on", p.eqOn), FI ("eq.freq", p.eqFreq), FI ("eq.gain", p.eqGain), FI ("eq.bw", p.eqBw), FI ("eq.inLevel", p.eqInLevel),
    FGATE ("gate.in", p.gateIn), FCOMP ("comp.in", p.compIn),

    FB (1), FB (2), FB (3), FB (4), FB (5), FB (6), FB (7), FB (8),
    FB (9), FB (10), FB (11), FB (12), FB (13), FB (14), FB (15), FB (16),
    FI ("voc.level", p.vocLevel), FI ("voc.emphasis", p.vocEmphasis), FI ("voc.monitor", p.vocMonitor),

    FOSC ("osc1", p.osc1), FOSC ("osc2", p.osc2),
    FSLV ("slv1", 0), FSLV ("slv2", 1), FSLV ("slv3", 2),
    FI ("noise.on", p.noiseOn), FI ("noise.color", p.noiseColor), FI ("noise.level", p.noiseLevel),
    FI ("cmix.type", p.cmixType), FI ("cmix.direct", p.cmixDirect),
    FI ("cmix.src1", p.cmixSrc[0]), FI ("cmix.src2", p.cmixSrc[1]), FI ("cmix.src3", p.cmixSrc[2]),
    FI ("mix.minus6", p.mixMinus6),
    FI ("cf.type", p.cfType), FI ("cf.mode", p.cfMode), FI ("cf.slope", p.cfSlope), FI ("cf.freq", p.cfFreq),
    FI ("cf.res", p.cfRes), FI ("cf.gc", p.cfGc), FI ("cf.kbt", p.cfKbt),
    FROUTE ("route.cf.fm1", p.cfFm1), FROUTE ("route.cf.fm2", p.cfFm2), FROUTE ("route.cf.resMod", p.cfResMod),
    FI ("cf.vowelL", p.cfVowelL), FI ("cf.vowelM", p.cfVowelM), FI ("cf.vowelR", p.cfVowelR),
    FI ("cf.vowelSel", p.cfVowelSel), FI ("cf.vowelFreq", p.cfVowelFreq), FI ("cf.vowelRes", p.cfVowelRes),
    FI ("cf.vowelIn", p.cfVowelIn), FROUTE ("route.cf.vowelNav", p.cfVowelNav), FROUTE ("route.cf.vowelFm", p.cfVowelFm),
    FI ("shelf.position", p.shelfPosition), FI ("shelf.freq", p.shelfFreq), FI ("shelf.gain", p.shelfGain),
    FI ("shelf.mode", p.shelfMode), FI ("shelf.inLevel", p.shelfInLevel),
    FI ("vca.on", p.vcaOn), FI ("vca.position", p.vcaPosition), FI ("vca.gate", p.vcaGate), FENV ("vca", p.vca),
    FI ("menv.on", p.menvOn), FENV ("menv", p.menv),
    FLFO ("lfo1", 0), FLFO ("lfo2", 1),
    FI ("vef.attack", p.vefAttack), FI ("vef.release", p.vefRelease),
    FI ("port.mode", p.portMode), FI ("port.time", p.portTime),
    FI ("vuv.on", p.vuvOn), FI ("vuv.lp", p.vuvLp), FI ("vuv.hp", p.vuvHp), FI ("vuv.attack", p.vuvAttack),
    FI ("vuv.release", p.vuvRelease), FI ("vuv.noiseColor", p.vuvNoiseColor),
    FI ("vuv.noiseLevel1", p.vuvNoiseLevel[0]), FI ("vuv.noiseLevel2", p.vuvNoiseLevel[1]),
    FI ("vuv.noiseLevel3", p.vuvNoiseLevel[2]),
    FG ("carrier.synthGain", p.carrierSynth), FG ("carrier.scR", p.carrierScR), FG ("carrier.mainL", p.carrierMainL),
    FI ("voice.outLevel", p.voiceOutLevel), FI ("voice.plus6", p.voicePlus6),

    FI ("post.on", p.postOn), FENV ("post", p.post),
    FI ("dry.mode", p.dryMode), FI ("dry.source", p.drySource), FI ("dry.xfade", p.dryXFade),
    FI ("dry.levelDry", p.dryLevelDry), FI ("dry.levelWet", p.dryLevelWet),
    FI ("outvca.on", p.outvcaOn), FI ("outvca.gate", p.outvcaGate), FENV ("outvca", p.outvca),
    FGATE ("gate.out", p.gateOut),
    FI ("od.on", p.odOn), FI ("od.amount", p.odAmount),
    FCOMP ("comp.out", p.compOut),
    FI ("ph.on", p.phOn), FI ("ph.rate", p.phRate), FI ("ph.lfo", p.phLfo), FI ("ph.center", p.phCenter),
    FI ("ph.feedback", p.phFeedback), FI ("ph.peaks", p.phPeaks), FI ("ph.spread", p.phSpread),
    FI ("ph.depth", p.phDepth), FI ("ph.inLevel", p.phInLevel),
    FI ("ch.on", p.chOn), FI ("ch.detune", p.chDetune), FI ("ch.amount", p.chAmount),
    FG ("pg.gain", p.pgGain),
    FI ("out.level", p.outLevel),

    // Blocks added for the exact presets
    FI ("post.position", p.postPosition),
    FI ("vph.on", p.vphOn), FI ("vph.rate", p.vphRate), FI ("vph.lfo", p.vphLfo), FI ("vph.center", p.vphCenter),
    FI ("vph.feedback", p.vphFeedback), FI ("vph.peaks", p.vphPeaks), FI ("vph.spread", p.vphSpread),
    FI ("vph.depth", p.vphDepth), FI ("vph.inLevel", p.vphInLevel),
    FROUTE ("route.ph.cfMod", p.phCfMod), FROUTE ("route.ph.spreadMod", p.phSpreadMod),
    FI ("pan.on", p.panOn), FI ("pan.pan", p.panPan), FROUTE ("route.pan.mod", p.panMod),
    FOLFO ("olfo1", 0), FOLFO ("olfo2", 1),
    FI ("ring.on", p.ringOn), FI ("ring.depth", p.ringDepth), FROUTE ("route.ring.depthMod", p.ringDepthMod),
    FI ("ring.efAttack", p.ringEfAttack), FI ("ring.efRelease", p.ringEfRelease),
    FI ("ring.oscCoarse", p.ringOscCoarse), FI ("ring.oscFine", p.ringOscFine), FI ("ring.oscKbt", p.ringOscKbt),
    FROUTE ("route.ring.oscPitch", p.ringOscPitch), FI ("ring.pan", p.ringPan),
    FROUTE ("route.ring.panMod", p.ringPanMod), FI ("ring.outLevel", p.ringOutLevel),
    FI ("ptrk.on", p.ptrkOn), FI ("ptrk.attack", p.ptrkAttack), FI ("ptrk.release", p.ptrkRelease),
    FG ("ptrk.gain", p.ptrkGain), FI ("ptrk.range", p.ptrkRange), FI ("ptrk.smooth", p.ptrkSmooth),
    FI ("sb.on", p.sbOn), FI ("sb.master", p.sbMaster), FI ("sb.mixin", p.sbMixin), FI ("sb.level", p.sbLevel),
    FROUTE ("route.sb.sync", p.sbSync),
    FSB (1), FSB (2), FSB (3), FSB (4), FSB (5), FSB (6),
    FI ("vca.module", p.vcaModule),
    FI ("drum.on", p.drumOn), FI ("drum.level", p.drumLevel),
    FI ("drum.osc1Pitch", p.drum.osc1Pitch), FI ("drum.osc2Dtune", p.drum.osc2Dtune),
    FI ("drum.osc1Decay", p.drum.osc1Decay), FI ("drum.osc2Decay", p.drum.osc2Decay),
    FI ("drum.osc1Level", p.drum.osc1Level), FI ("drum.osc2Level", p.drum.osc2Level),
    FI ("drum.filtFreq", p.drum.filtFreq), FI ("drum.filtRes", p.drum.filtRes), FI ("drum.filtSwp", p.drum.filtSwp),
    FI ("drum.filtDcy", p.drum.filtDcy), FI ("drum.filtType", p.drum.filtType), FI ("drum.bendAmt", p.drum.bendAmt),
    FI ("drum.bendDecay", p.drum.bendDecay), FI ("drum.click", p.drum.click), FI ("drum.noise", p.drum.noise),
    FI ("drum.mute", p.drum.mute),

    // P2 blocks
    FI ("cmix8.src1", p.cmix8Src[0]), FI ("cmix8.src2", p.cmix8Src[1]), FI ("cmix8.src3", p.cmix8Src[2]),
    FI ("cmix8.src4", p.cmix8Src[3]), FI ("cmix8.src5", p.cmix8Src[4]), FI ("cmix8.src6", p.cmix8Src[5]),
    FI ("cmix8.src7", p.cmix8Src[6]), FI ("cmix8.src8", p.cmix8Src[7]),
    FI ("fold.on", p.foldOn), FI ("fold.wrap", p.foldWrap), FI ("fold.selfMod", p.foldSelfMod),
    FI ("nkey.on", p.nkeyOn), FI ("nkey.attack", p.nkeyAttack), FI ("nkey.release", p.nkeyRelease),
    FI ("nkey.threshold", p.nkeyThreshold), FI ("nkey.ratio", p.nkeyRatio), FI ("nkey.gate", p.nkeyGate),
    FI ("nkey.hold", p.nkeyHold), FI ("nkey.filterMode", p.nkeyFilterMode), FI ("nkey.filterGc", p.nkeyFilterGc),
    FI ("nkey.filterFreq", p.nkeyFilterFreq), FI ("nkey.filterKbt", p.nkeyFilterKbt),
    FI ("nkey.filterRes", p.nkeyFilterRes), FI ("nkey.filterSlope", p.nkeyFilterSlope), FI ("nkey.level", p.nkeyLevel),
    FI ("vdiv.on", p.vdivOn), FI ("vdiv.trimFreq", p.vdivTrimFreq), FI ("vdiv.trimRes", p.vdivTrimRes),
    FI ("vdiv.trimGc", p.vdivTrimGc), FI ("vdiv.divA", p.vdivDivA), FI ("vdiv.divB", p.vdivDivB),
    FI ("vdiv.aFreq", p.vdivAFreq), FI ("vdiv.aKbt", p.vdivAKbt), FI ("vdiv.aRes", p.vdivARes),
    FI ("vdiv.aLevel", p.vdivALevel), FI ("vdiv.bFreq", p.vdivBFreq), FI ("vdiv.bKbt", p.vdivBKbt),
    FI ("vdiv.bRes", p.vdivBRes), FI ("vdiv.bLevel", p.vdivBLevel),
    FROUTE ("route.vdiv.aFm", p.vdivAFm), FROUTE ("route.vdiv.bFm", p.vdivBFm),

    // Blocks of the web archive presets
    FROUTE ("route.slv1.fma", p.slv[0].fma), FROUTE ("route.slv2.fma", p.slv[1].fma),
    FROUTE ("route.slv3.fma", p.slv[2].fma),
    FI ("slv4.type", p.slv4.type), FI ("slv4.master", p.slv4.master), FI ("slv4.detune", p.slv4.detune),
    FI ("slv4.fine", p.slv4.fine), FI ("slv4.pw", p.slv4.pw), FI ("slv4.level", p.slv4.level),
    FROUTE ("route.slv4.pwm", p.slv4.pwm), FROUTE ("route.slv4.fma", p.slv4.fma),
    FI ("vf.freqF", p.vfFreqF), FI ("vf.kbtF", p.vfKbtF), FI ("vf.resF", p.vfResF), FI ("vf.slopeF", p.vfSlopeF),
    FG ("vg.postGain", p.vgPostGain), FI ("vef.tap", p.vefTap),
    FI ("dryf.mode", p.dryfMode), FI ("dryf.gc", p.dryfGc), FI ("dryf.freq", p.dryfFreq), FI ("dryf.kbt", p.dryfKbt),
    FI ("dryf.res", p.dryfRes), FI ("dryf.slope", p.dryfSlope),
    FI ("vpt.on", p.vptOn), FI ("vpt.filterFreq", p.vptFilterFreq), FI ("vpt.filterRes", p.vptFilterRes),
    FI ("vpt.filterGc", p.vptFilterGc), FI ("vpt.filterOut", p.vptFilterOut), FI ("vpt.efAttack", p.vptEfAttack),
    FI ("vpt.efRelease", p.vptEfRelease), FI ("vpt.portTime", p.vptPortTime),
    FI ("vuv.xfade", p.vuvXFade), FI ("vuv.mod", p.vuvMod), FI ("vuv.swap", p.vuvSwap),
    FI ("vuv.noiseDirect", p.vuvNoiseDirect),
    // Candidate blocks
    FI ("omix.on", p.omixOn), FI ("omix.levelDry", p.omixLevelDry), FI ("omix.levelL", p.omixLevelL),
    FI ("omix.levelR", p.omixLevelR),
    FI ("noise.hpOn", p.noiseHpOn), FI ("noise.hpFreq", p.noiseHpFreq),
    FI ("spk.on", p.spkOn), FI ("spk.trig", p.spkTrig), FI ("spk.freq", p.spkFreq), FI ("spk.kbt", p.spkKbt),
    FI ("spk.res", p.spkRes), FI ("spk.shift", p.spkShift), FI ("spk.level", p.spkLevel), FROUTE ("route.spk.fm", p.spkFm),
    FI ("csw.on", p.cswOn), FI ("csw.level", p.cswLevel),
    FI ("voice.polyMix", p.polyMixOn), FI ("voice.polyLevelL", p.polyLevelL), FI ("voice.polyLevelR", p.polyLevelR),
    FI ("osc1.timbre", p.oscTimbre[0]), FI ("osc2.timbre", p.oscTimbre[1]),
    FI ("fbank.freq1", p.fbFreq[0]), FI ("fbank.freq2", p.fbFreq[1]), FI ("fbank.freq3", p.fbFreq[2]),
    FI ("fbank.res1", p.fbRes[0]), FI ("fbank.res2", p.fbRes[1]), FI ("fbank.res3", p.fbRes[2]),
    FI ("fbank.gc1", p.fbGc[0]), FI ("fbank.gc2", p.fbGc[1]), FI ("fbank.gc3", p.fbGc[2]),
    FI ("fbank.level1", p.fbLevel[0]), FI ("fbank.level2", p.fbLevel[1]), FI ("fbank.level3", p.fbLevel[2]),
    FI ("fbank.dFreq", p.fbDFreq), FI ("fbank.dKbt", p.fbDKbt), FI ("fbank.dRes", p.fbDRes),
    FI ("fbank.levelHp", p.fbLevelHp), FI ("fbank.levelBp", p.fbLevelBp), FI ("fbank.levelLp", p.fbLevelLp),
    FI ("dry.hpStages", p.dryHpStages), FI ("dry.hp1Freq", p.dryHpFreq[0]), FI ("dry.hp1Res", p.dryHpRes[0]),
    FI ("dry.hp1Gc", p.dryHpGc[0]), FI ("dry.hp2Freq", p.dryHpFreq[1]), FI ("dry.hp2Res", p.dryHpRes[1]),
    FI ("dry.hp2Gc", p.dryHpGc[1]), FG ("dry.gain", p.dryGain), FI ("dry.wetFirst", p.dryWetFirst),
    FI ("comp.out.position", p.compOutPosition),
    FI ("dry.vowelOn", p.dryVowelOn), FI ("dry.vowelL", p.dryVowelL), FI ("dry.vowelM", p.dryVowelM),
    FI ("dry.vowelR", p.dryVowelR), FI ("dry.vowelIn", p.dryVowelIn), FI ("dry.vowelSel", p.dryVowelSel),
    FI ("dry.vowelFreq", p.dryVowelFreq), FI ("dry.vowelRes", p.dryVowelRes),
    FROUTE ("route.dry.vowelNav", p.dryVowelNav), FROUTE ("route.dry.vowelFm", p.dryVowelFm),
    FI ("dry.envOn", p.dryEnvOn), FENV ("dry.env", p.dryEnv),
    FI ("vg.position", p.vgPosition), FI ("ofc.on", p.ofcOn), FI ("ofc.freq", p.ofcFreq), FI ("ofc.res", p.ofcRes),
    FI ("ofc.gc", p.ofcGc), FI ("ofc.levelHp", p.ofcLevelHp), FI ("ofc.levelBp", p.ofcLevelBp),
    FI ("ofc.levelLp", p.ofcLevelLp),
    // More candidate blocks
    FI ("lfo1.master", p.lfo[0].master), FI ("lfo2.master", p.lfo[1].master),
    FI ("nshelf.on", p.nshelfOn), FI ("nshelf.freq", p.nshelfFreq), FI ("nshelf.gain", p.nshelfGain),
    FI ("nshelf.mode", p.nshelfMode), FI ("nshelf.inLevel", p.nshelfInLevel),
    FI ("oeq.on", p.oeqOn), FI ("oeq.freq", p.oeqFreq), FI ("oeq.gain", p.oeqGain), FI ("oeq.bw", p.oeqBw),
    FI ("oeq.inLevel", p.oeqInLevel),
    FI ("vf.freqA", p.vfFreqA), FI ("sub.on", p.subOn), FI ("sub.trig", p.subTrig),
    FI ("sub.offsetA", p.subOffset[0]), FI ("sub.unipolarA", p.subUnipolar[0]), FI ("sub.levelA", p.subLevel[0]),
    FI ("sub.offsetB", p.subOffset[1]), FI ("sub.unipolarB", p.subUnipolar[1]), FI ("sub.levelB", p.subLevel[1]),
    FI ("vca.smooth", p.vcaSmooth), FI ("vca.shift", p.vcaShift),
    FI ("vsh1.on", p.vshOn[0]), FI ("vsh1.freq", p.vshFreq[0]), FI ("vsh1.gain", p.vshGain[0]),
    FI ("vsh1.mode", p.vshMode[0]), FI ("vsh1.inLevel", p.vshInLevel[0]),
    FI ("vsh2.on", p.vshOn[1]), FI ("vsh2.freq", p.vshFreq[1]), FI ("vsh2.gain", p.vshGain[1]),
    FI ("vsh2.mode", p.vshMode[1]), FI ("vsh2.inLevel", p.vshInLevel[1]),
    FI ("cch.on", p.cchOn), FI ("cch.detune", p.cchDetune), FI ("cch.amount", p.cchAmount),
    FI ("cch.levelL", p.cchLevelL), FI ("cch.levelR", p.cchLevelR),
    FI ("osw.on", p.oswOn), FI ("osw.level", p.oswLevel), FI ("ogc.on", p.ogcOn), FI ("ogc.shift", p.ogcShift),
    FI ("ogc.ctl", p.ogcCtl),
    FI ("vsm.on", p.vsmOn), FI ("vsm.amp", p.vsmAmp), FI ("vsm.time", p.vsmTime),
    FROUTE ("route.dry.xfadeMod", p.dryXfMod),
};

#undef FI
#undef FG
#undef FROUTE
#undef FENV
#undef FCOMP
#undef FGATE
#undef FOSC
#undef FSLV
#undef FLFO
#undef FOLFO
#undef FSB
#undef FB

constexpr std::string_view lawNames[numGainLaws] = { "mixer", "amp", "levmult", "xfade1", "xfade2",
                                                     "outlevel", "polyareain", "db" };

bool parseInt (std::string_view s, int& out)
{
    const auto r = std::from_chars (s.data(), s.data() + s.size(), out);
    return r.ec == std::errc() && r.ptr == s.data() + s.size();
}

bool parseGain (std::string_view s, GainStage& g)
{
    if (s == "off")
    {
        g = GainStage::off();
        return true;
    }
    g = GainStage::unity();
    if (s == "unity")
        return true;
    while (! s.empty())
    {
        const auto comma = s.find (',');
        const auto item = s.substr (0, comma);
        s = comma == std::string_view::npos ? std::string_view {} : s.substr (comma + 1);
        const auto colon = item.find (':');
        if (colon == std::string_view::npos || g.count >= GainStage::maxStages)
            return false;
        int law = -1, value = 0;
        for (int k = 0; k < numGainLaws; ++k)
            if (lawNames[k] == item.substr (0, colon))
                law = k;
        if (law < 0 || ! parseInt (item.substr (colon + 1), value))
            return false;
        g.add (law, value);
    }
    return true;
}
} // namespace

bool setPatchField (Patch& p, std::string_view name, std::string_view value)
{
    for (const auto& f : fields)
    {
        if (f.name != name)
            continue;
        if (f.intField != nullptr)
            return parseInt (value, *f.intField (p));
        return parseGain (value, *f.gainField (p));
    }
    return false;
}

int patchValueIndex (std::string_view name)
{
    // "field" for an integer field, "field[k]" for stage k of a gain stage.
    int stage = 0;
    const auto open = name.find ('[');
    const bool bracket = open != std::string_view::npos;
    if (bracket)
    {
        if (name.back() != ']' || ! parseInt (name.substr (open + 1, name.size() - open - 2), stage)
            || stage < 0 || stage >= GainStage::maxStages)
            return -1;
        name = name.substr (0, open);
    }
    for (std::size_t i = 0; i < std::size (fields); ++i)
        if (fields[i].name == name)
            return (fields[i].gainField != nullptr) == bracket
                       ? static_cast<int> (i) * GainStage::maxStages + stage
                       : -1;
    return -1;
}

int* patchValue (Patch& p, int index) noexcept
{
    if (index < 0 || index >= static_cast<int> (std::size (fields)) * GainStage::maxStages)
        return nullptr;
    const auto& f = fields[static_cast<std::size_t> (index / GainStage::maxStages)];
    const int stage = index % GainStage::maxStages;
    if (f.intField != nullptr)
        return stage == 0 ? f.intField (p) : nullptr;
    auto* g = f.gainField (p);
    return stage < g->count ? &g->stages[static_cast<std::size_t> (stage)].value : nullptr;
}

const int* patchValue (const Patch& p, int index) noexcept
{
    return patchValue (const_cast<Patch&> (p), index);
}

std::span<const std::string_view> patchFieldNames()
{
    static const auto names = [] {
        std::array<std::string_view, std::size (fields)> n {};
        for (std::size_t i = 0; i < std::size (fields); ++i)
            n[i] = fields[i].name;
        return n;
    }();
    return names;
}
} // namespace syd
