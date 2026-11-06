// The 96 kHz island of Syd Vocoder: the fixed signal chain, built from the Nord module
// classes and driven by a Patch of raw Nord values.
//
//   voice:   B2 modulator mix -> B3 gain -> B4 filter -> B5 EQ -> B7 gate -> B8 compressor
//            -> Vocoder analysis (one, always)
//   carrier: per voice C2 oscillators, slaves, noise, mixer -> C8 V/UV -> C5 VCA / C4 filter
//            / O3 shelving (carrier position) -> C1 source mix
//            -> per-voice synthesis + O1 (arch.synthesis = per voice)
//            or 1Output Level -> poly bus -> PolyAreaIn -> one shared synthesis (shared)
//   output:  O2 dry mix -> O3 shelving -> O4 VCA -> O5 gate (pre) -> O6 overdrive
//            -> O7 compressor -> O8 phaser -> O9 chorus (stereo from here) -> O5 gate (post)
//            -> O10 post gain -> O11 output level -> stereo bus words
//
// Blocks added for further presets: O1 after O3, a voice
// phaser before the analysis, phaser modulation inputs, autopan after O10, two output
// LFOs, the ring path (2vocringmod) into the bus after O11, the pitch tracker (Kurt
// Voco), OscA sync and the OscSineBank carrier source (syncVocoder).
// More blocks: B6 voice fold after B5 (Cylon), the C9 noise
// key (Smoky Robot MJ) and the C10 voice divider (VoiceOctivider) as carrier sources.
// And: the carrier FilterB and the O13
// output mixer after the chorus (hazardvocodermix3_V2). The blocks of the later candidate
// presets are in chain_more.cpp.
//
// The order of the modules within one sample and the control-rate timing are fixed;
// tests/chain_tests.cpp checks the chain against tests/vectors/chain at 0 LSB difference.
//
// Real-time rules: processSample(), setPatch(), reset() and the MIDI calls do not
// allocate, lock or do I/O.
#pragma once

#include "core/adsr.h"
#include "core/candidate_modules.h"
#include "core/control_modules.h"
#include "core/drum_synth.h"
#include "core/dynamics.h"
#include "core/effects.h"
#include "core/env_follower.h"
#include "core/filters.h"
#include "core/noise.h"
#include "core/osc_a.h"
#include "core/oscillators.h"
#include "core/param_ramp.h"
#include "core/patch.h"
#include "core/vocoder.h"
#include "core/voice_allocator.h"

#include <array>
#include <cstdint>

namespace syd
{
// A gain stage of the patch as a chain of Nord gain modules.
class GainStageProc
{
public:
    using Word = dsp24::Word;
    void set (const GainStage& g) noexcept;
    bool on() const noexcept { return isOn; }
    Word process (Word x) const noexcept;
    // The parameter ramp (core/param_ramp.h): shift of stage i's Nord module
    // parameter (0: not ramped or no such stage), its word from the whole value and
    // the write of a word.
    int rampShift (int i) const noexcept;
    Word word (int i) const noexcept;
    void setWord (int i, Word w) noexcept;

private:
    struct Stage
    {
        int law = 0;
        int value = 0;
        Word word = 0;   // Amplifier / LevMult / Output Level word
        Mixer3 mixer;    // lawMixer: one input at level v
        XFade xfade;     // lawXFade1/2
        double gain = 1; // lawDb
    };
    bool isOn = true;
    int count = 0;
    std::array<Stage, GainStage::maxStages> stages {};
};

class Chain
{
public:
    using Word = dsp24::Word;
    static constexpr int maxVoices = VoiceAllocator::maxVoices;
    // Per-voice synthesis runs at most 16 voices; shared mode keeps maxVoices.
    static constexpr int maxPerVoiceVoices = 16;
    static constexpr uint32_t defaultSeed = 0x5eed1234u;

    Chain() noexcept; // default patch (Patch {}), reset (defaultSeed)
    Chain (const Chain&) = delete; // the allocator points at commonAlloc
    Chain& operator= (const Chain&) = delete;

