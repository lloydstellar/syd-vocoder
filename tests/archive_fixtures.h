// Exact patches of presets from public patch archives. Every value is transcribed by hand
// from the original .pch patch file, at the Micro voice count. The converted preset must
// equal these patches (tests/preset_tests.cpp); the chain vectors hold the same values in
// an independent table and tests/chain_tests.cpp checks that both agree.
#pragma once

#include "core/patch.h"

#include <string_view>

namespace syd::fixtures
{
// The Micro Modular factory vocoders (Clavia): FilterB 28 on the voice, the carrier
// through a second FilterB (C4), no VCA (drone), Vocoder, StereoChorus 71, then an
// Expander on the chorus output (O5 post). Header: 1 voice, bend 1, octave 2.
inline Patch factoryFrame (int voiceHp, int carrierHp, int vocLevel, int chAmount, int gateThreshold, int gateRatio,
                           int outLevel)
{
    Patch p;
    p.midiBendRange = 1;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = voiceHp;
    p.cfType = pv::cfFilterB;
    p.cfFreq = carrierHp;
    p.vcaOn = 0;
    p.vocLevel = vocLevel;
    p.vocEmphasis = 1;
    p.chOn = 1;
    p.chDetune = 71;
    p.chAmount = chAmount;
    p.gateOut = GateParams { .on = 1, .attack = 0, .release = 0, .threshold = gateThreshold, .ratio = gateRatio,
                             .gate = 0, .hold = 0, .position = pv::gatePost };
    p.outLevel = outLevel;
    return p;
}

// MasterOsc (KBT on) with LFOSlvC1 on pitch mod 1 (amount 0, raised by Morph) and three
// slaves on its Slv output in a Mixer3 at 127.
inline void masterSlaves (Patch& p, int slaveType, int lfoRate, std::array<int, 3> fine, std::array<int, 3> pw)
{
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.osc1.pitch1 = Route { .src = pv::srcLfo1, .amount = 0 };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = lfoRate, .slaveKind = pv::slaveC };
    for (std::size_t k = 0; k < 3; ++k)
        p.slv[k] = SlaveParams { .type = slaveType, .master = 0, .detune = 64, .fine = fine[k], .pw = pw[k], .level = 127 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3 };
}

// SawVoc.pch (NM30Bank5.zip, 3.0): three OscSlvC at fine 64, 60, 68; LFOSlvC rate 91.
inline Patch sawVoc()
{
    Patch p = factoryFrame (28, 63, 101, 82, 60, 22, 127);
    masterSlaves (p, pv::slvSaw, 91, { 64, 60, 68 }, { 64, 64, 64 });
    return p;
}

// PulseVoc.pch (MM30Bank1.zip, 3.0): three OscSlvB, fine 64/68/60, PW 4/125/5; LFOSlvC 90.
inline Patch pulseVoc()
{
    Patch p = factoryFrame (28, 56, 126, 82, 61, 22, 115);
    masterSlaves (p, pv::slvPulse, 90, { 64, 68, 60 }, { 4, 125, 5 });
    p.midiStartKey[0] = 63; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// NoiseVoc.pch (MM30Bank1.zip, 3.0): Noise (color 0) as carrier; Mixer3 after the
// Vocoder with the raw voice on in2 at 0 (knob 3) and the Vocoder on in1 at 127.
inline Patch noiseVoc()
{
    Patch p = factoryFrame (28, 41, 126, 74, 55, 20, 127);
    p.osc1 = OscParams::off();
    p.noiseOn = 1;
    p.noiseColor = 0;
    p.cmixType = pv::cmixDirect;
    p.cmixDirect = pv::csrcNoise;
    p.dryMode = pv::dryMixer3;
    p.drySource = pv::dryRaw;
    p.dryLevelDry = 0;
    p.dryLevelWet = 127;
    return p;
}

// PhaseVoc.pch (MM30Bank1.zip, 3.0): Noise (color 42) as carrier; Phaser after the
// Vocoder (rate 51, LFO on, center 54, feedback 102, peaks 2, spread 73, depth 31).
inline Patch phaseVoc()
{
    Patch p = factoryFrame (28, 41, 126, 74, 55, 20, 127);
    p.osc1 = OscParams::off();
    p.noiseOn = 1;
    p.noiseColor = 42;
    p.cmixType = pv::cmixDirect;
    p.cmixDirect = pv::csrcNoise;
    p.phOn = 1;
    p.phRate = 51;
    p.phLfo = 1;
    p.phCenter = 54;
    p.phFeedback = 102;
    p.phPeaks = 2;
    p.phSpread = 73;
    p.phDepth = 31;
    p.phInLevel = 127;
    return p;
}

// ChordVoc.pch (MM30Bank1.zip, 3.0): four OscSlvC (fine 60; +12; +7; fine 68) in a
// Mixer8 at 100; LFOSlvC 94; Expander 54/20.
inline Patch chordVoc()
{
    Patch p = factoryFrame (28, 42, 126, 74, 54, 20, 124);
    masterSlaves (p, pv::slvSaw, 94, { 60, 64, 64 }, { 64, 64, 64 });
    p.slv[1].detune = 76;
    p.slv[2].detune = 71;
    p.slv4 = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 64, .fine = 68, .pw = 64, .level = 100 };
    for (auto& s : p.slv)
        s.level = 100;
    p.cmixType = pv::cmixMixer8;
    p.cmix8Src = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3, pv::csrcSlv4, pv::csrcOff, pv::csrcOff, pv::csrcOff,
                   pv::csrcOff };
    p.cmixSrc = { pv::csrcOsc1, pv::csrcOff, pv::csrcOff }; // the Mixer3 slots keep their defaults
    p.midiStartKey[0] = 60; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// RobotVoc.pch (MM30Bank1.zip, 3.0): one OscSlvC without a master (detune 36) with
