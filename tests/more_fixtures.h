// Exact patches of further presets from public patch archives. Every value is transcribed
// by hand from the original .pch patch file, at the Micro voice count. The converted preset
// must equal these patches (tests/preset_tests.cpp); the chain vectors hold the same values
// in an independent table and tests/chain_tests.cpp checks that both agree.
#pragma once

#include "core/patch.h"

#include <string_view>

namespace syd::fixtures
{
// ManhattanTrans.pch (MM30Bank1.zip, 3.0; Micro factory bank): Kurt Voco's patch with a
// FilterB 57 as the carrier filter (Kurt Voco: FilterC BP 78, resonance 81). Header 1
// voice, bend 1, octave 2; [CurrentNoteDump] key 55.
inline Patch manhattanTrans()
{
    Patch p;
    p.midiBendRange = 1;
    p.midiStartKey[0] = 55;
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
    p.cfType = pv::cfFilterB;
    p.cfFreq = 57;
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

// VocoderStarter.pch (3.0, all in the poly area): Amplifier 63 on the voice; OscA (square,
// PW 49, PW MA 30) and OscB (coarse 76, square, PW MA 45), both PW mod inputs from an
// LFOSlvC (rate 45) whose master is OscA's Slv output; Noise (color 0) through an
// EqShelving (111, gain 102, high, in 127); Mixer3 106 / 80 / 61; Vocoder identity, Level
// 114, emphasis off; ADSR (Log 70/77/127/83, keyboard) on the vocoder output; EqMid (89, 77,
// 64, in 127); 2Output 127. Header bend 1, octave 2; no start keys.
inline Patch vocoderStarter()
{
    Patch p;
    p.midiBendRange = 1;
    p.vgGain = GainStage {}.add (lawAmp, 63);
    p.vocLevel = 114;
    p.vocEmphasis = 0;
    p.osc1 = OscParams { .type = pv::oscA, .wave = 3, .coarse = 64, .fine = 64, .kbt = 64, .pw = 49, .level = 106,
                         .pwm = Route { .src = pv::srcLfo1, .amount = 30 } };
    p.osc2 = OscParams { .type = pv::oscB, .wave = 3, .coarse = 76, .fine = 64, .kbt = 64, .level = 80,
                         .pwm = Route { .src = pv::srcLfo1, .amount = 45 } };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 45, .slaveKind = pv::slaveC,
                           .master = pv::lfoMasterOsc1 };
    p.noiseOn = 1;
    p.noiseColor = 0;
    p.noiseLevel = 61;
    p.nshelfOn = 1;
    p.nshelfFreq = 111;
    p.nshelfGain = 102;
    p.nshelfMode = 1;
    p.nshelfInLevel = 127;
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcOsc1, pv::csrcOsc2, pv::csrcNoise };
    p.vcaOn = 0;
    p.postOn = 1;
    p.postPosition = pv::postAfterSynth;
    p.post = EnvParams { .shape = 0, .attack = 70, .decay = 77, .sustain = 127, .release = 83 };
    p.oeqOn = 1;
    p.oeqFreq = 89;
    p.oeqGain = 77;
    p.oeqBw = 64;
    p.oeqInLevel = 127;
    p.outLevel = 127;
    return p;
}

// VocoderSuperb.pch (3.0, poly area): the voice from Input R (fed from host left, spec B2)
// through FilterB 34, EqMid (70, gain 64, bandwidth 52, in 106) and Amplifier 107 to the
// Vocoder; SpectralOsc (shape 127, partials 1, KBT on) as the carrier; Vocoder identity,
// Level 100, emphasis off; Compressor (0/127/20/55/40/23), ADSR (Lin 26/77/127/70, keyboard),
// FilterC 78 (res 0, GC off) with HP 67 / BP 127 / LP 108 mixed; StereoChorus bypassed (no
// O9); 2Output 127. An EnvFollower on the Amplifier has no output cable. Header bend 2;
// start keys 55, 50, 59, 48.
inline Patch vocoderSuperb()
{
    Patch p;
    p.midiBendRange = 2;
    p.midiStartKey[0] = 55;
    p.midiStartKey[1] = 50;
    p.midiStartKey[2] = 59;
    p.midiStartKey[3] = 48;
    p.vfType = pv::vfFilterB;
    p.vfFreqB = 34;
    p.eqOn = 1;
    p.eqFreq = 70;
    p.eqGain = 64;
    p.eqBw = 52;
    p.eqInLevel = 106;
    p.vgGain = GainStage {}.add (lawAmp, 107);
    p.vgPosition = 1;
    p.osc1 = OscParams { .type = pv::oscSpectral, .coarse = 64, .fine = 64, .kbt = 1, .shape = 127, .partials = 1 };
    p.vcaOn = 0;
    p.vocLevel = 100;
    p.vocEmphasis = 0;
    p.compOut = CompParams { .on = 1, .attack = 0, .release = 127, .threshold = 20, .ratio = 55, .refLevel = 40,
                             .limiter = 23 };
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
    p.outLevel = 127;
    return p;
}