    // Parameter changes, written as the Nord writes them: only the values that differ
    // from the current patch reach the modules (some writes have side effects, e.g.
    // FilterF Resonance 127). Structural switches (block on/off, types) take effect at
    // once; a module that starts running continues from the state it had.
    void setPatch (const Patch& p) noexcept;
    const Patch& patch() const noexcept { return cur; }

    // State after loading a patch: all module states cleared, random start values
    // (oscillator phases, noise seeds, LFO and chorus phases) from the Nord's LCG started
    // at `seed`, every parameter written, island sample 0. Keeps the patch.
    void reset (uint32_t seed = defaultSeed) noexcept;

    // MIDI (voice allocation rules: VoiceAllocator).
    void noteOn (int key) noexcept { alloc.noteOn (key); }
    void noteOff (int key) noexcept { alloc.noteOff (key); }
    void allNotesOff() noexcept { alloc.allNotesOff(); } // MIDI CC 123
    void sustain (bool down) noexcept { alloc.sustain (down); } // MIDI CC 64
    void pitchBend (int value14) noexcept { alloc.pitchBend (value14); }
    VoiceAllocator& voices() noexcept { return alloc; }

    // One 96 kHz sample. inL: host left (Nord Input L, the voice); inR: host right
    // (Nord Input R: external carrier, or the voice's right channel in Stereo mode).
    StereoWord processSample (Word inL, Word inR) noexcept;
    void process (const Word* inL, const Word* inR, Word* outL, Word* outR, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto y = processSample (inL[i], inR[i]);
            outL[i] = y.left;
            outR[i] = y.right;
        }
    }

    int64_t sampleIndex() const noexcept { return n; }

    // The parameter ramp (core/param_ramp.h, chain_ramps.cpp): setPatch() queues a
    // changed word of a ramped parameter, processSample() runs the passes; reset() (a
    // patch load) writes every word at once. Slots name the ramped Nord parameters of the
    // chain, in a fixed order (it decides the queue order, which the test vectors depend on).
    static int rampSlotCount() noexcept;
    static const char* rampSlotName (int slot) noexcept;
    const ParamRamp& rampQueue() const noexcept { return ramp; }
    int32_t rampWord (int slot) const noexcept { return rampCur[static_cast<std::size_t> (slot)]; }
    // Off: every change is written at once (tests of the chain without the ramp).
    void setRampEnabled (bool on) noexcept { rampOn = on; }
    int voiceCount() const noexcept { return numVoices; } // midi.voices after the per-voice cap
    // Ramp slots of the web archive blocks (chain_archive.cpp), at the end of the slot table.
    static constexpr int archiveRampSlots = 24;
    // Ramp slots of the later candidate blocks (chain_more.cpp), after all others.
    static constexpr int moreRampSlots = 22;

private:
    struct Voice
    {
        OscA oscA[2];
        OscB oscB[2];
        MasterOsc mosc[2];
        SpectralOsc spec[2];
        OscSlvC slvC[4]; // [3]: slave 4 (web archive candidates)
        OscSlvB slvB[4];
        Noise noise, uvNoise;
        FilterE fE;
        FilterF fF;
        FilterC fC;
        FilterD fD;
        VocalFilter fV;
        FilterB fB; // C4 FilterB (web archive candidates)
        EqShelving shelf;
        Adsr vca, menv, post;
        ModEnv vcaM; // C5 with vca.module = Mod-Env
        DrumSynth drum;
        LfoA lfoA[2];
        LfoSlave lfoS[2] { LfoSlave (LfoSlave::Kind::A), LfoSlave (LfoSlave::Kind::A) };
        Word lfoStart[2] {}; // start phase words of the LFOs (kept for a slave kind change)
        OscSineBank sbank;
        FilterE nkeyF;      // C9 noise key: sidechain filter and expander
        Expander nkeyExp;
        FilterD vdivF[2];   // C10 voice divider: the two per-voice FilterD
        OscSlvE slvE[3];    // slvN.type = sine (PulseVocoder)
        FilterB noiseHp;    // noise.hpOn: FilterB on the C2 noise
        SampleHold spkSh;   // C11 spike pulse: toggle, FilterD HP, GainControl
        FilterD spkF;
        Word spkInv = 0;    // the LogicInv output (control rate, held)
        Switch4 csw;        // C12 carrier switch
        FormantOsc fo[2];   // oscN.type = FormantOsc (HarmonySisters)
        FilterC fbC[3];     // C4 formant bank: three FilterC, then a FilterD
        FilterD fbD;
        PortamentoA portA;
        PortamentoB portB;
        EqShelving noiseShelf; // nshelf.on: EqShelving on the C2 noise (later candidates)
        SampleHold subSh[2];   // C13 sub-octave squares: two toggles (later candidates)
        Word subInv[2] {};     // their LogicInv outputs (control rate, held)
        Smooth vcaSm;          // vca.module = smooth gate: the Smooth of the VCA's gate
        StereoChorus cch { 0u }; // C14 carrier chorus
        VocoderSynthesis syn;
        // Control-rate outputs (held between ticks) and the oscillators' Slv words.
        Word lfoOut[2] {}, menvOut = 0, vcaOut = 0, postOut = 0, portOut = 0;
        Word slv[2] {};
    };