// LFOSlvC 91 on its FMA input at amount 0; Mixer3 after the Vocoder with the raw voice
// through a FilterE HP 96 at 68; chorus 92/91; Expander 60/22.
inline Patch robotVoc()
{
    Patch p = factoryFrame (28, 63, 116, 91, 60, 22, 127);
    p.chDetune = 92;
    p.osc1 = OscParams::off();
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 91, .slaveKind = pv::slaveC };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .master = pv::slaveNoMaster, .detune = 36, .fine = 64 };
    p.slv[0].fma = Route { .src = pv::srcLfo1, .amount = 0 };
    p.cmixType = pv::cmixDirect;
    p.cmixDirect = pv::csrcSlv1;
    p.dryMode = pv::dryMixer3;
    p.drySource = pv::dryFilterE;
    p.dryLevelDry = 68;
    p.dryLevelWet = 127;
    p.dryfMode = 2; // HP
    p.dryfGc = 1;
    p.dryfFreq = 96;
    p.dryfKbt = 64;
    p.dryfRes = 0;
    p.dryfSlope = 1;
    p.midiStartKey[0] = 52; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// KillerVocoder.pch (NM Classic, Kristian Dyresberg, 3.0): AudioIn L -> Amplifier 64 ->
// Amplifier 64 -> FilterF (57, KBT 64, res 15, 12 dB) -> Amplifier 127 -> Amplifier 127
// -> Vocoder control; MasterOsc with four OscSlvC in a Mixer8 at 127 -> ADSR -> Vocoder;
// chorus 43/64. Header: 1 voice, bend 1.
inline Patch killerVocoder()
{
    Patch p;
    p.midiBendRange = 1;
    p.vgGain = GainStage {}.add (lawAmp, 64).add (lawAmp, 64);
    p.vfType = pv::vfFilterF;
    p.vfFreqF = 57;
    p.vfKbtF = 64;
    p.vfResF = 15;
    p.vfSlopeF = 0;
    p.vgPostGain = GainStage {}.add (lawAmp, 127).add (lawAmp, 127);
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .detune = 64, .fine = 64, .level = 127 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .detune = 64, .fine = 77, .level = 127 };
    p.slv[2] = SlaveParams { .type = pv::slvSaw, .detune = 76, .fine = 76, .level = 127 };
    p.slv4 = SlaveParams { .type = pv::slvSaw, .detune = 52, .fine = 70, .level = 127 };
    p.cmixType = pv::cmixMixer8;
    p.cmix8Src = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3, pv::csrcSlv4, pv::csrcOff, pv::csrcOff, pv::csrcOff,
                   pv::csrcOff };
    p.vca = EnvParams { .shape = 0, .attack = 0, .decay = 77, .sustain = 127, .release = 0 };
    p.vocBands = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    p.vocLevel = 127;
    p.vocEmphasis = 0;
    p.chOn = 1;
    p.chDetune = 43;
    p.chAmount = 64;
    p.outLevel = 127;
    p.midiStartKey[0] = 48; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// VocalEncoder03.pch (NM Classic, James Clark, 3.0): Compressor on the voice; OscB square