// MultiVoc.pch (3.0, Rob Hordijk): common area FilterA 88 on the voice, the Vocoder (identity,
// Level 64, emphasis on) on PolyAreaIn left, 2Output 127. Poly area: MasterOsc (KBT on) ->
// OscSlvB (64/64, PW 64, PW MA 32 from an LFOSlvE 72 on the default master); two
// Sample&Hold / LogicInv toggles, the first triggered by the slave, the second by the first,
// each through a LevAdd 32 (bipolar); Mixer3 127 / 127 / 127; GainControl (Lvl Shift off)
// with a Smooth 42 of the keyboard gate; 1Output 115 to PolyAreaIn left. Bend 2, Micro 2 voices.
inline Patch multiVoc()
{
    Patch p;
    p.archSynthesis = pv::synthShared;
    p.midiVoices = 2;
    p.midiBendRange = 2;
    p.vfType = pv::vfFilterA;
    p.vfFreqA = 88;
    p.vocLevel = 64;
    p.vocEmphasis = 1;
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.slv[0] = SlaveParams { .type = pv::slvPulse, .master = 0, .detune = 64, .fine = 64, .pw = 64, .level = 127,
                             .pwm = Route { .src = pv::srcLfo1, .amount = 32 } };
    p.lfo[0] = LfoParams { .on = 1, .mode = pv::lfoSlave, .rate = 72, .slaveKind = pv::slaveE };
    p.subOn = 1;
    p.subTrig = pv::csrcSlv1;
    p.subOffset = { 32, 32 };
    p.subUnipolar = { 0, 0 };
    p.subLevel = { 127, 127 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSubA, pv::csrcSubB };
    p.vcaOn = 1;
    p.vcaModule = pv::envSmoothGate;
    p.vcaGate = pv::gateKeyboard;
    p.vcaPosition = pv::vcaBeforeFilter;
    p.vcaSmooth = 42;
    p.vcaShift = 0;
    p.voiceOutLevel = 115;
    p.voicePlus6 = 0;
    p.outLevel = 127;
    return p;
}

// BasicVocoder.pch by David Peck (3.0, all in the poly area): Input L and R in a Mixer3 (in2 113,
// in3 113); EqShelving 48 (low, in 127; its gain 64 is moved to 50 by morph group 2 at its
// stored 63, range -28) and EqShelving 83 (high, gain 64, in 110) on the voice; an EnvFollower
// (0/38) on the mix. MasterOsc (KBT on) with three OscSlvC (52/58, 64/64, 71/70) in a Mixer3
// 127 / 120 / 110, a StereoChorus 99 / 127 summed back in a Mixer3 (127, 127), an EqShelving 83
// (high, gain 64, in 115). Vocoder bands down one, Level 77, emphasis on. X-Fade 124 of the
// carrier (in1) and the vocoder (in2), a 1-4Switch (output 1, level 127), a GainControl (Lvl
// Shift off) on the voice envelope, 2Output 110. Morph group 1 (both high shelf gains) is
// applied by the preset, not part of this base patch. Bend 2.
inline Patch basicVocoderPeck()
{
    Patch p;
    p.ioVoiceInput = pv::voiceStereo;
    p.modMix = pv::modMixer3;
    p.modMixerSrc = { pv::modSrcOff, pv::modSrcVoiceL, pv::modSrcVoiceR };
    p.modMixerLevel = { 127, 113, 113 };
    p.vefAttack = 0;
    p.vefRelease = 38;
    p.midiBendRange = 2;
    p.vshOn = { 1, 1 };
    p.vshFreq = { 48, 83 };
    p.vshGain = { 50, 64 };
    p.vshMode = { 0, 1 };
    p.vshInLevel = { 127, 110 };
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 64, .fine = 64, .kbt = 1 };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 52, .fine = 58, .level = 127 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 64, .fine = 64, .level = 120 };
    p.slv[2] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 71, .fine = 70, .level = 110 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3 };
    p.vcaOn = 0;
    p.cchOn = 1;
    p.cchDetune = 99;
    p.cchAmount = 127;
    p.cchLevelL = 127;
    p.cchLevelR = 127;
    p.shelfPosition = pv::shelfCarrier;
    p.shelfFreq = 83;
    p.shelfGain = 64;
    p.shelfMode = 1;
    p.shelfInLevel = 115;
    p.vocBands = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    p.vocLevel = 77;
    p.vocEmphasis = 1;
    p.dryMode = pv::dryXFade;
    p.drySource = pv::dryCarrier;
    p.dryXFade = 124;
    p.oswOn = 1;
    p.oswLevel = 127;
    p.ogcOn = 1;
    p.ogcShift = 0;
    p.ogcCtl = pv::srcVoiceEnv;
    p.outLevel = 110;
    return p;
}

