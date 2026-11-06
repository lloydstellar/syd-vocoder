// Exact patches of the six presets whose missing blocks were added to the chain:
// 2vocringmod, AI Voc Phase, keyedvocoder, Kurt Voco, Vocoder (Steve Hunt) and
// syncVocoder. Every value comes from the preset's original .pch patch file (2.10 files
// converted to the 3.0 layout), at the Micro voice count.
//
// Use: the preset converter's output for these files must equal these patches
// (tests/preset_tests.cpp, fixtureForPreset; Squares and Indigo, which only needed the
// slave LFO kind, are here for that check too). The chain vectors
// (tests/vectors/chain) hold the same values in an independent
// table; tests/chain_tests.cpp checks that both agree and that the chain renders each
// one at 0 LSB against the reference composition.
#pragma once

#include "core/patch.h"
#include "archive_fixtures.h" // presets from public patch archives
#include "more_fixtures.h"    // further presets from public patch archives

#include <string_view>

namespace syd::fixtures
{
inline void setBands (Patch& p, std::array<int, 16> b) { p.vocBands = b; }

// 2vocringmod.pch (3.0, poly area, 1 voice; header bend 1, octave 2).
inline Patch vocRingMod()
{
    Patch p;
    p.midiBendRange = 1;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 20, .threshold = 10, .ratio = 20, .refLevel = 30, .limiter = 24 };
    p.carrierSynth = GainStage::off();
    p.carrierScR = GainStage::unity(); // Vocoder in <- AudioIn right
    p.vcaOn = 0;
    setBands (p, { 7, 2, 1, 9, 11, 2, 15, 14, 11, 15, 5, 12, 12, 8, 11, 3 });
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.chOn = 1;
    p.chDetune = 64;
    p.chAmount = 64;
    p.outLevel = 4; // 2 outputs1, on knob 1 in the file
    p.ringOn = 1;   // Compressor right -> RingMod -> Pan -> 2 outputs2
    p.ringDepth = 127;
    p.ringDepthMod = Route { .src = pv::srcOutLfo2, .amount = 31 };
    p.ringEfAttack = 38;
    p.ringEfRelease = 79;
    p.ringOscCoarse = 46;
    p.ringOscFine = 64;
    p.ringOscKbt = 1;
    p.ringOscPitch = Route { .src = pv::srcRingEnv, .amount = 73 };
    p.ringPan = 64;
    p.ringPanMod = Route { .src = pv::srcOutLfo1, .amount = 127 };
    p.ringOutLevel = 99;
    p.olfo[0] = OutLfoParams { .type = pv::olfoLfoC, .rate = 88, .range = 1, .wave = 0 };  // LFOC1 -> Pan
    p.olfo[1] = OutLfoParams { .type = pv::olfoLfoC, .rate = 64, .range = 1, .wave = 0,    // LFOC2 -> RingMod
                               .rateMod = Route { .src = pv::srcRingEnv, .amount = 94 } };
    return p;
}

// AI Voc Phase.pch (3.0, common area: shared synthesis; header bend 2, 2 voices).
inline Patch aiVocPhase()
{
    Patch p;
    p.archSynthesis = pv::synthShared;
    p.midiVoices = 2;
    p.midiBendRange = 2;
    p.modMix = pv::modMixer3; // Noise color 0 -> in1, Noise color 40 -> in3
    p.modMixerSrc = { pv::modSrcNoise1, pv::modSrcOff, pv::modSrcNoise2 };
    p.modMixerLevel = { 127, 127, 127 };
    p.modNoise1Color = 0;
    p.modNoise2Color = 40;
    p.carrierSynth = GainStage::off();
    p.carrierMainL = GainStage::unity(); // Vocoder in <- AudioIn left
    p.vcaOn = 0;
    setBands (p, { 6, 5, 13, 5, 12, 6, 2, 8, 10, 12, 13, 10, 6, 12, 13, 14 });
    p.vocLevel = 84;
    p.vocEmphasis = 1;
    p.phOn = 1;
    p.phRate = 26;
    p.phLfo = 1;
    p.phCenter = 93;
    p.phFeedback = 76;
    p.phPeaks = 2;
    p.phSpread = 92;
    p.phDepth = 99;
    p.phInLevel = 127;
    p.phCfMod = Route { .src = pv::srcOutLfo2, .amount = 81 };
    p.phSpreadMod = Route { .src = pv::srcOutLfo1, .amount = 64 };
    p.pgGain = GainStage {}.add (lawAmp, 115);
    p.panOn = 1;
    p.panPan = 64;
    p.panMod = Route { .src = pv::srcOutLfo1, .amount = 14 };
    p.outLevel = 127;
    p.olfo[0] = OutLfoParams { .type = pv::olfoLfoA, .rate = 55, .range = 1, .wave = 0, .phase = 87 }; // LFO 1
    p.olfo[1] = OutLfoParams { .type = pv::olfoSlave, .slaveKind = pv::slaveC, .master = 1, .rate = 22 }; // LFOSlv1
    return p;
}