    // The stateful modules of the output chain (O3 at the output, O4 to O9, the output
    // LFOs, the ring path's OscC) and their held control outputs. Per-voice synthesis runs
    // one section per voice, as the Nord's poly area does; shared synthesis uses section 0.
    struct OutBlocks
    {
        EqShelving shelf;
        Adsr vca;     // O4
        Expander gate; // O5
        Overdrive od;
        Compressor comp;
        Phaser ph;
        StereoChorus ch;
        LfoA olfoA[2];
        LfoC olfoC[2];
        LfoSlave olfoS[2] { LfoSlave (LfoSlave::Kind::A), LfoSlave (LfoSlave::Kind::A) };
        Word olfoStart[2] {};
        OscC ringOsc;
        Word env = 0, olfoOut[2] {}, olfoSlv[2] {};
        // Candidate blocks: the O2 dry path's highpasses,
        // VocalFilter and ADSR, and the O14 output FilterC, per output section.
        FilterC dryHp[2];
        VocalFilter dryVowel;
        Adsr dryEnv;
        Word dryEnvOut = 0;
        FilterC ofcF;
        EqMid oeq; // oeq.on: the output EqMid (later candidates)
        Switch14 osw; // O16: the 1-4Switch (later candidates)
    };
    static constexpr int numOuts = maxPerVoiceVoices;

    void applyParams (const Patch& p, bool force) noexcept;
    void rampAfterApply (bool force) noexcept;
    int rampShift (int slot) const noexcept;
    Word rampTarget (int slot) const noexcept;
    void rampWrite (int slot, Word w) noexcept;
    Word constWord (const Route& r) const noexcept;
    void applyMorphWords (const Patch& p, int k, Voice& v) noexcept;
    void setVoiceCount (int n) noexcept;
    void setLfoKinds() noexcept;
    void tickOutputLfos() noexcept;
    void controlTick() noexcept;
    Word noteSignal (int v) const noexcept;
    Word routeValue (const Route& r, const Voice& v) const noexcept;
    const OutBlocks& outOf (const Voice& v) const noexcept;
    StereoWord outputChain (OutBlocks& o, const Voice& v, Word postOut, Word x, Word processed, Word nordL) noexcept;
    Word voiceCarrier (int v) noexcept;
    Word modSource (int src, Word nordL, Word nordR, Word n1, Word n2) const noexcept;

    Patch cur;
    VoiceAllocator alloc;
    VoiceAllocator commonAlloc; // the common area's single voice: its Keyboard gate (O4, O1 in shared synthesis)
    std::array<Voice, maxVoices> voice {};
    int numVoices = 1;

    // Voice path
    Noise modNoise[2];
    Mixer3 modMix3;
    XFade modXf;
    GainStageProc modGainL, modGainR, vgGain;
    FilterB vfB;
    FilterD vfD;
    EqMid eq;
    Expander gateIn;
    Compressor compIn;
    EnvFollower vef;
    FilterA uvLpF;
    FilterB uvHpF;
    EnvFollower uvLpEf, uvHpEf;
    VocoderAnalysis ana;

    // Carrier
    Mixer3 cmix3, uvMix;
    Mixer8 cmix8;
    XFade uvXf;
    GainStageProc carSynth, carScR, carMainL;
    Word voiceLevelWord = 0;
    VocoderSynthesis sharedSyn;
    Word busPrev = 0;

