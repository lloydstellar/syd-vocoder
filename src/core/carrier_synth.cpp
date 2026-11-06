// Carrier synth. OscA and ADSR-Env are the module ports in osc_a.cpp and adsr.cpp; the
// output and PolyAreaIn arithmetic follows the Nord's poly-area bus. Voice allocation and
// pitch bend: voice_allocator.cpp.
#include "core/carrier_synth.h"

#include "core/synth_tables.h"

#include <algorithm>

namespace syd
{
CarrierSynth::CarrierSynth() noexcept
{
    setParams (Params {});
    reset (0x5eed1234u);
}

void CarrierSynth::setParams (const Params& p) noexcept
{
    prm = p;
    for (auto& v : voices)
    {
        v.osc.setParams (p.coarse, p.fine, p.kbt);
        v.adsr.setParams (p.shape, p.attack, p.decay, p.sustain, p.release, false);
    }
    voiceLevelWord = synth_tables::kOutLevel[std::clamp (p.voiceLevel, 0, 127)];
}

void CarrierSynth::setNumVoices (int n) noexcept
{
    n = std::clamp (n, 1, maxVoices);
    for (int i = n; i < maxVoices; ++i)
    {
        Voice& v = voices[static_cast<std::size_t> (i)];
        v.adsr.reset();
        v.env = 0;
    }
    alloc.setNumVoices (n);
}

uint32_t CarrierSynth::lcgNext (uint32_t x) noexcept
{
    // The Nord's random generator, repeated if 0.
    do
        x = x * 0x0BB38435u + 0x3619636Bu;
    while (x == 0);
    return x;
}

CarrierSynth::Word CarrierSynth::phaseFromLcg (uint32_t x) noexcept
{
    // Which bits of the 32-bit value become the start phase is not known; we take the
    // top 24 bits.
    return dsp24::sext24 (x >> 8);
}

void CarrierSynth::reset (uint32_t seed) noexcept
{
    uint32_t x = seed;
    for (auto& v : voices)
    {
        x = lcgNext (x);
        v.osc.reset (phaseFromLcg (x));
        v.adsr.reset();
        v.env = 0;
    }
    alloc.reset();
    busPrev = 0;
    phase = 0;
}

void CarrierSynth::controlTick() noexcept
{
    for (int i = 0; i < alloc.numVoices(); ++i)
    {
        Voice& v = voices[static_cast<std::size_t> (i)];
        v.env = v.adsr.tick (alloc.tickGate (i));
    }
}

CarrierSynth::Word CarrierSynth::processSample() noexcept
{
    using namespace dsp24;
    // PolyAreaIn reads the bus built in the previous sample; "+6 dB" = shift left by 1, saturated.
    const Word carrier = prm.plus6 ? accToWord (asl (accFromWord (busPrev), 1)) : busPrev;

    // Each voice: OscA -> ADSR VCA -> 1Output: bus = bus + out * Level, saturated per store.
    Word bus = 0;
    const Word bend = alloc.bendOffset();
    for (int i = 0; i < alloc.numVoices(); ++i)
    {
        Voice& v = voices[static_cast<std::size_t> (i)];
        const Word osc = v.osc.processSample (OscA::noteSignal (alloc.key (i), bend));
        const Word vca = Adsr::vca (osc, v.env);
        bus = accToWord (mac (accFromWord (bus), vca, voiceLevelWord));
    }
    busPrev = bus;

    if (phase == 3) // block counter 4: control code runs after this sample
        controlTick();
    phase = (phase + 1) & 3;
    return carrier;
}
} // namespace syd