// keyedvocoder.pch (2.10, poly area; Micro voice count 1; header bend 1). The Noise into
// OscA's FM and pitch 2 inputs has amounts 0 and is left out.
inline Patch keyedVocoder()
{
    Patch p;
    p.midiBendRange = 1;
    p.osc1.coarse = 52;
    p.osc1.wave = 2; // 2.10 waveform 3
    p.vcaOn = 0;
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.dryMode = pv::dryXFade;
    p.drySource = pv::dryRaw;
    p.dryXFade = 127;
    p.shelfPosition = pv::shelfOutput;
    p.shelfFreq = 45;
    p.shelfGain = 35;
    p.shelfMode = 0;
    p.shelfInLevel = 127;
    p.postOn = 1;
    p.postPosition = pv::postAfterShelf;
    p.post = EnvParams { .shape = 0, .attack = 0, .decay = 77, .sustain = 127, .release = 99 };
    p.chOn = 1;
    p.chDetune = 17;
    p.chAmount = 127;
    p.outLevel = 127;
    return p;
}

// Kurt Voco.pch (2.10 "ManhattanTrans", poly area, 1 voice; header bend 1). The header's
// octave field 123 is invalid; taken as no shift.
inline Patch kurtVoco()
{
    Patch p;
    p.midiBendRange = 1;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 51;
    p.vocLevel = 92;
    p.vocEmphasis = 1;
    p.osc1 = OscParams { .type = pv::oscA, .wave = 2, .coarse = 52, .fine = 64, .kbt = 64, .pw = 26, .level = 115,
                         .pitch1 = Route { .src = pv::srcPitchTrack, .amount = 127 },
                         .pitch2 = Route { .src = pv::srcLfo1, .amount = 29 } };
    p.osc2 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1, .level = 0,
                         .pitch1 = Route { .src = pv::srcLfo1, .amount = 29 } };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .master = 1, .detune = 68, .fine = 64, .level = 119 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 71, .fine = 64, .level = 116 };
    p.slv[2] = SlaveParams { .type = pv::slvSaw, .master = 1, .detune = 75, .fine = 64, .level = 121 };
    p.cmixType = pv::cmixMixer8;
    p.noiseLevel = 0;
    p.mixMinus6 = 0;
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 100, .slaveKind = pv::slaveC };
    p.cfType = pv::cfFilterC;
    p.cfMode = pv::outBP;
    p.cfFreq = 78;
    p.cfRes = 81;
    p.cfGc = 0;
    p.vcaOn = 0;
    p.gateOut = GateParams { .on = 1, .attack = 0, .release = 0, .threshold = 58, .ratio = 20, .gate = 0, .hold = 0,
                             .position = pv::gatePre };
    p.outLevel = 127;
    p.ptrkOn = 1; // FilterB -> EnvFollower -> Amplifier -> PartialGen -> Smooth -> OscA pitch 1
    p.ptrkAttack = 90;
    p.ptrkRelease = 51;
    p.ptrkGain = GainStage {}.add (lawAmp, 38);
    p.ptrkRange = 1;
    p.ptrkSmooth = 94;
    return p;
}

// syncVocoder.pch (2.10, poly area, 1 voice; header bend 1). OscSineBank: P18 = 1 and
// BP0 = 31 set all six 2.10 "on" flags, which the conversion inverts to mute 0.
inline Patch syncVocoder()
{
    Patch p;
    p.midiBendRange = 1;
    p.vphOn = 1;
    p.vphRate = 36;
    p.vphLfo = 1;
    p.vphCenter = 62;
    p.vphFeedback = 9;
    p.vphPeaks = 4;
    p.vphSpread = 101;
    p.vphDepth = 91;
    p.vphInLevel = 87;
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.osc2 = OscParams { .type = pv::oscA, .wave = 2, .coarse = 40, .fine = 64, .kbt = 64, .pw = 43,
                         .sync = Route { .src = pv::srcVoiceIn } };
    p.sbOn = 1;
    p.sbMaster = 0;
    p.sbMixin = pv::csrcOsc2;
    p.sbSync = Route { .src = pv::srcVoiceIn };
    p.sb = { SineBankPartial { 64, 56, 114, 0 }, { 53, 72, 127, 0 }, { 83, 58, 90, 0 },
             { 83, 75, 87, 0 }, { 88, 73, 67, 0 }, { 52, 57, 54, 0 } };
    p.cmixType = pv::cmixDirect;
    p.cmixDirect = pv::csrcSineBank;
    p.vcaOn = 0;
    setBands (p, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
    p.vocLevel = 120;
    p.vocEmphasis = 1;
    p.chOn = 1;
    p.chDetune = 74;
    p.chAmount = 101;
    p.outLevel = 122;
    return p;
}

// Vocoder.pch (2.10, Steve Hunt, poly area; Micro voice count 1, the file asks for 4;
// header bend 1). Mixer3: OscA saw on in2, DrumSynth on in3 (mute 2.10 1 -> 0, sounding)
// -> FilterF (slope 2.10 3 -> 2, 24 dB) -> Mod-Env, whose env output is also FilterF
// freq mod 1. OscA's PW mod from an LFOSlvC is kept although a saw does not use it.
inline Patch vocoderSteveHunt()
{
    Patch p;
    p.midiBendRange = 1;
    p.vocLevel = 98;
    p.vocEmphasis = 0; // BP0 = 0
    p.osc1 = OscParams { .type = pv::oscA, .wave = 2, .coarse = 64, .fine = 64, .kbt = 64, .pw = 64, .level = 127,
                         .pwm = Route { .src = pv::srcLfo1, .amount = 47 } };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 64, .slaveKind = pv::slaveC };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOff, pv::csrcOsc1, pv::csrcDrum };
    p.drumOn = 1;
    p.drumLevel = 127;
    p.drum = DrumParams { .osc1Pitch = 127, .osc2Dtune = 127, .osc1Decay = 0, .osc2Decay = 0, .osc1Level = 0,
                          .osc2Level = 127, .filtFreq = 102, .filtRes = 107, .filtSwp = 0, .filtDcy = 74, .filtType = 2,
                          .bendAmt = 127, .bendDecay = 0, .click = 0, .noise = 127, .mute = 0 };
    p.cfType = pv::cfFilterF;
    p.cfFreq = 30;
    p.cfKbt = 64;
    p.cfRes = 15;
    p.cfSlope = 2;
    p.cfFm1 = Route { .src = pv::srcVcaEnv, .amount = 99 };
    p.vcaOn = 1;
    p.vcaModule = pv::envModEnv;
    p.vcaPosition = pv::vcaAfterFilter;
    p.vcaGate = pv::gateKeyboard;
    p.vca = EnvParams { .shape = 0, .attack = 9, .decay = 58, .sustain = 126, .release = 102, .invert = 0 };
    p.outLevel = 127;
    return p;
}

