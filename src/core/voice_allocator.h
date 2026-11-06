// MIDI side of the polyphonic carrier: voice allocation, retrigger and pitch bend. The
// allocation follows the Nord's rules:
//   - free voices are taken in the order they became free; after a patch load the order
//     is 1, 2, .., N-1, 0;
//   - with all voices held the oldest note-on is stolen, except when the new key is above
//     the lowest held key and the oldest voice holds that key: then the second oldest;
//   - a note-off releases the newest held voice with that key, which goes to the end of the
//     free list; a repeated note-on of a held key takes another voice;
//   - one voice (mono) follows the same rules, so a release does not return to a key that
//     is still held.
// Retrigger (a stolen voice): the Nord writes the gate low and high again within one
// note-on; here the next 24 kHz envelope tick sees it low once (our choice).
// Sustain pedal and all notes off: see sustain() and allNotesOff(). CC 120 and 121, poly
// aftertouch: no effect on the voices.
// Unplayed voices keep their start key (the patch's [CurrentNoteDump], Chain::reset).
// Real-time safe: fixed-size state.
#pragma once

#include "core/dsp24.h"

#include <array>
#include <cstdint>

namespace syd
{
class VoiceAllocator
{
public:
    using Word = dsp24::Word;
    static constexpr int maxVoices = 32;
    static constexpr int defaultVoices = 4;
    static constexpr int defaultBendRange = 2; // semitones (midi.bendRange)

    VoiceAllocator() noexcept { reset(); }

    // Keys released, every voice at key 64 (or startKeys[v]), no bend, the free order of a
    // patch load; keeps voice count and bend range.
    void reset (const int* startKeys = nullptr) noexcept;

    // Number of playing voices, 1..maxVoices. A change releases every key and restores the
    // free order of a patch load (the Nord rebuilds its voice ring only at a patch load);
    // the voices keep their keys.
    void setNumVoices (int n) noexcept;
    int numVoices() const noexcept { return voiceCount; }
    void setBendRange (int semitones) noexcept; // 0..24

    void noteOn (int key) noexcept;
    void noteOff (int key) noexcept;
    // MIDI CC 123: the pedal goes up without its release pass, then every held
    // voice gets a note-off, newest first.
    void allNotesOff() noexcept;
    // MIDI CC 64, down for any value above 0. While down a note-off only marks
    // its voice as held by the pedal; up: every pedal-held voice,
    // newest first, gets a normal note-off of its key.
    void sustain (bool down) noexcept;
    bool sustainDown() const noexcept { return pedalDown; }
    // The common area's voice list (one voice, the mono rules): allocated by the same note-on,
    // released by the same note-off handler, with this allocator's
    // pedal. nullptr: none (CarrierSynth).
    void setCommon (VoiceAllocator* c) noexcept { common = c; }
    void pitchBend (int value14) noexcept; // 0..16383, 8192 = centre

    // Voice level control (used by noteOn/noteOff and by the vector tests).
    void startVoice (int v, int key) noexcept;
    void retriggerVoice (int v, int key) noexcept;
    void releaseVoice (int v) noexcept;
    void setBendOffset (Word offset) noexcept { bend = offset; } // note-signal LSBs, 0x8000 = 1 semitone

    int key (int v) const noexcept { return voices[static_cast<std::size_t> (v)].key; }
    // Key held (the Keyboard Gate without the one-tick retrigger dip).
    bool gate (int v) const noexcept { return voices[static_cast<std::size_t> (v)].gate; }
    bool anyGate() const noexcept;
    Word bendOffset() const noexcept { return bend; }

    // Keyboard Gate as the envelope sees it at this 24 kHz tick (64 units or 0). Clears
    // the retrigger flag: call once per voice per tick.
    Word tickGate (int v) noexcept
    {
        auto& s = voices[static_cast<std::size_t> (v)];
        const bool high = s.gate && ! s.forceLowTick;
        s.forceLowTick = false;
        return high ? 0x200000 : 0;
    }

private:
    struct Slot
    {
        int key = 64;
        bool gate = false;
        bool forceLowTick = false; // retrigger: next envelope tick sees the gate low
        bool pedalHeld = false;    // released while the pedal is down (node state 2)
        uint64_t onStamp = 0;      // order of note-on (the ring order of held voices)
        uint64_t offStamp = 0;     // order of becoming free (the free list)
    };

    void freeOrder() noexcept;
    void releaseKey (int key, bool pedal) noexcept; // in this area

    std::array<Slot, maxVoices> voices {};
    int voiceCount = defaultVoices;
    int bendRange = defaultBendRange;
    Word bend = 0;
    uint64_t stamp = 0;
    int lowKey = 127; // the lowest held key, kept with the Nord's update rules
    bool pedalDown = false;
    VoiceAllocator* common = nullptr;
    int newestHeld (uint64_t below) const noexcept; // held voice with the largest onStamp < below
};
} // namespace syd
