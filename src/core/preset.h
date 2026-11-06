// Syd Vocoder presets: a syd::Patch of raw Nord values plus the seven per-preset knobs
// and the Morph knob.
//
// A preset file (presets/*.json, converted from a Nord Modular patch) is parsed once,
// off the audio thread, into a Preset. Its knobs and Morph are applied to the base patch
// by makePatch(), which is real-time safe: no allocation, no locks. Knob and Morph
// values are raw Nord positions 0..127; the chain ramps the DSP words they change as
// the Nord does (core/param_ramp.h).
#pragma once

#include "core/patch.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace syd
{
struct Preset
{
    static constexpr int numKnobs = 7;
    static constexpr int maxTargets = 8;

    // How the Nord computes a Morph target: whole steps (STEP, TAB1: a parameter value),
    // or a DSP word between two steps (LIN on the words v << 16 or (v << 14) - 0x100000,
    // TAB32 on the level curve in 1/32 steps).
    // pitch: the coarse/fine pair law: coarse and fine morph as one number c * 128 + f and
    // land on whole values. DETUNE: the slave Detune / Dtune fine pair law, the same
    // arithmetic with the partner stored per target.
    enum class MorphLaw { step, tab1, lin16, linPw, tab32, pitch, detune };

    // One parameter moved by a knob or by Morph. `index` is a patchValueIndex();
    // lo..hi is the range of the Nord parameter the knob reaches; `range` (-127..127)
    // and `law` belong to a Morph target.
    struct Target
    {
        int index = -1;
        int lo = 0, hi = 127;
        int range = 0;
        MorphLaw law = MorphLaw::step;
        int pair = -1, pairRange = 0; // pitch: the fine field's index and its morph range
        // DETUNE only: the other parameter of the pair, its morph range (0 when it has no
        // entry in the group), and whether this target is the coarse one.
        int partner = -1, partnerRange = 0;
        bool coarse = false;
    };
    struct Knob
    {
        std::string label; // empty: the knob does nothing in this preset
        std::string nord;  // the patch's own assignment ("K3: Vocoder1 / outgain") or "added"
        int initial = 0;   // knob position that gives the stored value
        int count = 0;
        std::array<Target, maxTargets> targets {};
    };
    enum class MorphMidi { none, aftertouch, cc };

    std::string id, name, credit, status;
    Patch base;                       // morph targets hold their unmorphed value
    std::array<Knob, numKnobs> knobs {};
    Knob morph;                       // targets with their ranges; initial = stored morph knob
    MorphMidi morphMidi = MorphMidi::none;
    int morphCc = 0;
    int defaultVoices = 1;            // the render checks' voice count; the plugin keeps VOICES
    bool sidechainCarrier = false;    // the patch's own carrier is the sidechain (Nord Input R)
    // Level calibration: clean gains in dB that the plugin adds to INPUT
    // (before the converter model) and OUTPUT (after the chain). Not part of the Nord chain.
    // `calibrated` is false when the file has no measured trims (both 0 dB then).
    double inputTrimDb = 0.0, outputTrimDb = 0.0;
    bool calibrated = false;
};

// Values of the plugin's controls that shape the patch.
struct Controls
{
    std::array<int, Preset::numKnobs> knobs {}; // 0..127
    int morph = 0;                              // 0..127
    int voices = 1;                             // 1..32; per-voice synthesis is capped at 16
    bool sidechainCarrier = false;              // CARRIER switch: false = internal synth (INT)
    bool operator== (const Controls&) const = default;
};

// The controls as stored in the preset (knob and Morph positions, voices, carrier). The
// plugin takes the knobs and Morph from here on a preset change, not the voices.
Controls presetControls (const Preset& p) noexcept;

// The patch for these control values. Real-time safe.
Patch makePatch (const Preset& p, const Controls& c) noexcept;

// The Nord's knob law: a knob, MIDI CC or aftertouch at position k
// (0..127) gives lo + ((hi - lo + 1) k) >> 7: always the full range.
int knobValue (int k, int lo, int hi) noexcept;
// The Nord's Morph laws, for a parameter at whole value `base`
// (lo..hi) with morph range `range` and the Morph knob at m (0..127):
// a whole value (STEP, TAB1) ...
int morphStep (int base, int range, int m, int hi) noexcept;
// ... or the DSP word (LIN16, LINPW, TAB32).
int32_t morphWord (Preset::MorphLaw law, int base, int range, int m) noexcept;
// The pitch law: coarse and fine for Morph m from the base values c, f and their
// ranges rc, rf.
void morphPitch (int c, int f, int rc, int rf, int m, int& coarse, int& fine) noexcept;
// ... or, for DETUNE, the combined index 128 coarse + fine (coarse = index >> 7, fine =
// index & 127), from the whole base values and ranges of both parameters.
int morphDetuneIndex (int coarse, int fine, int rangeCoarse, int rangeFine, int m) noexcept;

// A MIDI message that moves this preset's Morph: channel aftertouch when the patch
// assigns aftertouch to Morph 1, or the assigned control change. Sets m (0..127, the
// knob law with max 127 is the identity) and returns true. Real-time safe.
bool morphFromMidi (const Preset& p, const uint8_t* data, int size, int& m) noexcept;

// Highest voice count of a synthesis mode (per voice: 16; shared: 32).
int maxVoices (int archSynthesis) noexcept;

// Parses a preset file. Unknown patch fields, bad targets and missing members are errors.
// Not for the audio thread.
bool parsePreset (std::string_view json, Preset& out, std::string& error);
} // namespace syd