// Squares.pch (3.0, Skeleton, poly area; Micro voice count 1, the file asks for 4; header
// bend 2). Two OscA squares, each with pitch and PW modulated by the two LFOSlvC.
inline Patch squares()
{
    Patch p;
    p.osc1 = OscParams { .type = pv::oscA, .wave = 3, .coarse = 64, .fine = 64, .kbt = 64, .pw = 64, .level = 127,
                         .pitch1 = Route { .src = pv::srcLfo1, .amount = 23 },
                         .pwm = Route { .src = pv::srcLfo2, .amount = 66 } };
    p.osc2 = OscParams { .type = pv::oscA, .wave = 3, .coarse = 64, .fine = 64, .kbt = 64, .pw = 64, .level = 127,
                         .pitch2 = Route { .src = pv::srcLfo2, .amount = 25 },
                         .pwm = Route { .src = pv::srcLfo1, .amount = 67 } };
    p.noiseOn = 1;
    p.noiseColor = 33;
    p.noiseLevel = 29;
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcNoise, pv::csrcOsc2 };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 64, .slaveKind = pv::slaveC };
    p.lfo[1] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 64, .slaveKind = pv::slaveC };
    p.vcaOn = 0;
    p.vocLevel = 65;
    p.vocEmphasis = 1;
    p.outLevel = 78;
    return p;
}

// Indigo.pch (3.0, Skeleton, poly area; Micro voice count 1, the file asks for 4; header
// bend 2). Two SpectralOsc into a VocalFilter whose frequency mod is an LFOSlvB through a
// Diode in mode 2 (full wave).
inline Patch indigo()
{
    Patch p;
    p.osc1 = OscParams { .type = pv::oscSpectral, .coarse = 65, .fine = 0, .kbt = 1, .shape = 84, .partials = 1,
                         .level = 127 };
    p.osc2 = OscParams { .type = pv::oscSpectral, .coarse = 78, .fine = 127, .kbt = 1, .shape = 56, .partials = 0,
                         .level = 78 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcOsc2, pv::csrcOff };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 68, .unipolar = 1, .slaveKind = pv::slaveB };
    p.cfType = pv::cfVowel;
    p.cfVowelL = 3;
    p.cfVowelM = 1;
    p.cfVowelR = 8;
    p.cfVowelIn = 100;
    p.cfVowelSel = 74;
    p.cfVowelFreq = 53;
    p.cfVowelRes = 31;
    p.cfVowelFm = Route { .src = pv::srcLfo1, .amount = 14 };
    p.vcaOn = 0;
    p.vocLevel = 64;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    return p;
}

// ---- The presets of the P2 blocks (B6, C9, C10) ----

// Cylon.pch (2.10, Tommi Lindell, poly area, 1 voice; header bend 2, octave 1). Voice:
// FilterB -> EqMid -> WaveWrap (in and wrap mod from the EqMid) -> Compressor. Carrier:
// OscB square with PW from a Constant -> ADSR (before the filter) -> FilterF -> shelving.
inline Patch cylon()
{
    Patch p;
    p.midiOctaveShift = 1;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 45;
    p.eqOn = 1;
    p.eqFreq = 76;
    p.eqGain = 82;
    p.eqBw = 0;
    p.eqInLevel = 106;
    p.foldOn = 1;
    p.foldWrap = 58;
    p.foldSelfMod = 41;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 83, .threshold = 22, .ratio = 45, .refLevel = 36, .limiter = 22 };
    p.osc1 = OscParams { .type = pv::oscB, .wave = 3, .coarse = 52, .fine = 64, .kbt = 64,
                         .pwm = Route { .src = pv::srcConst, .amount = 18, .constLevel = 127, .constUnipolar = 1 } };
    p.vcaOn = 1;
    p.vcaPosition = pv::vcaBeforeFilter;
    p.vca = EnvParams { .shape = 1, .attack = 32, .decay = 23, .sustain = 127, .release = 68 };
    p.cfType = pv::cfFilterF;
    p.cfFreq = 100;
    p.cfKbt = 0;
    p.cfRes = 0;
    p.cfSlope = 0;
    p.shelfPosition = pv::shelfCarrier;
    p.shelfFreq = 30;
    p.shelfGain = 0;
    p.shelfMode = 0;
    p.shelfInLevel = 127;
    setBands (p, { 2, 3, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14, 15, 16 });
    p.vocLevel = 125;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    return p;
}

