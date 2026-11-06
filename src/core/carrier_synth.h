// Carrier synth: the polyphonic internal carrier of Syd Vocoder, built as in the Nord's
// common-area vocoder patches ("shared" synthesis, blocks C2, C5, O11):
//
//   per voice:  OscA saw (C2) -> ADSR-Env VCA (C5) -> 1Output Level into the poly-area bus
//   all voices: PolyAreaIn (x2 with "+6 dB", one 96 kHz sample later) -> Vocoder carrier
//
// plus the MIDI side (syd::VoiceAllocator: voice allocation, retrigger, pitch bend).
//
// Rates: processSample() is one 96 kHz sample. After every fourth sample (block
// counter 4, the same phase as the Vocoder) the envelopes run one 24 kHz tick.
// Real-time safe: all voices are preallocated, no allocation, no locks, no I/O.
#pragma once

#include "core/adsr.h"
#include "core/dsp24.h"
#include "core/osc_a.h"
#include "core/voice_allocator.h"

#include <array>
#include <cstdint>

namespace syd
{
class CarrierSynth
{
public:
    using Word = dsp24::Word;

    static constexpr int maxVoices = VoiceAllocator::maxVoices;
    static constexpr int defaultVoices = VoiceAllocator::defaultVoices;
    static constexpr int defaultBendRange = VoiceAllocator::defaultBendRange;

    struct Params
    {
        // OscA (raw Nord values)
        int coarse = 64, fine = 64, kbt = 64;
        // ADSR-Env. Default: the VCA envelope of the preset "WP Vocoder"
        // (Deep Vocoder): Log, attack 23 (8.5 ms), decay 77, sustain 127, release 51 (59 ms).
        Adsr::Shape shape = Adsr::Shape::log;
        int attack = 23, decay = 77, sustain = 127, release = 51;
        // 1Output Level of each voice into the poly-area bus (voice.outLevel) and
        // the PolyAreaIn "+6 dB" switch (voice.plus6).
        int voiceLevel = 127;
        bool plus6 = false;
    };

    CarrierSynth() noexcept;

    void setParams (const Params& p) noexcept;
    const Params& params() const noexcept { return prm; }

    // Number of playing voices, 1..maxVoices. Voices above the new count are silenced.
    void setNumVoices (int n) noexcept;
    int numVoices() const noexcept { return alloc.numVoices(); }

    // Pitch bend range in semitones (0..24).
    void setBendRange (int semitones) noexcept { alloc.setBendRange (semitones); }

    // State after loading a patch: envelopes at 0, keys released, block counter at
    // 1, bus empty. Oscillator start phases come from the Nord's LCG
    // (x = x * 0x0BB38435 + 0x3619636B), started at `seed`, one value per voice.
    void reset (uint32_t seed) noexcept;

    // MIDI. Velocity is ignored (no preset uses it). The allocation rules are in
    // voice_allocator.h.
    void noteOn (int key) noexcept { alloc.noteOn (key); }
    void noteOff (int key) noexcept { alloc.noteOff (key); }
    void allNotesOff() noexcept { alloc.allNotesOff(); }
    void sustain (bool down) noexcept { alloc.sustain (down); }
    bool sustainDown() const noexcept { return alloc.sustainDown(); }
    void pitchBend (int value14) noexcept { alloc.pitchBend (value14); } // 0..16383, 8192 = centre

    // Voice level control, used by noteOn/noteOff and by the vector tests.
    // startVoice: new key, gate high (the envelope starts its attack from the current
    // level at the next tick if the gate was low). retriggerVoice: new key while the gate
    // stays high; the envelope sees the gate low for one tick, then high again.
    void startVoice (int v, int key) noexcept { alloc.startVoice (v, key); }
    void retriggerVoice (int v, int key) noexcept { alloc.retriggerVoice (v, key); }
    void releaseVoice (int v) noexcept { alloc.releaseVoice (v); }
    void setBendOffset (Word offset) noexcept { alloc.setBendOffset (offset); } // 0x8000 = 1 semitone

    // One 96 kHz sample of the carrier (the PolyAreaIn output).
    Word processSample() noexcept;

    // State queries for tests and diagnostics.
    int voiceKey (int v) const noexcept { return alloc.key (v); }
    bool voiceGate (int v) const noexcept { return alloc.gate (v); }
    Word voiceEnv (int v) const noexcept { return voices[static_cast<std::size_t> (v)].env; }
    Word bendOffset() const noexcept { return alloc.bendOffset(); }
    int blockCounter() const noexcept { return phase + 1; }

    static uint32_t lcgNext (uint32_t x) noexcept;
    static Word phaseFromLcg (uint32_t x) noexcept;

private:
    struct Voice
    {
        OscA osc;
        Adsr adsr;
        Word env = 0; // envelope output of the last tick (held for 4 samples)
    };

    void controlTick() noexcept;

    Params prm;
    VoiceAllocator alloc;
    std::array<Voice, maxVoices> voices {};
    Word voiceLevelWord = 0;
    Word busPrev = 0; // poly-area bus of the previous sample (PolyAreaIn reads it)
    int phase = 0;    // block counter - 1 of the next sample
};
} // namespace syd