// (52, fine 84) and two OscSlvB, each with LFOC1 (rate 45) on its PW mod input, in a
// Mixer3 at 127, no VCA. LFOC1 is the output LFO 1 (one LFO at 1 voice).
inline Patch vocalEncoder03()
{
    Patch p;
    p.midiBendRange = 1;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 0, .threshold = 18, .ratio = 27, .refLevel = 30, .limiter = 24 };
    p.olfo[0] = OutLfoParams { .type = pv::olfoLfoC, .rate = 45, .range = 1, .wave = 0 };
    p.osc1 = OscParams { .type = pv::oscB, .wave = 3, .coarse = 52, .fine = 84, .kbt = 64 };
    p.osc1.pwm = Route { .src = pv::srcOutLfo1, .amount = 48 };
    p.slv[0] = SlaveParams { .type = pv::slvPulse, .detune = 52, .fine = 64, .pw = 64, .level = 127 };
    p.slv[0].pwm = Route { .src = pv::srcOutLfo1, .amount = 50 };
    p.slv[1] = SlaveParams { .type = pv::slvPulse, .detune = 64, .fine = 54, .pw = 64, .level = 127 };
    p.slv[1].pwm = Route { .src = pv::srcOutLfo1, .amount = 46 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcSlv1, pv::csrcSlv2 };
    p.vcaOn = 0;
    p.vocBands = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    p.midiStartKey[0] = 57; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// KeithCoder01.pch (NM Classic, Keith R. Crosley, 2.10; Micro 1 voice): Mixer3 of Input L
// and R at 127 -> EqMid (95, 85, 92) -> Amplifier 127 -> Vocoder control, EnvFollower
// (67/88) on the Amplifier output -> FilterF FM 1 (51); two OscB saws (fine 64, 68) with
// LFOC (104) on pitch 2 at amount 0 (Morph, CC 1) -> Mixer3 -> FilterF (77, KBT 64, res
// 35, slope 2) -> Vocoder; no VCA.
inline Patch keithCoder01()
{
    Patch p;
    p.midiBendRange = 1;
    p.ioVoiceInput = pv::voiceStereo;
    p.modMix = pv::modMixer3;
    p.modMixerSrc = { pv::modSrcVoiceL, pv::modSrcVoiceR, pv::modSrcOff };
    p.modMixerLevel = { 127, 127, 127 };
    p.eqOn = 1;
    p.eqFreq = 95;
    p.eqGain = 85;
    p.eqBw = 92;
    p.eqInLevel = 127;
    p.vgPostGain = GainStage {}.add (lawAmp, 127);
    p.vefTap = pv::vefAfterPostGain;
    p.vefAttack = 67;
    p.vefRelease = 88;
    p.olfo[0] = OutLfoParams { .type = pv::olfoLfoC, .rate = 104, .range = 1, .wave = 0 };
    p.osc1 = OscParams { .type = pv::oscB, .wave = 2, .coarse = 64, .fine = 64, .kbt = 64 };
    p.osc1.pitch2 = Route { .src = pv::srcOutLfo1, .amount = 0 };
    p.osc2 = OscParams { .type = pv::oscB, .wave = 2, .coarse = 64, .fine = 68, .kbt = 64 };
    p.osc2.pitch2 = Route { .src = pv::srcOutLfo1, .amount = 0 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcOsc2, pv::csrcOff };
    p.vcaOn = 0;
    p.cfType = pv::cfFilterF;
    p.cfFreq = 77;
    p.cfKbt = 64;
    p.cfRes = 35;
    p.cfSlope = 2;
    p.cfFm1 = Route { .src = pv::srcVoiceEnv, .amount = 51 };
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    return p;
}