// Smoky Robot   MJ.pch (2.10, M. Jentsch, poly area; Micro voice count 1, the file asks
// for 8; header bend 1). Mixer8: OscB saw in 1, two OscSlvC in 2 and 3, the noise key in
// 8 (Noise -> Expander SC Active, sidechain = the voice mix through a FilterE highpass).
inline Patch smokyRobot()
{
    Patch p;
    p.midiBendRange = 1;
    p.ioVoiceInput = pv::voiceStereo;
    p.modMix = pv::modMixer3;
    p.modMixerSrc = { pv::modSrcVoiceL, pv::modSrcVoiceR, pv::modSrcOff };
    p.modMixerLevel = { 105, 105, 127 };
    p.osc1 = OscParams { .type = pv::oscB, .wave = 2, .coarse = 52, .fine = 59, .kbt = 64, .level = 127 };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 76, .fine = 64, .level = 127 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 64, .fine = 74, .level = 127 };
    p.cmixType = pv::cmixMixer8;
    p.cmix8Src = { pv::csrcOsc1, pv::csrcSlv1, pv::csrcSlv2, pv::csrcOff, pv::csrcOff, pv::csrcOff, pv::csrcOff,
                   pv::csrcNoiseKey };
    p.mixMinus6 = 0;
    p.noiseOn = 1;
    p.noiseColor = 0;
    p.nkeyOn = 1;
    p.nkeyAttack = 72;
    p.nkeyRelease = 9;
    p.nkeyThreshold = 79;
    p.nkeyRatio = 45;
    p.nkeyGate = 0;
    p.nkeyHold = 0;
    p.nkeyFilterMode = 2; // HP (2.10 type 3)
    p.nkeyFilterGc = 1;
    p.nkeyFilterFreq = 80;
    p.nkeyFilterKbt = 64;
    p.nkeyFilterRes = 0;
    p.nkeyFilterSlope = 1; // 24 dB
    p.nkeyLevel = 127;
    p.vcaOn = 0;
    setBands (p, { 1, 2, 3, 4, 5, 6, 7, 7, 8, 9, 10, 16, 15, 14, 13, 12 });
    p.vocLevel = 64;
    p.vocEmphasis = 1;
    p.postOn = 1;
    p.post = EnvParams { .shape = 2, .attack = 26, .decay = 69, .sustain = 127, .release = 72 };
    p.outLevel = 127;
    return p;
}

// VoiceOctivider.pch (3.0, Wan Kemper, poly area, 1 voice; header bend 2). Voice:
// Amplifier -> gate -> compressor linked with the vocoder output. Divider: the compressed
// voice -> FilterC -> ClkDiv /2 and /1 -> one FilterD each (FM from the EnvFollower on
// the Amplifier output) -> Mixer3 with a noise. Output: Mixer3 of the compressed voice
// and the compressed vocoder output -> Amplifier 64 (x1, left out) -> chorus.
inline Patch voiceOctivider()
{
    Patch p;
    p.vgGain = GainStage {}.add (lawAmp, 96);
    p.vefAttack = 0;
    p.vefRelease = 20;
    p.gateIn = GateParams { .on = 1, .attack = 58, .release = 40, .threshold = 70, .ratio = 20, .gate = 55, .hold = 0 };
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 20, .threshold = 18, .ratio = 20, .refLevel = 30,
                            .limiter = 18, .link = 1 };
    p.vdivOn = 1;
    p.vdivTrimFreq = 39;
    p.vdivTrimRes = 0;
    p.vdivTrimGc = 0;
    p.vdivDivA = 1;
    p.vdivDivB = 0;
    p.vdivAFreq = 62;
    p.vdivAKbt = 64;
    p.vdivARes = 0;
    p.vdivAFm = Route { .src = pv::srcVoiceEnv, .amount = 88 };
    p.vdivALevel = 125;
    p.vdivBFreq = 75;
    p.vdivBKbt = 64;
    p.vdivBRes = 0;
    p.vdivBFm = Route { .src = pv::srcVoiceEnv, .amount = 88 };
    p.vdivBLevel = 123;
    p.osc1 = OscParams::off();
    p.noiseOn = 1;
    p.noiseColor = 39;
    p.noiseLevel = 92;
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcDivA, pv::csrcNoise, pv::csrcDivB };
    p.vcaOn = 0;
    setBands (p, { 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
    p.vocLevel = 66;
    p.vocEmphasis = 1;
    p.dryMode = pv::dryMixer3;
    p.drySource = pv::dryProcessed;
    p.dryLevelDry = 127;
    p.dryLevelWet = 127;
    p.chOn = 1;
    p.chDetune = 0;
    p.chAmount = 64;
    p.outLevel = 127;
    return p;
}

// ---- The candidate presets ("Try:") ----
// hazardvocodermix3_V2.pch (3.0, Wout Blommers after SamAndrew, poly area, 1 voice; header
// bend 1, octave 2). Voice: FilterB 81. Carrier:
// MasterOsc (pitch mod 1 from an LFOSlvC without master cable, amount 0, morphed) ->
// three OscSlvC -> Mixer8 (111, 106, 111) -> FilterB 42. Output: Vocoder -> chorus ->
// Expander (stereo) -> Mixer3 (AudioIn L 101, Expander L 127, R 127) -> ADSR (keyboard
// gate) -> 2Output with L = R.
inline Patch tryHazard()
{
    Patch p;
    p.midiBendRange = 1;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 81;
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1,
                         .pitch1 = Route { .src = pv::srcLfo1, .amount = 0 } };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 94, .slaveKind = pv::slaveC };
    for (int j = 0; j < 3; ++j)
        p.slv[static_cast<std::size_t> (j)] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 64, .fine = 64 };
    p.slv[0].fine = 60;
    p.slv[0].level = 111;
    p.slv[1].level = 106;
    p.slv[2].level = 111;
    p.cmixType = pv::cmixMixer8;
    p.cmix8Src = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3, pv::csrcOff, pv::csrcOff, pv::csrcOff, pv::csrcOff,
                   pv::csrcOff };
    p.mixMinus6 = 0;
    p.cfType = pv::cfFilterB;
    p.cfFreq = 42;
    p.vcaOn = 0;
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.chOn = 1;
    p.chDetune = 71;
    p.chAmount = 74;
    p.gateOut = GateParams { .on = 1, .attack = 0, .release = 0, .threshold = 54, .ratio = 20, .gate = 0, .hold = 0,
                             .position = pv::gatePost };
    p.omixOn = 1;
    p.omixLevelDry = 101;
    p.omixLevelL = 127;
    p.omixLevelR = 127;
    p.postOn = 1;
    p.postPosition = pv::postAfterOmix;
    p.post = EnvParams { .shape = 0, .attack = 3, .decay = 0, .sustain = 127, .release = 5, .invert = 0 };
    p.outLevel = 127;
    return p;
}

