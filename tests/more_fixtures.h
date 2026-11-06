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

using MoreFixtureFn = Patch (*)();

inline MoreFixtureFn moreFixtureForPreset (std::string_view id)
{
    if (id == "try-manhattantrans") return manhattanTrans;
    return nullptr;
}

inline MoreFixtureFn moreFixtureForCase (std::string_view caseName)
{
    if (caseName == "preset_try_manhattantrans") return manhattanTrans;
    return nullptr;
}
} // namespace syd::fixtures