// WierdAccent.pch (MM30Bank1.zip, 3.0): MasterOsc "Leander" (coarse 35, KBT off) with
// pitch mod 2 (79) from AudioIn L -> FilterC BP (60) -> EnvFollower (0/20) ->
// PortamentoA (64); three OscSlvB (PW 125, 3, 122; fine 64, 60, 67); voice FilterB 39,
// carrier FilterB 51; chorus 71/82; Expander 57/22; output 119.
inline Patch wierdAccent()
{
    Patch p = factoryFrame (39, 51, 126, 82, 57, 22, 119);
    masterSlaves (p, pv::slvPulse, 64, { 64, 60, 67 }, { 125, 3, 122 });
    p.lfo[0] = LfoParams {};
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 35, .fine = 64, .kbt = 0 };
    p.osc1.pitch2 = Route { .src = pv::srcVoicePitch, .amount = 79 };
    p.vptOn = 1;
    p.vptFilterFreq = 60;
    p.vptFilterRes = 0;
    p.vptFilterGc = 1;
    p.vptFilterOut = pv::outBP;
    p.vptEfAttack = 0;
    p.vptEfRelease = 20;
    p.vptPortTime = 64;
    p.midiStartKey[0] = 48; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

// UnvoicedVocoder02.pch (NM Classic, James Clark, 3.0): the unvoiced design with the voice
// on Input R (host left, block B2): FilterA 118 / FilterB 113 detectors, Noise color 127
// direct on X-Fade input 1, the three OscSlvB (the first without master) in a Mixer3 on
// input 2, X-Fade crossfade 64, MA 119; Morph 62 on slave 3's PW and mixer level.
inline Patch unvoicedVocoder02()
{
    Patch p;
    p.midiBendRange = 1;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 20, .threshold = 18, .ratio = 20, .refLevel = 30, .limiter = 23 };
    p.vuvOn = 1;
    p.vuvLp = 118;
    p.vuvHp = 113;
    p.vuvAttack = 0;
    p.vuvRelease = 20;
    p.vuvNoiseColor = 127;
    p.vuvNoiseDirect = 1;
    p.vuvSwap = 1;
    p.vuvXFade = 64;
    p.vuvMod = 119;
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.slv[0] = SlaveParams { .type = pv::slvPulse, .master = pv::slaveNoMaster, .detune = 64, .fine = 55, .pw = 64, .level = 127 };
    p.slv[1] = SlaveParams { .type = pv::slvPulse, .detune = 67, .fine = 67, .pw = 0, .level = 127 };
    p.slv[1].pwm.amount = 91; // no cable on the PW mod input: no effect
    p.slv[2] = SlaveParams { .type = pv::slvPulse, .detune = 64, .fine = 64, .pw = 0, .level = 127 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3 };
    p.vcaOn = 0;
    p.vocBands = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    p.midiStartKey[0] = 55; // [CurrentNoteDump]: the voice's key before it plays
    return p;
}

using ArchiveFixtureFn = Patch (*)();

inline ArchiveFixtureFn archiveFixtureForPreset (std::string_view id)
{
    if (id == "try-sawvoc") return sawVoc;
    if (id == "try-pulsevoc") return pulseVoc;
    if (id == "try-noisevoc") return noiseVoc;
    if (id == "try-phasevoc") return phaseVoc;
    if (id == "try-chordvoc") return chordVoc;
    if (id == "try-robotvoc") return robotVoc;
    if (id == "try-killervocoder") return killerVocoder;
    if (id == "try-vocalencoder03") return vocalEncoder03;
    if (id == "try-keithcoder01") return keithCoder01;
    if (id == "try-wierdaccent") return wierdAccent;
    if (id == "try-unvoicedvocoder02") return unvoicedVocoder02;
    return nullptr;
}

inline ArchiveFixtureFn archiveFixtureForCase (std::string_view caseName)
{
    if (caseName == "preset_try_sawvoc") return sawVoc;
    if (caseName == "preset_try_pulsevoc") return pulseVoc;
    if (caseName == "preset_try_noisevoc") return noiseVoc;
    if (caseName == "preset_try_phasevoc") return phaseVoc;
    if (caseName == "preset_try_chordvoc") return chordVoc;
    if (caseName == "preset_try_robotvoc") return robotVoc;
    if (caseName == "preset_try_killervocoder") return killerVocoder;
    if (caseName == "preset_try_vocalencoder03") return vocalEncoder03;
    if (caseName == "preset_try_keithcoder01") return keithCoder01;
    if (caseName == "preset_try_wierdaccent") return wierdAccent;
    if (caseName == "preset_try_unvoicedvocoder02") return unvoicedVocoder02;
    return nullptr;
}
} // namespace syd::fixtures