// PulseVocoder.pch (3.0, Rob Hordijk; common area: shared synthesis, Micro 1 voice; header
// bend 2). Voice: AudioIn L and R on Mixer3 in2, in3 -> Compressor.
// Carrier per voice: MasterOsc (pitch mod 1 127 <- Constant 64) -> OscSlvE -> Sample&Hold
// with a LogicInv of its own output (a toggle) -> FilterD HP (60, KBT 64, res 31, FM 64 <-
// the same Constant) -> GainControl (shift 0, control = the toggle) on Mixer3 in1 and in2;
// Noise (24) -> FilterB 107 on in3 -> 4-1Switch (in 2, level 127) -> ADSR (keyboard) ->
// 2Output to the PolyAreaIn channel (L = R). Common: PolyAreaIn L + R in a Mixer3.
// The formant path (FormantOsc, Mixer3, FilterC) reaches only switch inputs 3 and 4.
inline Patch tryPulse()
{
    Patch p;
    p.archSynthesis = pv::synthShared;
    p.midiVoices = 1;
    p.midiBendRange = 2;
    p.ioVoiceInput = pv::voiceStereo;
    p.modMix = pv::modMixer3;
    p.modMixerSrc = { pv::modSrcOff, pv::modSrcVoiceL, pv::modSrcVoiceR };
    p.modMixerLevel = { 127, 127, 127 };
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 20, .threshold = 18, .ratio = 20, .refLevel = 30, .limiter = 12 };
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1,
                         .pitch1 = Route { .src = pv::srcConst, .amount = 127, .constLevel = 64 } };
    p.slv[0] = SlaveParams { .type = pv::slvSine, .master = 0, .detune = 64, .fine = 64 };
    p.spkOn = 1;
    p.spkTrig = pv::csrcSlv1;
    p.spkFreq = 60;
    p.spkKbt = 64;
    p.spkRes = 31;
    p.spkShift = 0;
    p.spkLevel = 127;
    p.spkFm = Route { .src = pv::srcConst, .amount = 64, .constLevel = 64 };
    p.noiseOn = 1;
    p.noiseColor = 24;
    p.noiseHpOn = 1;
    p.noiseHpFreq = 107;
    p.noiseLevel = 127;
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSpike, pv::csrcSpike, pv::csrcNoise };
    p.cswOn = 1;
    p.cswLevel = 127;
    p.vcaOn = 1;
    p.vcaGate = pv::gateKeyboard;
    p.vcaPosition = pv::vcaBeforeFilter;
    p.vca = EnvParams { .shape = 0, .attack = 21, .decay = 77, .sustain = 127, .release = 39 };
    p.voiceOutLevel = 127;
    p.voicePlus6 = 0;
    p.polyMixOn = 1;
    p.polyLevelL = 127;
    p.polyLevelR = 127;
    p.vocLevel = 64;
    p.vocEmphasis = 1;
    p.outLevel = 127;
    // [CurrentNoteDump]: the start keys of the voices
    p.midiStartKey[0] = 52;
    p.midiStartKey[1] = 55;
    p.midiStartKey[2] = 56;
    p.midiStartKey[3] = 55;
    p.midiStartKey[4] = 57;
    p.midiStartKey[5] = 53;
    p.midiStartKey[6] = 52;
    p.midiStartKey[7] = 55;
    p.midiStartKey[8] = 55;
    p.midiStartKey[9] = 53;
    p.midiStartKey[10] = 52;
    p.midiStartKey[11] = 50;
    return p;
}