    // Output (the stateful modules are in outs)
    Adsr postShared;
    XFade dryXf;
    Mixer3 dryMix;
    GainStageProc pg;
    Word outLevelWord = 0;
    std::array<OutBlocks, numOuts> outs;

    // Blocks added for the exact presets
    Phaser vph;
    Pan pan, ringPan;
    RingMod ring;
    EnvFollower ringEf, ptrkEf;
    GainStageProc ptrkGain;
    PartialGen ptrkPg;
    Smooth ptrkSm;
    Word ringLevelWord = 0;

    // P2 blocks (B6 fold, C10 voice divider; the C9 noise key is per voice)
    WaveWrap fold;
    FilterC vdivTrim;
    ClkDiv vdivDiv[2];

    // Candidate blocks: O13 output mixer, the spike
    // pulse's GainControl (stateless, one for all voices), the shared input mixer
    Mixer3 omix;
    GainControl spkGc;
    Mixer3 polyMix;
    Mixer3 fbMix, fbOut; // C4 formant bank mixers (stateless, one for all voices)
    Mixer3 ofcMix;             // O14 output filter mixer (stateless; the filters are per output section)
    GainStageProc dryGainProc; // O2 dry path gain stage (stateless)

    // Signals between samples and ticks
    Word vefAudio = 0, vefCtl = 0, uvCtl = 0, postSharedOut = 0;
    Word ringEfOut = 0, ptrkOut = 0, voiceIn = 0;
    Word voiceB2 = 0, vdivTrimOut = 0, vdivDivOut[2] {}; // B2 output (noise key sidechain), voice divider
    Word wetPrev = 0;

    // Blocks of the web archive presets (chain_archive.cpp)
    FilterF vfF;           // B4 FilterF
    GainStageProc vgPost;  // gain stage after B5/B6
    std::array<FilterE, maxPerVoiceVoices> dryF; // O2 dry source FilterE, one per output section
    FilterC vptF;          // voice level path
    EnvFollower vptEf;
    PortamentoA vptPort;
    Word vptOut = 0;
    void applyArchiveParams (const Patch& p, bool force) noexcept;
    void resetArchive() noexcept;
    Word slaveMaster (const SlaveParams& q, const Voice& v) const noexcept;
    int archiveRampShift (int a) const noexcept;
    Word archiveRampTarget (int a) const noexcept;
    void archiveRampWrite (int a, Word w) noexcept;

    // Blocks of the later candidate presets (chain_more.cpp)
    FilterA vfA;          // B4 FilterA
    LevAdd subAdd[2];     // C13: the LevAdd of each toggle (stateless)
    GainControl vcaGc;    // C5 as a GainControl (stateless)
    EqShelving vsh[2];    // B5b voice shelving
    Mixer3 cchMix;        // C14: the sum of the carrier chorus outputs (stateless)
    GainControl ogc;      // O16 GainControl (stateless)
    Smooth vsmSm;         // the smoothed voice envelope (route source srcVoiceEnvSmooth)
    Word vsmAmpW = 0, vsmOut = 0;
    std::array<Word, maxPerVoiceVoices> carIn {}; // each section's carrier into the synthesis (dry.source carrier)
    Word carrierVca (Word s, const Voice& v) const noexcept;
    void applyMoreParams (const Patch& p, bool force) noexcept;
    void resetMore() noexcept;
    Word lfoMaster (const LfoParams& l, const Voice& v) const noexcept;
    int moreRampShift (int a) const noexcept;
    Word moreRampTarget (int a) const noexcept;
    void moreRampWrite (int a, Word w) noexcept;
    int64_t n = 0;

    // Parameter ramp (chain_ramps.cpp)
    static constexpr int maxRampSlots = 384;
    static constexpr int numConstRoutes = 32;
    ParamRamp ramp;
    std::array<int32_t, maxRampSlots> rampCur {}, rampLast {};
    std::array<Word, numConstRoutes> constWords {}; // Constant (type 43) words of the routes
    bool rampOn = true;
    int phase = 0; // n & 3
};
} // namespace syd
