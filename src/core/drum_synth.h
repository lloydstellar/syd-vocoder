// DrumSynth: the Nord Modular G1 drum module (type 58) in 24-bit fixed point, tested
// tick for tick and sample for sample against tests/vectors/exact
// (tests/exact_block_tests.cpp).
//
//   control (24 kHz, controlTick): trigger edge (trig of the two previous ticks), click
//     amplitude, bend and filter envelopes, pitch (input + bend), two decaying sine
//     oscillators with a one-pole lowpass each, oscillator mix;
//   audio (96 kHz, processSample): 24-bit LFSR noise through a fixed highpass, times the
//     filter envelope and the Noise level, two cascaded state-variable filters (LP, BP or
//     HP) swept by the filter envelope, plus the oscillator mix and the click.
//
// Order as on the chip: the tick runs after every fourth audio sample; its results reach
// the next sample. Parameters are raw Nord values; the tables are the plugin's lookup
// tables (synth_tables, carrier_tables, voice_output_tables).
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

#include <array>

namespace syd
{
class DrumSynth
{
public:
    using Word = dsp24::Word;
    enum class Param { osc1Pitch, osc2Dtune, osc1Decay, osc2Decay, osc1Level, osc2Level, filtFreq, filtRes, filtSwp,
                       filtDcy, filtType, bendAmt, bendDecay, click, noise, mute, numParams };
    static constexpr Word velUnpatched = 0x200000; // an unconnected Vel input reads 0.25
    static constexpr int numParams = static_cast<int> (Param::numParams);

    DrumSynth() noexcept;
    void setParam (Param p, int value) noexcept; // raw 0..127 (Filt. Type 0..2, Mute 0..1)
    // The parameter word for p from the whole value (Osc1 Pitch and Osc2 Dtune: the raw
    // value) and its write, with the words derived from it. For the parameter ramp
    // (core/param_ramp.h); a written word is kept until the next setParam call.
    Word word (Param p) const noexcept;
    void setWord (Param p, Word w) noexcept;
    // State as after loading the module: all state words 0, LFSR at its fixed seed.
    void reset() noexcept;
    // One 24 kHz tick. trig: Keyboard Gate; vel: velocity input; pitch: Keyboard Note.
    void controlTick (Word trig, Word vel = velUnpatched, Word pitch = 0) noexcept;
    // One 96 kHz sample.
    Word processSample() noexcept;

private:
    void write (Param p) noexcept;
    std::array<int, numParams> values {};
    // Parameter words (control and audio parts).
    Word xc6 = 0, xc8 = 0, xc9 = 0, xc13 = 0, xc15 = 0, xc17 = 0; // control X
    Word yc0 = 0, yc1 = 0, yc3 = 0, yc9 = 0;                     // control Y
    Word xa6 = 0, xa7 = 0, ya3 = 0, ya4 = 0, ya6 = 0;            // audio X/Y
    int ftype = 0, mute = 0;
    // Control state and the control-to-audio words.
    Word trig1 = 0, trig2 = 0, bend = 0, fenv = 0, s1 = 0, c1 = 0, lp1 = 0, s2 = 0, c2 = 0, lp2 = 0;
    Word xa3 = 0, xac = 0, yab = 0;
    // Audio state.
    uint32_t lfsr = 0;
    Word hz = 0, flp1 = 0, fbp1 = 0, flp2 = 0, fbp2 = 0, clk = 0;
};
} // namespace syd