// HarmonySisters.pch (2.10, Tommi Lindell, poly area, Micro 1 voice; header bend 2).
// Voice: Amplifier 127 -> EqMid -> Compressor. Carrier: FormantOsc
// (76/60, KBT, timbre 118, pitch mod 1 36 <- LFOSlvC1 104, pitch mod 2 21 <- LFOSlvC2 102)
// master of an OscSlvB (PW mod 19 <- LFOSlvC1) -> Mixer3 (124, 116) -> ADSR (keyboard) ->
// three FilterC BP (78/82, 87/75, 95/68, GC off) -> Mixer3 (127, 127, 114) -> FilterD (73,
// KBT 64) -> Mixer3 (HP 67, BP 127, LP 100) -> Vocoder (2.10 band values, Level 125,
// emphasis off) -> 2Output.
inline Patch tryHarmony()
{
    Patch p;
    p.midiBendRange = 2;
    p.vgGain = GainStage {}.add (lawAmp, 127);
    p.eqOn = 1;
    p.eqFreq = 72;
    p.eqGain = 43;
    p.eqBw = 35;
    p.eqInLevel = 124;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 95, .threshold = 15, .ratio = 45, .refLevel = 35, .limiter = 23 };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 104, .slaveKind = pv::slaveC };
    p.lfo[1] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 102, .slaveKind = pv::slaveC };
    p.osc1 = OscParams { .type = pv::oscFormant, .coarse = 76, .fine = 60, .kbt = 1, .level = 124,
                         .pitch1 = Route { .src = pv::srcLfo1, .amount = 36 },
                         .pitch2 = Route { .src = pv::srcLfo2, .amount = 21 } };
    p.oscTimbre[0] = 118;
    p.slv[0] = SlaveParams { .type = pv::slvPulse, .master = 0, .detune = 64, .fine = 64, .pw = 64, .level = 116,
                             .pwm = Route { .src = pv::srcLfo1, .amount = 19 } };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcSlv1, pv::csrcOff };
    p.vcaOn = 1;
    p.vcaGate = pv::gateKeyboard;
    p.vcaPosition = pv::vcaBeforeFilter;
    p.vca = EnvParams { .shape = 1, .attack = 64, .decay = 23, .sustain = 127, .release = 68 };
    p.cfType = pv::cfFormantBank;
    p.fbFreq = { 78, 87, 95 };
    p.fbRes = { 82, 75, 68 };
    p.fbGc = { 0, 0, 0 };
    p.fbLevel = { 127, 127, 114 };
    p.fbDFreq = 73;
    p.fbDKbt = 64;
    p.fbDRes = 0;
    p.fbLevelHp = 67;
    p.fbLevelBp = 127;
    p.fbLevelLp = 100;
    setBands (p, { 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 6, 8, 15, 16, 16 });
    p.vocLevel = 125;
    p.vocEmphasis = 0;
    p.outLevel = 127;
    return p;
}