// VocCarrierSwitch.pch (3.0, all in the poly area): two Amplifiers 127 on the voice; an
// EnvFollower (0/20) after them, through an Amplifier 73 and a Smooth 58 into the X-Fade's
// modulation input (MA 127). MasterOsc (pitch 52, KBT on) with three OscSlvC (64/71, 76/66,
// 83/50) in a Mixer3 127 / 127 / 91, a 4-1Switch (input 1, level 124) to the Vocoder and the
// X-Fade's input 1. Vocoder identity, Level 127, emphasis on, to input 2 (crossfade 39). ADSR
// (Log 21/77/127/28, keyboard) after the X-Fade; 2Output 115. Bend 2.
inline Patch vocCarrierSwitch()
{
    Patch p;
    p.midiBendRange = 2;
    p.vgGain = GainStage {}.add (lawAmp, 127).add (lawAmp, 127);
    p.vefAttack = 0;
    p.vefRelease = 20;
    p.vsmOn = 1;
    p.vsmAmp = 73;
    p.vsmTime = 58;
    p.osc1 = OscParams { .type = pv::oscMaster, .coarse = 52, .fine = 64, .kbt = 1 };
    p.slv[0] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 64, .fine = 71, .level = 127 };
    p.slv[1] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 76, .fine = 66, .level = 127 };
    p.slv[2] = SlaveParams { .type = pv::slvSaw, .master = 0, .detune = 83, .fine = 50, .level = 91 };
    p.cmixType = pv::cmixMixer3;
    p.cmixSrc = { pv::csrcSlv1, pv::csrcSlv2, pv::csrcSlv3 };
    p.cswOn = 1;
    p.cswLevel = 124;
    p.vcaOn = 0;
    p.vocLevel = 127;
    p.vocEmphasis = 1;
    p.dryMode = pv::dryXFade;
    p.drySource = pv::dryCarrier;
    p.dryXFade = 39;
    p.dryXfMod = Route { .src = pv::srcVoiceEnvSmooth, .amount = 127 };
    p.postOn = 1;
    p.postPosition = pv::postAfterShelf;
    p.post = EnvParams { .shape = 0, .attack = 21, .decay = 77, .sustain = 127, .release = 28 };
    p.outLevel = 115;
    return p;
}

using MoreFixtureFn = Patch (*)();

inline MoreFixtureFn moreFixtureForPreset (std::string_view id)
{
    if (id == "try-manhattantrans") return manhattanTrans;
    if (id == "try-vocoderstarter") return vocoderStarter;
    if (id == "try-vocodersuperb") return vocoderSuperb;
    if (id == "try-multivoc") return multiVoc;
    if (id == "try-basicvocoder-peck") return basicVocoderPeck;
    if (id == "try-voccarrierswitch") return vocCarrierSwitch;
    return nullptr;
}

inline MoreFixtureFn moreFixtureForCase (std::string_view caseName)
{
    if (caseName == "preset_try_manhattantrans") return manhattanTrans;
    if (caseName == "preset_try_vocoderstarter") return vocoderStarter;
    if (caseName == "preset_try_vocodersuperb") return vocoderSuperb;
    if (caseName == "preset_try_multivoc") return multiVoc;
    if (caseName == "preset_try_basicvocoder_peck") return basicVocoderPeck;
    if (caseName == "preset_try_voccarrierswitch") return vocCarrierSwitch;
    return nullptr;
}
} // namespace syd::fixtures
