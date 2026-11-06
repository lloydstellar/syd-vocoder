// Voice allocation and pitch bend (voice_allocator.h): the Nord's rules.
#include "core/voice_allocator.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>

namespace syd
{
void VoiceAllocator::freeOrder() noexcept
{
    // The ring after a patch load: the first note takes voice 1, then 2, ..,
    // N-1, 0.
    for (int i = 0; i < voiceCount; ++i)
        voices[static_cast<std::size_t> (i)].offStamp = static_cast<uint64_t> (i == 0 ? voiceCount : i);
    stamp = static_cast<uint64_t> (voiceCount);
    lowKey = 127;
}

void VoiceAllocator::reset (const int* startKeys) noexcept
{
    for (int i = 0; i < maxVoices; ++i)
    {
        Slot& v = voices[static_cast<std::size_t> (i)];
        v = Slot {};
        if (startKeys != nullptr)
            v.key = std::clamp (startKeys[i], 0, 127);
    }
    bend = 0;
    pedalDown = false;
    freeOrder();
}

void VoiceAllocator::setNumVoices (int n) noexcept
{
    n = std::clamp (n, 1, maxVoices);
    if (n == voiceCount)
        return;
    for (auto& v : voices)
        v.gate = v.forceLowTick = v.pedalHeld = false;
    voiceCount = n;
    freeOrder();
}

void VoiceAllocator::setBendRange (int semitones) noexcept { bendRange = std::clamp (semitones, 0, 24); }

bool VoiceAllocator::anyGate() const noexcept
{
    for (int i = 0; i < voiceCount; ++i)
        if (voices[static_cast<std::size_t> (i)].gate)
            return true;
    return false;
}

void VoiceAllocator::startVoice (int i, int key) noexcept
{
    Slot& v = voices[static_cast<std::size_t> (std::clamp (i, 0, maxVoices - 1))];
    v.key = std::clamp (key, 0, 127);
    v.gate = true;
    v.forceLowTick = false;
    v.pedalHeld = false;
    v.onStamp = ++stamp;
}

void VoiceAllocator::retriggerVoice (int i, int key) noexcept
{
    Slot& v = voices[static_cast<std::size_t> (std::clamp (i, 0, maxVoices - 1))];
    v.key = std::clamp (key, 0, 127);
    v.gate = true;
    v.forceLowTick = true;
    v.pedalHeld = false;
    v.onStamp = ++stamp;
}

void VoiceAllocator::releaseVoice (int i) noexcept
{
    Slot& v = voices[static_cast<std::size_t> (std::clamp (i, 0, maxVoices - 1))];
    v.gate = false;
    v.forceLowTick = false;
    v.pedalHeld = false;
    v.offStamp = ++stamp;
}

void VoiceAllocator::pitchBend (int value14) noexcept
{
    // Linear in the 14-bit value: 0 = -range, 8192 = 0, 16383 = +range semitones, rounded
    // to the nearest note-signal LSB (1 semitone = 0x8000). The Nord's bend curve and the
    // Nord's 1/8 glide toward the target are not modelled.
    const int64_t d = std::clamp (value14, 0, 16383) - 8192;
    const int64_t num = d * bendRange * 0x8000;
    const int64_t den = d < 0 ? 8192 : 8191;
    const int64_t q = d < 0 ? -((-num * 2 + den) / (2 * den)) : (num * 2 + den) / (2 * den);
    setBendOffset (static_cast<Word> (q));
}

void VoiceAllocator::noteOn (int key) noexcept
{
    key = std::clamp (key, 0, 127);
    // A free voice: the one that became free first.
    int best = -1;
    for (int i = 0; i < voiceCount; ++i)
    {
        const Slot& v = voices[static_cast<std::size_t> (i)];
        if (v.gate)
            continue;
        if (best < 0 || v.offStamp < voices[static_cast<std::size_t> (best)].offStamp)
            best = i;
    }
    if (best >= 0)
        startVoice (best, key);
    else
    {
        // All held: the oldest note-on, or the second oldest when the
        // new key is above the lowest held key and the oldest voice holds it.
        int o1 = -1, o2 = -1;
        for (int i = 0; i < voiceCount; ++i)
        {
            const auto st = voices[static_cast<std::size_t> (i)].onStamp;
            if (o1 < 0 || st < voices[static_cast<std::size_t> (o1)].onStamp)
            {
                o2 = o1;
                o1 = i;
            }
            else if (o2 < 0 || st < voices[static_cast<std::size_t> (o2)].onStamp)
                o2 = i;
        }
        int v = o1;
        if (o2 >= 0 && key > lowKey && voices[static_cast<std::size_t> (o1)].key == lowKey)
            v = o2;
        retriggerVoice (v, key);
    }
    lowKey = std::min (lowKey, key);
    if (common != nullptr)
        common->noteOn (key); // the poly area first, then the common area
}

void VoiceAllocator::noteOff (int key) noexcept
{
    key = std::clamp (key, 0, 127);
    // The note-off handler: the common area's release, then the poly area's,
    // both with the one pedal flag of the slot.
    if (common != nullptr)
        common->releaseKey (key, pedalDown);
    releaseKey (key, pedalDown);
}

void VoiceAllocator::releaseKey (int key, bool pedal) noexcept
{
    // The newest held voice with this key (the walk starts at the newest).
    int v = -1;
    for (int i = 0; i < voiceCount; ++i)
    {
        const Slot& s = voices[static_cast<std::size_t> (i)];
        if (s.gate && ! s.pedalHeld && s.key == key && (v < 0 || s.onStamp > voices[static_cast<std::size_t> (v)].onStamp))
            v = i;
    }
    if (v < 0)
        return;
    if (pedal)
    {
        voices[static_cast<std::size_t> (v)].pedalHeld = true; // the gate stays high
        return;
    }
    releaseVoice (v);
    if (key == lowKey)
    {
        lowKey = 127;
        for (int i = 0; i < voiceCount; ++i)
            if (voices[static_cast<std::size_t> (i)].gate)
                lowKey = std::min (lowKey, voices[static_cast<std::size_t> (i)].key);
    }
}

int VoiceAllocator::newestHeld (uint64_t below) const noexcept
{
    int v = -1;
    for (int i = 0; i < voiceCount; ++i)
    {
        const Slot& s = voices[static_cast<std::size_t> (i)];
        if (s.gate && s.onStamp < below && (v < 0 || s.onStamp > voices[static_cast<std::size_t> (v)].onStamp))
            v = i;
    }
    return v;
}

void VoiceAllocator::sustain (bool down) noexcept
{
    if (down)
    {
        pedalDown = true;
        return;
    }
    pedalDown = false;
    // Poly area, then common area: the held voices from the newest
    // back; each pedal-held one goes through the note-off handler (both areas). A note-off
    // only frees voices and note-on stamps do not change, so walking by decreasing onStamp
    // is the Nord's walk.
    for (VoiceAllocator* a : { this, common })
    {
        if (a == nullptr)
            continue;
        for (int v = a->newestHeld (UINT64_MAX); v >= 0; v = a->newestHeld (a->voices[static_cast<std::size_t> (v)].onStamp))
        {
            Slot& s = a->voices[static_cast<std::size_t> (v)];
            if (s.gate && s.pedalHeld)
            {
                s.pedalHeld = false;
                noteOff (s.key);
            }
        }
    }
}

void VoiceAllocator::allNotesOff() noexcept
{
    pedalDown = false;
    for (VoiceAllocator* a : { this, common })
    {
        if (a == nullptr)
            continue;
        for (int v = a->newestHeld (UINT64_MAX); v >= 0; v = a->newestHeld (a->voices[static_cast<std::size_t> (v)].onStamp))
        {
            Slot& s = a->voices[static_cast<std::size_t> (v)];
            if (s.gate)
            {
                s.pedalHeld = false;
                noteOff (s.key);
            }
        }
        for (int i = a->voiceCount; i < maxVoices; ++i)
            a->voices[static_cast<std::size_t> (i)].gate = a->voices[static_cast<std::size_t> (i)].forceLowTick = false;
    }
}
} // namespace syd