// The VC_WanVocoder2 family of Wan Kemper (VocPlusHipass.pch, VCWanVocoder03.pch; 3.0, common
// area, Micro 1 voice; header bend 12): Amplifier -> EqMid -> Expander linked
// with the vocoder; MasterOsc with a key-reset LFOSlvA square on pitch mod 1, OscSlvC saws
// into a Mixer3, ADSR Exp, 1Output to PolyAreaIn; bands one up.
inline Patch wanFamily()
{
    Patch p;
    p.archSynthesis = pv::synthShared;
    p.midiVoices = 1;
    p.midiBendRange = 12;
    p.eqOn = 1;
    p.eqBw = 0;
    p.eqInLevel = 127;
    p.gateIn = GateParams { .on = 1, .attack = 20, .release = 32, .threshold = 61, .ratio = 34, .gate = 49, .hold = 44,
                            .link = 1 };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 97, .wave = 1, .phase = 64, .resetOnGate = 1 };
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1, .pitch1 = Route { .src = pv::srcLfo1 } };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .detune = 64, .fine = 54 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .detune = 76, .fine = 64 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcOff };
    p.vcaOn = 1;
    p.vcaGate = pv::gateKeyboard;
    p.vca = EnvParams { .shape = 2, .attack = 26, .sustain = 107, .release = 49 };
    p.voiceOutLevel = 127;
    setBands (p, { 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
    p.vocEmphasis = 1;
    p.outLevel = 127;
    p.drySource = pv::dryProcessed;
    return p;
}

// VocPlusHipass: three saws (the third fine 74), +6 dB, Level 64; Mixer3 of the gated
// vocoder output (127) and the gated voice through a FilterC HP 107, GC on (127);
// Amplifier 123.
inline Patch tryVocPlusHipass()
{
    Patch p = wanFamily();
    p.vgGain = GainStage {}.add (lawAmp, 38);
    p.eqFreq = 93;
    p.eqGain = 89;
    p.osc1.pitch1.amount = 0;
    p.slv[2] = SlaveParams { .type = pv::slvSaw, .detune = 64, .fine = 74 };
    p.cmixSrc[2] = pv::csrcSlv3;
    p.vca.decay = 73;
    p.voicePlus6 = 1;
    p.vocLevel = 64;
    p.dryMode = pv::dryMixer3;
    p.dryLevelDry = 127;
    p.dryLevelWet = 127;
    p.dryHpStages = 1;
    p.dryHpFreq[0] = 107;
    p.dryHpRes[0] = 0;
    p.dryHpGc[0] = 1;
    p.pgGain = GainStage {}.add (lawAmp, 123);
    // [CurrentNoteDump]: the start keys of the voices
    p.midiStartKey[0] = 60;
    p.midiStartKey[1] = 48;
    p.midiStartKey[2] = 62;
    p.midiStartKey[3] = 67;
    p.midiStartKey[4] = 60;
    p.midiStartKey[6] = 67;
    p.midiStartKey[8] = 60;
    p.midiStartKey[9] = 62;
    p.midiStartKey[10] = 60;
    p.midiStartKey[11] = 62;
    p.midiStartKey[12] = 60;
    p.midiStartKey[14] = 67;
    p.midiStartKey[15] = 47;
    p.midiStartKey[16] = 66;
    p.midiStartKey[17] = 57;
    p.midiStartKey[18] = 67;
    p.midiStartKey[19] = 62;
    p.midiStartKey[20] = 35;
    p.midiStartKey[21] = 35;
    p.midiStartKey[22] = 57;
    p.midiStartKey[23] = 67;
    p.midiStartKey[24] = 62;
    p.midiStartKey[25] = 47;
    p.midiStartKey[26] = 66;
    return p;
}

// VCWanVocoder03: two saws, Level 94; Compressor on the gated vocoder output into X-Fade
// input 1, the gated voice through two FilterC HP 101 (GC off) and an Amplifier 127 into
// input 2, crossfade 42; Amplifier 118.
inline Patch tryVcWan03()
{
    Patch p = wanFamily();
    p.vgGain = GainStage {}.add (lawAmp, 55);
    p.eqFreq = 99;
    p.eqGain = 79;
    p.osc1.pitch1.amount = 19;
    p.vca.decay = 64;
    p.vocLevel = 94;
    p.compOut = CompParams { .on = 1, .attack = 82, .release = 10, .threshold = 18, .ratio = 20, .refLevel = 30, .limiter = 23 };
    p.compOutPosition = 1;
    p.dryMode = pv::dryXFade;
    p.dryWetFirst = 1;
    p.dryXFade = 42;
    p.dryGain = GainStage {}.add (lawAmp, 127);
    p.dryHpStages = 2;
    p.dryHpFreq = { 101, 101 };
    p.dryHpRes = { 0, 0 };
    p.dryHpGc = { 0, 0 };
    p.pgGain = GainStage {}.add (lawAmp, 118);
    // [CurrentNoteDump]: the start keys of the voices
    p.midiStartKey[0] = 62;
    p.midiStartKey[2] = 59;
    p.midiStartKey[3] = 57;
    p.midiStartKey[4] = 57;
    p.midiStartKey[5] = 59;
    p.midiStartKey[7] = 57;
    p.midiStartKey[8] = 59;
    p.midiStartKey[10] = 63;
    p.midiStartKey[11] = 58;
    p.midiStartKey[12] = 59;
    p.midiStartKey[13] = 63;
    p.midiStartKey[14] = 62;
    p.midiStartKey[15] = 58;
    p.midiStartKey[16] = 55;
    p.midiStartKey[17] = 57;
    p.midiStartKey[18] = 60;
    p.midiStartKey[20] = 66;
    p.midiStartKey[21] = 61;
    p.midiStartKey[22] = 69;
    p.midiStartKey[23] = 66;
    p.midiStartKey[24] = 62;
    return p;
}

// SocCyclonicVoice.pch (3.0, Stupid Octave Cat, poly area, 1 voice; header bend 2):
// the Cylon voice and carrier (OscB square at KBT 0 with pitch 2 127
// from an EnvFollower on the raw voice), plus the compressed voice through a VocalFilter
// (vowels 1/0/4, navigator 66 + 79 and frequency 61 + 99 from the same envelope follower,
// resonance 65) and a keyboard ADSR into a Mixer3 (93) with the vocoder (127).
inline Patch trySocCyclonic()
{
    Patch p;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 45;
    p.eqOn = 1;
    p.eqFreq = 76;
    p.eqGain = 82;
    p.eqBw = 0;
    p.eqInLevel = 106;
    p.foldOn = 1;
    p.foldWrap = 58;
    p.foldSelfMod = 41;
    p.compIn = CompParams { .on = 1, .attack = 0, .release = 83, .threshold = 22, .ratio = 45, .refLevel = 36, .limiter = 22 };
    p.vefAttack = 0;
    p.vefRelease = 20;
    p.osc1 = OscParams { .type = pv::oscB, .wave = 3, .coarse = 63, .fine = 64, .kbt = 0,
                         .pitch2 = Route { .src = pv::srcVoiceEnv, .amount = 127 },
                         .pwm = Route { .src = pv::srcConst, .amount = 18, .constLevel = 127, .constUnipolar = 1 } };
    p.vcaOn = 1;
    p.vcaPosition = pv::vcaBeforeFilter;
    p.vcaGate = pv::gateKeyboard;
    p.vca = EnvParams { .shape = 1, .attack = 32, .decay = 23, .sustain = 127, .release = 68 };
    p.cfType = pv::cfFilterF;
    p.cfFreq = 127;
    p.cfKbt = 0;
    p.cfRes = 0;
    p.cfSlope = 0;
    p.shelfPosition = pv::shelfCarrier;
    p.shelfFreq = 30;
    p.shelfGain = 0;
    p.shelfMode = 0;
    p.shelfInLevel = 127;
    setBands (p, { 2, 3, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14, 15, 16 });
    p.vocLevel = 125;
    p.vocEmphasis = 1;
    p.dryMode = pv::dryMixer3;
    p.drySource = pv::dryProcessed;
    p.dryLevelDry = 93;
    p.dryLevelWet = 127;
    p.dryVowelOn = 1;
    p.dryVowelL = 1;
    p.dryVowelM = 0;
    p.dryVowelR = 4;
    p.dryVowelIn = 100;
    p.dryVowelSel = 66;
    p.dryVowelFreq = 61;
    p.dryVowelRes = 65;
    p.dryVowelNav = Route { .src = pv::srcVoiceEnv, .amount = 79 };
    p.dryVowelFm = Route { .src = pv::srcVoiceEnv, .amount = 99 };
    p.dryEnvOn = 1;
    p.dryEnv = EnvParams { .shape = 1, .attack = 32, .decay = 23, .sustain = 127, .release = 68 };
    p.outLevel = 120;
    // [CurrentNoteDump]: the start keys of the voices
    p.midiStartKey[0] = 44;
    return p;
}

// Vocoder02.pch (3.0, James J. Clark, poly area, Micro 1 voice; header bend 2):
// FilterB 30 -> EqMid -> Amplifier 107 (B3 after B5); SpectralOsc on PortamentoA;
// Vocoder (bands down one, Level 100) -> Compressor -> ADSR -> FilterC 78 with HP / BP / LP
// mixed (67, 127, 108) -> Mixer3 with the voice through FilterC HP 104 / res 52 (89) ->
// chorus 56 / 112.
inline Patch tryVocoder02()
{
    Patch p;
    p.midiBendRange = 2;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 30;
    p.eqOn = 1;
    p.eqFreq = 70;
    p.eqGain = 94;
    p.eqBw = 52;
    p.eqInLevel = 106;
    p.vgGain = GainStage {}.add (lawAmp, 107);
    p.vgPosition = 1;
    p.portMode = pv::portA;
    p.portTime = 63;
    p.osc1 = OscParams { .type = pv::oscSpectral, .coarse = 64, .fine = 64, .kbt = 0, .shape = 127, .partials = 1,
                         .pitch2 = Route { .src = pv::srcPortamento, .amount = 127 } };
    p.vcaOn = 0;
    setBands (p, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
    p.vocLevel = 100;
    p.vocEmphasis = 1;
    p.compOut = CompParams { .on = 1, .attack = 0, .release = 127, .threshold = 20, .ratio = 55, .refLevel = 40, .limiter = 23 };
    p.compOutPosition = 1;
    p.postOn = 1;
    p.postPosition = pv::postBeforeDry;
    p.post = EnvParams { .shape = 1, .attack = 26, .decay = 77, .sustain = 127, .release = 70 };
    p.ofcOn = 1;
    p.ofcFreq = 78;
    p.ofcRes = 0;
    p.ofcGc = 0;
    p.ofcLevelHp = 67;
    p.ofcLevelBp = 127;
    p.ofcLevelLp = 108;
    p.dryMode = pv::dryMixer3;
    p.drySource = pv::dryProcessed;
    p.dryLevelDry = 89;
    p.dryLevelWet = 127;
    p.dryHpStages = 1;
    p.dryHpFreq[0] = 104;
    p.dryHpRes[0] = 52;
    p.dryHpGc[0] = 1;
    p.chOn = 1;
    p.chDetune = 56;
    p.chAmount = 112;
    p.outLevel = 127;
    // [CurrentNoteDump]: the start keys of the voices
    p.midiStartKey[0] = 45;
    p.midiStartKey[1] = 45;
    p.midiStartKey[2] = 45;
    p.midiStartKey[3] = 45;
    return p;
}

// The fixture of a preset file (presets/<id>.json), or nullptr.
using FixtureFn = Patch (*)();
inline FixtureFn fixtureForPreset (std::string_view id)
{
    if (id == "2vocringmod") return vocRingMod;
    if (id == "ai-voc-phase") return aiVocPhase;
    if (id == "keyedvocoder") return keyedVocoder;
    if (id == "kurt-voco") return kurtVoco;
    if (id == "syncvocoder") return syncVocoder;
    if (id == "vocoder") return vocoderSteveHunt;
    if (id == "squares") return squares;
    if (id == "indigo") return indigo;
    if (id == "cylon") return cylon;
    if (id == "smoky-robot-mj") return smokyRobot;
    if (id == "voice-octivider") return voiceOctivider;
    if (const auto f = archiveFixtureForPreset (id)) return f;
    if (id == "try-hazardvocodermix3-v2") return tryHazard;
    if (id == "try-pulsevocoder") return tryPulse;
    if (id == "try-harmonysisters") return tryHarmony;
    if (id == "try-vocplushipass") return tryVocPlusHipass;
    if (id == "try-vcwanvocoder03") return tryVcWan03;
    if (id == "try-soccyclonicvoice") return trySocCyclonic;
    if (id == "try-vocoder02") return tryVocoder02;
    if (const auto f = moreFixtureForPreset (id)) return f;
    return nullptr;
}

// The fixture for a chain vector case "preset_<name>", or nullptr.
inline FixtureFn fixtureForCase (std::string_view caseName)
{
    if (caseName == "preset_2vocringmod") return vocRingMod;
    if (caseName == "preset_ai_voc_phase") return aiVocPhase;
    if (caseName == "preset_keyedvocoder") return keyedVocoder;
    if (caseName == "preset_kurt_voco") return kurtVoco;
    if (caseName == "preset_sync_vocoder") return syncVocoder;
    if (caseName == "preset_vocoder_steve_hunt") return vocoderSteveHunt;
    if (caseName == "preset_cylon") return cylon;
    if (caseName == "preset_smoky_robot") return smokyRobot;
    if (caseName == "preset_voice_octivider") return voiceOctivider;
    if (const auto f = archiveFixtureForCase (caseName)) return f;
    if (caseName == "preset_try_hazard") return tryHazard;
    if (caseName == "preset_try_pulse") return tryPulse;
    if (caseName == "preset_try_harmony") return tryHarmony;
    if (caseName == "preset_try_vocplushipass") return tryVocPlusHipass;
    if (caseName == "preset_try_vcwan03") return tryVcWan03;
    if (caseName == "preset_try_soccyclonic") return trySocCyclonic;
    if (caseName == "preset_try_vocoder02") return tryVocoder02;
    if (const auto f = moreFixtureForCase (caseName)) return f;
    return nullptr;
}
} // namespace syd::fixtures
