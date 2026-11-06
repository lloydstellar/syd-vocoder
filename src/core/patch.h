// Syd Vocoder patch: every parameter of the fixed signal chain as raw Nord values
// (0..127 etc.), plus block on/off switches and the position switches. Raw values are
// converted to coefficients only inside the module classes, with the Nord's own laws.
// initPatch() is the plugin's init sound.
//
// Field names (patchFields()) are used by the test vectors and the preset files. Where
// the chain needs the Nord module form to stay sample-exact, the patch stores that form.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace syd
{
// ---- Gain stages ------------------------------------------------------------------
// A chain of small Nord gain modules, applied in order, each saturating.
enum GainLaw : int
{
    lawMixer = 0,      // one Mixer3 input at level v: lc(v)
    lawAmp = 1,        // Amplifier gain v: 2^((v-64)/32)
    lawLevMult = 2,    // LevMult unipolar v: lc(v)
    lawXFade1 = 3,     // X-Fade input 1 at crossfade v: (1-F)/2
    lawXFade2 = 4,     // X-Fade input 2 at crossfade v: (1+F)/2
    lawOutLevel = 5,   // 1Output/2Outputs Level v into an empty bus
    lawPolyAreaIn = 6, // PolyAreaIn: v = 0 x1, v = 1 x2 (+6 dB)
    lawDb = 7,         // plugin gain, v in 0.1 dB (not a Nord module; float, then rounded)
    numGainLaws
};

struct GainStage
{
    static constexpr int maxStages = 4;
    struct Stage
    {
        int law = lawMixer;
        int value = 127;
        bool operator== (const Stage&) const = default;
    };
    bool on = true;   // off = gain 0 (source not connected)
    int count = 0;    // 0 = exactly 0 dB (a cable)
    std::array<Stage, maxStages> stages {};

    static GainStage unity() noexcept { return {}; }
    static GainStage off() noexcept { GainStage g; g.on = false; return g; }
    GainStage& add (int law, int value) noexcept
    {
        if (count < maxStages)
            stages[static_cast<std::size_t> (count++)] = { law, value };
        return *this;
    }
    bool operator== (const GainStage&) const = default;
};

// ---- Enumerations (stored as int in the patch) ----------------------------------------
namespace pv
{
// io.voiceInput
enum { voiceMonoL = 0, voiceStereo = 1 };
// arch.synthesis
enum { synthPerVoice = 0, synthShared = 1 };
// mod.mix
enum { modDirect = 0, modMixer3 = 1, modXFade = 2 };
// mod.mixer.srcN
enum { modSrcOff = 0, modSrcVoiceL = 1, modSrcVoiceR = 2, modSrcNoise1 = 3, modSrcNoise2 = 4 };
// vf.type (vfFilterF: web archive presets; vfFilterA: more candidate presets, MultiVoc)
enum { vfOff = 0, vfFilterB = 1, vfFilterD = 2, vfFilterF = 3, vfFilterA = 4 };
// vf.outD, cf.mode for FilterC/FilterD outputs
enum { outLP = 0, outBP = 1, outHP = 2 };
// oscN.type
// (oscFormant: FormantOsc, added for the candidate presets, HarmonySisters)
enum { oscOff = 0, oscMaster = 1, oscA = 2, oscB = 3, oscSpectral = 4, oscFormant = 5 };
// slvN.type
// (slvSine: OscSlvE, added for the candidate presets, PulseVocoder)
enum { slvOff = 0, slvSaw = 1, slvPulse = 2, slvSine = 3 };
// cmix.type
enum { cmixDirect = 0, cmixMixer3 = 1, cmixMixer8 = 2 };
// carrier mixer sources (cmix.direct, cmix.srcN, sb.mixin); Mixer8 slot k reads source k
// (SineBank and DrumSynth: added for the exact presets, Mixer8 slots 7 and 8)
// (noise key and voice divider paths: the P2 blocks C9 and C10; a Mixer8 slot reads the
// source cmix8.srcK, by default source K-1)
enum { csrcOsc1 = 0, csrcOsc2 = 1, csrcSlv1 = 2, csrcSlv2 = 3, csrcSlv3 = 4, csrcNoise = 5, csrcSineBank = 6,
       csrcDrum = 7, csrcNoiseKey = 8, csrcDivA = 9, csrcDivB = 10,
       csrcSlv4 = 11, // web archive presets: slave 4
       csrcSpike = 12, // candidate presets: the C11 spike pulse (PulseVocoder)
       csrcSubA = 13, csrcSubB = 14, // more candidate presets: the C13 sub-octave squares (MultiVoc)
       numCarrierSources, csrcOff = 99 };
// cf.type (cfFilterB: added for the web archive presets, FilterB 87 as the C4 carrier
// filter, cf.freq is its Frequency; also used by hazardvocodermix3_V2) (cfFormantBank: the C4 formant bank, HarmonySisters)
enum { cfOff = 0, cfFilterE = 1, cfFilterF = 2, cfFilterC = 3, cfFilterD = 4, cfVowel = 5, cfFilterB = 6, cfFormantBank = 7 };
// shelf.position
enum { shelfOff = 0, shelfCarrier = 1, shelfOutput = 2 };
// vca.position
enum { vcaAfterFilter = 0, vcaBeforeFilter = 1 };
// vca.gate, outvca.gate
enum { gateKeyboard = 0, gateVoiceEnv = 1 };
// lfoN.mode
enum { lfoMaster = 0, lfoSlave = 1 };
// lfoN.master (more candidate presets): a slave LFO's master is the default master word or
// the Slv word of oscillator 1 or 2 of its voice
enum { lfoMasterDefault = 0, lfoMasterOsc1 = 1, lfoMasterOsc2 = 2 };
// lfoN.slaveKind, olfoN.slaveKind: LFOSlvA (80), LFOSlvB (27, saw), LFOSlvC (28, sine), LFOSlvE (30, tri)
enum { slaveA = 0, slaveB = 1, slaveC = 2, slaveE = 3 };
// olfoN.type: output LFOs (one common instance each)
enum { olfoOff = 0, olfoLfoA = 1, olfoLfoC = 2, olfoSlave = 3 };
// post.position: after the synthesis (per voice) or after O3 (on the output);
// postAfterOmix (candidate presets): after the O13 output mixer behind the chorus
// postBeforeDry (candidate presets): on the wet input of O2, after O7 at comp.out.position 1
enum { postAfterSynth = 0, postAfterShelf = 1, postAfterOmix = 2, postBeforeDry = 3 };
// vca.module: the C5 envelope module (envSmoothGate: more candidate presets, MultiVoc)
enum { envAdsr = 0, envModEnv = 1, envSmoothGate = 2 };
// port.mode
enum { portOff = 0, portA = 1, portB = 2 };
// dry.mode
enum { dryOff = 0, dryXFade = 1, dryMixer3 = 2 };
// dry.source (dryFilterE: the raw voice through a FilterE, web archive candidates; dryCarrier:
// the section's carrier as it enters the vocoder synthesis, more candidate presets)
enum { dryRaw = 0, dryProcessed = 1, dryFilterE = 2, dryCarrier = 3 };
// slvN.master (slaveNoMaster: Mst unpatched, reads the default master word 0x01C20C, web archive presets)
enum { slaveOsc1 = 0, slaveOsc2 = 1, slaveNoMaster = 2 };
// vef.tap: after B3 (0) or after vg.postGain (1, web archive candidates)
enum { vefAfterB3 = 0, vefAfterPostGain = 1 };
// gate.out.position
enum { gatePre = 0, gatePost = 1 };
// route sources
// (9.. added for the exact presets: output LFOs, the ring-path envelope follower, the pitch
// tracker, the raw voice Input L as a sync signal)
enum { srcNone = 0, srcLfo1 = 1, srcLfo2 = 2, srcVoiceEnv = 3, srcModEnv = 4, srcVcaEnv = 5,
       srcOutEnv = 6, srcPortamento = 7, srcConst = 8, srcOutLfo1 = 9, srcOutLfo2 = 10, srcRingEnv = 11,
       srcPitchTrack = 12, srcVoiceIn = 13,
       srcVoicePitch = 14, // web archive candidates: the voice level path (vpt.*)
       srcVoiceEnvSmooth = 15, // more candidate presets: the smoothed voice envelope (vsm.*)
       numRouteSources };
} // namespace pv

// A modulation route into one Nord input: source, the input's amount knob (written to
// the module parameter that scales that input) and, for source Const, a Constant module.
struct Route
{
    int src = pv::srcNone;
    int amount = 0;       // raw 0..127, the destination module's MA parameter
    int constLevel = 64;  // Constant module (type 43) value 0..127
    int constUnipolar = 0;
    bool operator== (const Route&) const = default;
};

// ADSR-Env (type 20) parameters.
struct EnvParams
{
    int shape = 0; // 0 Log, 1 Lin, 2 Exp
    int attack = 0, decay = 0, sustain = 64, release = 0, invert = 0;
    bool operator== (const EnvParams&) const = default;
};

// Compressor (type 21) parameters. on = 0: the block is not in the chain.
struct CompParams
{
    int on = 0;
    int attack = 0, release = 20, threshold = 20, ratio = 20, refLevel = 30, limiter = 12;
    int link = 0; // right channel carries the vocoder output (B8 only)
    bool operator== (const CompParams&) const = default;
};

// Expander/Gate (type 105) parameters.
struct GateParams
{
    int on = 0;
    int attack = 0, release = 20, threshold = 24, ratio = 20, gate = 0, hold = 0;
    int link = 0;     // B7: right channel carries the vocoder output
    int position = 0; // O5: pv::gatePre / pv::gatePost
    bool operator== (const GateParams&) const = default;
};

struct OscParams
{
    int type = pv::oscA;
    int wave = 2; // 0 sine, 1 tri, 2 saw, 3 square (OscA, OscB)
    int coarse = 64, fine = 64;
    int kbt = 64; // OscA/OscB 0..127; MasterOsc/SpectralOsc 0/1
    int pw = 64;  // OscA PW knob
    int shape = 64, partials = 1; // SpectralOsc
    int level = 127;              // carrier mixer level (mixer law)
    Route pitch1, pitch2, pwm;    // pitch inputs (Pitch MA 1/2), PW mod input (PW MA)
    Route sync;                   // OscA sync input (only src is used; added for syncVocoder)
    static OscParams off() noexcept
    {
        OscParams o;
        o.type = pv::oscOff;
        return o;
    }
    bool operator== (const OscParams&) const = default;
};

struct SlaveParams
{
    int type = pv::slvOff;
    int master = 0; // 0 = Osc 1, 1 = Osc 2, 2 = none (pv::slaveNoMaster)
    int detune = 64, fine = 64, pw = 64;
    int level = 127;
    Route pwm; // OscSlvB PW mod input
    Route fma; // OscSlvC FMA input, amount = FM amount (web archive candidates)
    bool operator== (const SlaveParams&) const = default;
};

struct LfoParams
{
    int on = 0;
    int mode = pv::lfoMaster;
    int rate = 64, range = 1, wave = 0, phase = 64, mono = 0;
    int unipolar = 0, resetOnGate = 0;
    int slaveKind = pv::slaveA; // mode slave: which slave module (added for the exact presets)
    int master = pv::lfoMasterDefault; // mode slave: its master (more candidate presets)
    bool operator== (const LfoParams&) const = default;
};

// A Morph result between two whole steps of a parameter (src/core/preset.h): the DSP
// word the Nord writes for the patch value with patchValueIndex() `index`.
struct MorphWord
{
    int index = -1; // -1: unused
    int32_t word = 0;
    bool operator== (const MorphWord&) const = default;
};

// An output LFO (common area, one instance): LFOA, LFOC or a slave LFO whose master is
// the default word or output LFO 1's Slv output.
struct OutLfoParams
{
    int type = pv::olfoOff;
    int slaveKind = pv::slaveA;
    int master = 0; // slave: 0 = default master word, 1 = output LFO 1's Slv output
    int rate = 64, range = 1, wave = 0, phase = 64, mono = 0;
    Route rateMod; // LFOA/LFOC Rate mod input: source and the Rate mod knob
    bool operator== (const OutLfoParams&) const = default;
};

// One partial of the OscSineBank (type 106).
struct SineBankPartial
{
    int detune = 64, fine = 64, level = 100, mute = 0;
    bool operator== (const SineBankPartial&) const = default;
};

// DrumSynth (type 58) parameters, raw values in the module's order.
struct DrumParams
{
    int osc1Pitch = 0, osc2Dtune = 0, osc1Decay = 16, osc2Decay = 16, osc1Level = 16, osc2Level = 16;
    int filtFreq = 16, filtRes = 16, filtSwp = 16, filtDcy = 16, filtType = 0;
    int bendAmt = 16, bendDecay = 16, click = 16, noise = 16, mute = 0;
    bool operator== (const DrumParams&) const = default;
};

struct Patch
{
    // ---- Global and I/O (4.1) ----
    int ioVoiceInput = pv::voiceMonoL;
    // Hooks for the converter models B1/O12 (not implemented yet; the clean "Off" path runs).
    int hwCharacter = 0, hwInputDrive = 0, hwAdcNoise = 1, hwDryDroop = 1, hwMasterVolume = 127;
    int archSynthesis = pv::synthPerVoice;
    int midiVoices = 1;
    int midiBendRange = 2;
    int midiOctaveShift = 2; // 2 = no shift
    // Key of each voice before it plays: the patch's [CurrentNoteDump] (poly triples), which
    // the Nord writes to every voice's Note output at the patch load; 64 when the file has
    // no triple for the voice.
    std::array<int, 32> midiStartKey { 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
                                       64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64 };

    // ---- Modulator path (4.2) ----
    int modMix = pv::modDirect;
    GainStage modGainL = GainStage::unity(), modGainR = GainStage::off(); // Direct mode
    std::array<int, 3> modMixerSrc { pv::modSrcVoiceL, pv::modSrcVoiceR, pv::modSrcOff }; // Mixer3 mode
    std::array<int, 3> modMixerLevel { 127, 127, 127 };
    int modXFade = 64; // X-Fade mode: in1 = voice L, in2 = voice R
    int modNoise1Color = 0, modNoise2Color = 0;
    GainStage vgGain = GainStage::unity();
    int vfType = pv::vfOff;
    int vfFreqB = 64, vfFreqD = 60, vfResD = 0, vfOutD = pv::outLP;
    int eqOn = 0, eqFreq = 60, eqGain = 64, eqBw = 0, eqInLevel = 127;
    GateParams gateIn;
    CompParams compIn;

    // ---- Vocoder (4.3) ----
    std::array<int, 16> vocBands { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    int vocLevel = 64, vocEmphasis = 1, vocMonitor = 0;

    // ---- Carrier (4.4) ----
    OscParams osc1, osc2 = OscParams::off();
    std::array<SlaveParams, 3> slv {};
    int noiseOn = 0, noiseColor = 0, noiseLevel = 0;
    int cmixType = pv::cmixDirect;
    int cmixDirect = pv::csrcOsc1;
    std::array<int, 3> cmixSrc { pv::csrcOsc1, pv::csrcOff, pv::csrcOff }; // Mixer3 slots
    int mixMinus6 = 0; // Mixer8 -6 dB
    int cfType = pv::cfOff;
    int cfMode = 0, cfSlope = 1, cfFreq = 60, cfRes = 0, cfGc = 1, cfKbt = 64;
    Route cfFm1, cfFm2, cfResMod; // FilterE/F/D frequency mod inputs, FilterE resonance mod
    int cfVowelL = 0, cfVowelM = 1, cfVowelR = 2, cfVowelSel = 64, cfVowelFreq = 64, cfVowelRes = 64, cfVowelIn = 100;
    Route cfVowelNav, cfVowelFm; // VocalFilter navigator and frequency mod inputs
    int shelfPosition = pv::shelfOff;
    int shelfFreq = 60, shelfGain = 64, shelfMode = 0, shelfInLevel = 127;
    int vcaOn = 1, vcaPosition = pv::vcaAfterFilter, vcaGate = pv::gateKeyboard;
    EnvParams vca;
    int menvOn = 0;
    EnvParams menv;
    std::array<LfoParams, 2> lfo {};
    int vefAttack = 0, vefRelease = 20;
    int portMode = pv::portOff, portTime = 64;
    int vuvOn = 0, vuvLp = 52, vuvHp = 100, vuvAttack = 0, vuvRelease = 20, vuvNoiseColor = 41;
    std::array<int, 3> vuvNoiseLevel { 127, 127, 127 }; // Mixer3 with the noise on all inputs
    GainStage carrierSynth = GainStage::unity(), carrierScR = GainStage::off(), carrierMainL = GainStage::off();
    int voiceOutLevel = 127, voicePlus6 = 0;

    // ---- Output (4.5) ----
    int postOn = 0;
    EnvParams post;
    int dryMode = pv::dryOff, drySource = pv::dryRaw, dryXFade = 127, dryLevelDry = 0, dryLevelWet = 127;
    int outvcaOn = 0, outvcaGate = pv::gateKeyboard;
    EnvParams outvca;
    GateParams gateOut;
    int odOn = 0, odAmount = 0;
    CompParams compOut;
    int phOn = 0, phRate = 60, phLfo = 0, phCenter = 64, phFeedback = 64, phPeaks = 0, phSpread = 64, phDepth = 64,
        phInLevel = 127;
    int chOn = 0, chDetune = 64, chAmount = 64;
    GainStage pgGain = GainStage::unity();
    int outLevel = 100;

    // ---- Morph (src/core/preset.h) ----
    // Written by makePatch(), not part of preset files or patchFieldNames(). Supported
    // targets: the oscillators' and pulse slaves' amount, PW and KBT words (chain.cpp).
    static constexpr int maxMorphWords = 8;
    std::array<MorphWord, maxMorphWords> morphWords {};

    // ---- Blocks added for further presets ----
    // Everything below defaults to off.
    // O1 position: pv::postAfterSynth or pv::postAfterShelf (after O2 and O3, keyedvocoder).
    int postPosition = pv::postAfterSynth;
    // Voice phaser: a Phaser (type 102) on the modulator after B8 (syncVocoder).
    int vphOn = 0, vphRate = 60, vphLfo = 0, vphCenter = 64, vphFeedback = 64, vphPeaks = 0, vphSpread = 64,
        vphDepth = 64, vphInLevel = 127;
    // O8 phaser modulation inputs; amount = the Phaser's Center freq mod / Spread mod knob (AI Voc Phase).
    Route phCfMod, phSpreadMod;
    // Autopan: a Pan (type 47) after O10 (AI Voc Phase).
    int panOn = 0, panPan = 64;
    Route panMod; // amount = Pan mod knob
    // Two output LFOs (AI Voc Phase, 2vocringmod).
    std::array<OutLfoParams, 2> olfo {};
    // Ring path (2vocringmod): processed voice -> RingMod (type 117) with an OscC (type 9)
    // on voice 0's note -> Pan -> its own 2Output level, added to the bus after the main
    // output. The EnvFollower (type 71) on the processed voice is route source srcRingEnv.
    int ringOn = 0, ringDepth = 64;
    Route ringDepthMod; // amount = RingMod depth mod knob
    int ringEfAttack = 0, ringEfRelease = 20;
    int ringOscCoarse = 64, ringOscFine = 64, ringOscKbt = 1;
    Route ringOscPitch; // amount = OscC pitch mod knob
    int ringPan = 64;
    Route ringPanMod; // amount = Pan mod knob
    int ringOutLevel = 100;
    // Pitch tracker (Kurt Voco): EnvFollower on the B4 output -> gain stage -> PartialGen
    // (type 22) -> Smooth (type 39); route source srcPitchTrack.
    int ptrkOn = 0, ptrkAttack = 0, ptrkRelease = 20;
    GainStage ptrkGain = GainStage::unity();
    int ptrkRange = 64, ptrkSmooth = 64;
    // OscSineBank (type 106), carrier source csrcSineBank (syncVocoder): master = Osc 1 or
    // Osc 2's Slv word, mix input = a carrier source, sync = a route source.
    int sbOn = 0, sbMaster = 0, sbMixin = pv::csrcOff, sbLevel = 127; // sbLevel: carrier mixer level
    Route sbSync;
    std::array<SineBankPartial, 6> sb {};
    // C5 envelope module (Vocoder by Steve Hunt): pv::envAdsr or pv::envModEnv (Mod-Env,
    // type 23, mod inputs unconnected; vca.shape is not used). Its env output is route
    // source srcVcaEnv, so one Mod-Env can be both VCA and filter FM source.
    int vcaModule = pv::envAdsr;
    // DrumSynth per voice (Vocoder by Steve Hunt), carrier source csrcDrum: trig = the
    // keyboard gate, pitch = the note, velocity unconnected. drumLevel: carrier mixer level.
    int drumOn = 0, drumLevel = 127;
    DrumParams drum;

    // ---- Blocks B6, C9, C10 ----
    // Everything below defaults to off. Raw Nord values of the modules named.
    // Mixer8 slot k (0..7) reads carrier source cmix8Src[k] at that source's level
    // (pv::csrcOff: nothing); the default is the old fixed order, slot k = source k.
    std::array<int, 8> cmix8Src { 0, 1, 2, 3, 4, 5, 6, 7 };
    // B6 voice fold (Cylon): WaveWrap (type 74) after B5, its mod input on its own input.
    int foldOn = 0, foldWrap = 0, foldSelfMod = 0; // Wrap gain, Wrap MA
    // C9 noise key (Smoky Robot MJ), per voice, carrier source csrcNoiseKey: the C2 noise
    // (noise.on, noise.color) into an Expander (type 105, SC Active) whose sidechain is
    // the B2 output through a FilterE (type 51, KBT from the voice's note). nkeyLevel is
    // its carrier mixer level.
    int nkeyOn = 0;
    int nkeyAttack = 0, nkeyRelease = 20, nkeyThreshold = 24, nkeyRatio = 20, nkeyGate = 0, nkeyHold = 0;
    int nkeyFilterMode = 0, nkeyFilterGc = 1, nkeyFilterFreq = 60, nkeyFilterKbt = 64, nkeyFilterRes = 0,
        nkeyFilterSlope = 1;
    int nkeyLevel = 127;
    // C10 voice divider (VoiceOctivider): the B8 left output through a FilterC (type 50,
    // LP output) clocks two ClkDiv (type 69, divide by v+1); each output through its own
    // per-voice FilterD (type 49, LP output, KBT from the note, FM from a route) is
    // carrier source csrcDivA / csrcDivB at its mixer level.
    int vdivOn = 0, vdivTrimFreq = 60, vdivTrimRes = 0, vdivTrimGc = 1, vdivDivA = 0, vdivDivB = 0;
    int vdivAFreq = 60, vdivAKbt = 64, vdivARes = 0, vdivALevel = 127;
    int vdivBFreq = 60, vdivBKbt = 64, vdivBRes = 0, vdivBLevel = 127;
    Route vdivAFm, vdivBFm; // amount = the FilterD's Freq MA knob

    // ---- Blocks of the web archive presets ----
    // Everything below defaults to off. Raw Nord values of the modules named. Also:
    // cf.type pv::cfFilterB, vf.type pv::vfFilterF, dry.source pv::dryFilterE, slave
    // master pv::slaveNoMaster, SlaveParams::fma, route source pv::srcVoicePitch.
    // Slave 4 (ChordVoc, KillerVocoder): carrier source csrcSlv4 at slv4.level.
    SlaveParams slv4 {};
    // B4 FilterF (type 92) on the voice; KBT from voice 0's note, FM inputs unconnected.
    int vfFreqF = 60, vfKbtF = 0, vfResF = 0, vfSlopeF = 0;
    // Gain stage after B5/B6, before B7 (Amplifiers after the voice filter or EQ).
    GainStage vgPostGain = GainStage::unity();
    int vefTap = pv::vefAfterB3; // where the voice envelope follower reads the voice
    // O2 dry source pv::dryFilterE: the raw Input L through a FilterE (type 51), KBT
    // from voice 0's note.
    int dryfMode = 0, dryfGc = 1, dryfFreq = 60, dryfKbt = 64, dryfRes = 0, dryfSlope = 1;
    // Voice level path (WierdAccent): raw Input L -> FilterC (type 50, output vpt.filterOut)
    // -> EnvFollower (71) -> PortamentoA (48, On unpatched) = route source srcVoicePitch.
    int vptOn = 0, vptFilterFreq = 60, vptFilterRes = 0, vptFilterGc = 1, vptFilterOut = pv::outBP;
    int vptEfAttack = 0, vptEfRelease = 20, vptPortTime = 64;
    // C8 V/UV X-Fade settings (UnvoicedVocoder02): crossfade and MA of the X-Fade, the
    // noise on input 1 and the synth on input 2 (swap), the noise direct instead of
    // through the Mixer3. Defaults are the unvoiced.pch values.
    int vuvXFade = 0, vuvMod = 127, vuvSwap = 0, vuvNoiseDirect = 0;

    // ---- Candidate blocks ----
    // Everything below defaults to off. Raw Nord values of the modules named.
    // O13 output mixer (hazardvocodermix3_V2): a Mixer (3) (type 19) after the chorus and
    // O5 post: in1 = the raw voice (Input L), in2 = left, in3 = right; mono from here on.
    // post.position = postAfterOmix puts O1 after it.
    int omixOn = 0, omixLevelDry = 127, omixLevelL = 127, omixLevelR = 127;
    // PulseVocoder: slvN.type = pv::slvSine is an OscSlvE (type 13) on the slave's master.
    // Noise highpass: a FilterB (type 87) on the C2 noise, per voice.
    int noiseHpOn = 0, noiseHpFreq = 64;
    // C11 spike pulse, per voice, carrier source csrcSpike at mixer level spkLevel: a
    // Sample&Hold (53) triggered by carrier source spkTrig samples a LogicInv (70, control
    // rate) of its own output (a toggle); a FilterD (49, HP output, KBT from the note, FM
    // from a route) on the toggle; a GainControl (44, Lvl Shift spkShift) with the toggle
    // as control.
    int spkOn = 0, spkTrig = pv::csrcSlv1, spkFreq = 60, spkKbt = 64, spkRes = 0, spkShift = 0, spkLevel = 127;
    Route spkFm; // amount = the FilterD's Freq MA knob
    // C12 carrier switch: a 4-1Switch (79) after the carrier mixer, its selected input at
    // level cswLevel, per voice.
    int cswOn = 0, cswLevel = 127;
    // Shared synthesis input: a Mixer (3) (19) of PolyAreaIn L and R (the poly area's
    // 2Output to the PolyAreaIn channel; L = R), levels polyLevelL, polyLevelR.
    int polyMixOn = 0, polyLevelL = 127, polyLevelR = 127;
    // HarmonySisters: oscN.type = pv::oscFormant is a FormantOsc (type 96) with coarse,
    // fine, kbt (0/1), the pitch mod routes, and its Timbre (oscTimbre, 0..126; 127, a
    // random seed on the Nord, is refused by the converter).
    std::array<int, 2> oscTimbre { 64, 64 };
    // C4 formant bank, cf.type = pv::cfFormantBank, per voice: three FilterC (type 50,
    // BP output, frequency fbFreq, resonance fbRes, gain control fbGc) in parallel on the
    // carrier, summed in a Mixer (3) at fbLevel; then a FilterD (49, KBT from the note, no
    // FM) whose HP, BP and LP outputs a second Mixer (3) sums at fbLevelHp/Bp/Lp.
    std::array<int, 3> fbFreq { 60, 60, 60 }, fbRes { 0, 0, 0 }, fbGc { 1, 1, 1 }, fbLevel { 127, 127, 127 };
    int fbDFreq = 60, fbDKbt = 64, fbDRes = 0, fbLevelHp = 127, fbLevelBp = 127, fbLevelLp = 127;
    // VocPlusHipass, VCWanVocoder03 (Wan Kemper): the O2 dry source through dryHpStages
    // FilterC (type 50, HP output) in series and a gain stage (dryGain) before the dry mix;
    // dryWetFirst puts the wet signal on the mixer's or X-Fade's input 1 and the dry one on
    // input 2; compOutPosition = 1 puts O7 on the wet input of O2 (before the dry mix).
    int dryHpStages = 0;
    std::array<int, 2> dryHpFreq { 60, 60 }, dryHpRes { 0, 0 }, dryHpGc { 1, 1 };
    GainStage dryGain = GainStage::unity();
    int dryWetFirst = 0, compOutPosition = 0;
    // SocCyclonicVoice: a VocalFilter (type 45) on the O2 dry source (after the highpasses),
    // its navigator and frequency mods from routes, then an ADSR (20) as a VCA with the
    // keyboard gate (the rule of O1 after O3: the voice's gate at 1 voice, else any key).
    int dryVowelOn = 0, dryVowelL = 0, dryVowelM = 1, dryVowelR = 2, dryVowelIn = 100, dryVowelSel = 64,
        dryVowelFreq = 64, dryVowelRes = 64;
    Route dryVowelNav, dryVowelFm; // amount = Nav. MA / Freq MA
    int dryEnvOn = 0;
    EnvParams dryEnv;
    // Vocoder02 (James J. Clark): vgPosition = 1 runs B3 after B5 (the Amplifier after the
    // EqMid; the VEF tap stays where B3 was); O14 output filter: a FilterC (type 50) on the
    // wet input of O2, after O1 at post.position 3, its HP, BP and LP outputs summed in a
    // Mixer (3).
    int vgPosition = 0;
    int ofcOn = 0, ofcFreq = 60, ofcRes = 0, ofcGc = 1, ofcLevelHp = 127, ofcLevelBp = 127, ofcLevelLp = 127;

    // ---- More candidate blocks ----
    // Everything below defaults to off. Raw Nord values of the modules named. Also:
    // lfoN.master (LfoParams::master).
    // VocoderStarter (Peter Gorges): an EqShelving (type 104) on the C2 noise, after the
    // noise highpass, per voice; an EqMid (type 103) in each output section, the first
    // block of the output chain (on the wet signal, before O7 at comp.out.position 1 and
    // before O2).
    int nshelfOn = 0, nshelfFreq = 60, nshelfGain = 64, nshelfMode = 0, nshelfInLevel = 127;
    int oeqOn = 0, oeqFreq = 60, oeqGain = 64, oeqBw = 0, oeqInLevel = 127;
    // MultiVoc (Rob Hordijk): vf.type = pv::vfFilterA is a FilterA (type 86) on the voice
    // with Frequency vfFreqA. C13 sub-octave squares, per voice: a Sample&Hold (53) triggered
    // by carrier source subTrig samples a LogicInv (70, control rate) of its own output (a
    // square an octave below the trigger); a second one triggered by the first (two octaves
    // below); each through a LevAdd (112, Offset subOffset, Polarity subUnipolar) is carrier
    // source csrcSubA / csrcSubB at mixer level subLevel. vca.module = pv::envSmoothGate: the C5
    // VCA is a GainControl (44, Lvl Shift vcaShift) whose control is a Smooth (39, Time
    // vcaSmooth) of the VCA's gate.
    int vfFreqA = 64;
    int subOn = 0, subTrig = pv::csrcSlv1;
    std::array<int, 2> subOffset { 64, 64 }, subUnipolar { 0, 0 }, subLevel { 127, 127 };
    int vcaSmooth = 64, vcaShift = 0;
    // BasicVocoder (David Peck): B5b voice shelving, two EqShelving (type 104) in series on the
    // voice after B5 (and B3 at vg.position 1), before B6. C14 carrier chorus, per voice: a
    // StereoChorus (94) on the carrier after the mixer (and C12, C8), before C5 and C4, its two
    // outputs summed in a Mixer (3) at cchLevelL and cchLevelR. dry.source = pv::dryCarrier. O16,
    // per output section after O2: a 1-4Switch (88) whose selected output carries the signal at
    // oswLevel, then a GainControl (44, Lvl Shift ogcShift) whose control is route source ogcCtl.
    std::array<int, 2> vshOn { 0, 0 }, vshFreq { 60, 60 }, vshGain { 64, 64 }, vshMode { 0, 0 }, vshInLevel { 127, 127 };
    int cchOn = 0, cchDetune = 64, cchAmount = 64, cchLevelL = 127, cchLevelR = 127;
    int oswOn = 0, oswLevel = 127, ogcOn = 0, ogcShift = 0, ogcCtl = pv::srcNone;
    // VocCarrierSwitch (Kees van der Maarel): route source srcVoiceEnvSmooth is the voice
    // envelope (the VEF) through an Amplifier (type 81, Gain vsmAmp) and a Smooth (39, Time
    // vsmTime) at control rate. dryXfMod: the O2 X-Fade's modulation input (amount = its
    // Balance MA).
    int vsmOn = 0, vsmAmp = 64, vsmTime = 64;
    Route dryXfMod;

    bool operator== (const Patch&) const = default;
};

// The plugin's init sound until presets exist (the first audible version): shared
// synthesis, OscA saw, ADSR of WP Vocoder, voice level 127, 4 voices, vocoder Level 98,
// emphasis on, identity bands, output Level 127.
Patch initPatch() noexcept;

// ---- Field access by name (test vectors, preset files) ---------------------------------
// Integer fields: "voc.level", "osc1.coarse", "route.osc1.pitch1.src", ... Gain stages:
// "vg.gain" etc., set from text "off", "unity" or "law:value,law:value" (law names
// mixer, amp, levmult, xfade1, xfade2, outlevel, polyareain, db).
// Not for the audio thread.
bool setPatchField (Patch& p, std::string_view name, std::string_view value);
// All field names, for documentation and tests.
std::span<const std::string_view> patchFieldNames();

// ---- Raw value access by index (preset knob and morph targets, src/core/preset.h) -----
// Index of an integer field ("voc.level") or of one stage value of a gain stage
// ("pg.gain[0]"); -1 if the name is unknown. Not for the audio thread.
int patchValueIndex (std::string_view name);
// The value at that index, or nullptr (unknown index, or a gain stage without that stage).
// Real-time safe.
int* patchValue (Patch& p, int index) noexcept;
const int* patchValue (const Patch& p, int index) noexcept;
} // namespace syd
