// The parameter ramp of the Nord Modular G1.
//
// A knob, MIDI CC, aftertouch or morph change of a continuous parameter does not reach
// the DSP at once. The new parameter word is queued, and the current word moves toward
// it once per ramp tick:
//
//     cur -= asr(cur - target, shift)            (arithmetic shift: rounds to -infinity)
//     if -255 < cur - target < 255: cur = target and the entry is free
//     the new cur is written to every voice
//
// shift is 4, 5 or 6 per parameter. One queue per slot has 25 entries; a pass walks
// them in index order. A change of a parameter that is already in the queue only
// replaces its target (the ramp continues from the current word, with its shift);
// otherwise it takes the lowest free entry. With all 25 busy, entry 0 is written at its
// target (the current word of its parameter is not updated) and taken over. The queue
// writes nothing itself: the first write is in the next pass. A patch load clears it.
//
// Timing: one pass per ramp tick at exactly 4096 Hz, on the 96 kHz island pass k at
// island sample ceil(375 k / 16) (96000 / 4096 = 23.4375 samples), counted from sample 0
// after a patch load. Syd Vocoder uses this rate as a fixed clock.
//
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include <array>
#include <cstdint>

namespace syd
{
class ParamRamp
{
public:
    using Word = int32_t;
    static constexpr int numEntries = 25; // per slot
    static constexpr int snap = 255;      // |cur - target| < 255 ends the ramp
    static constexpr int64_t passNum = 375, passDen = 16; // island samples per pass

    // An entry 0 that was taken over by queue(): its parameter id and target. The caller
    // writes the target to the DSP words; the parameter's current word stays as it was.
    struct Flush
    {
        int id = -1;
        Word target = 0;
    };

    // All entries free; the next pass at island sample 0.
    void clear() noexcept;
    // A new target word for parameter id (>= 0) with its shift (4..6). Returns the flushed
    // entry when all 25 entries were busy, else id -1.
    Flush queue (int id, Word target, int shift) noexcept;
    bool busy (int id) const noexcept;
    // Frees the entry of id, if any (not a Nord operation: the chain calls it when a
    // module leaves the patch while its parameter ramps).
    void cancel (int id) noexcept;
    int count() const noexcept;
    // Busy parameter of entry i (0..24), or -1.
    int entry (int i) const noexcept { return e[static_cast<std::size_t> (i)].id; }

    // True when a pass is due at island sample n (call once per sample, n increasing from
    // 0 after clear()); moves the schedule to the next pass.
    bool due (int64_t n) noexcept
    {
        if (n < nextSample)
            return false;
        ++k;
        nextSample = (passNum * k + passDen - 1) / passDen;
        return true;
    }

    // One pass: steps every busy entry in index order. cur[id] is the parameter's current
    // word (the parameter record); write (id, word) writes it to the DSP words.
    template <typename Write>
    void pass (Word* cur, Write&& write) noexcept
    {
        for (auto& en : e)
        {
            if (en.id < 0)
                continue;
            Word& c = cur[en.id];
            c = step (c, en.target, en.shift);
            const int id = en.id;
            if (c == en.target)
                en.id = -1;
            write (id, c);
        }
    }

    // One step of the arithmetic: the new current word.
    static Word step (Word cur, Word target, int shift) noexcept
    {
        const int64_t d = int64_t { cur } - target;
        int64_t c = cur - (d >> shift);
        const int64_t r = c - target;
        if (r > -snap && r < snap)
            c = target;
        return static_cast<Word> (c);
    }

private:
    struct Entry
    {
        int id = -1; // -1: free
        int shift = 0;
        Word target = 0;
    };
    std::array<Entry, numEntries> e {};
    int64_t k = 0, nextSample = 0;
};
} // namespace syd
