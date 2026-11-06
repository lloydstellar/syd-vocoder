// Host side of Syd Vocoder: host rate <-> 96 kHz island, input conversion, MIDI, and
// the island chain. Plain C++ without JUCE, used by the plugin and by the offline render
// test. See resampler.h and converters.h.
//
//   Hardware character Off (default):
//     host L, R (float) -> up resamplers (float64) -> round to 24-bit words
//       -> Chain at 96 kHz -> words / 2^23 -> down resamplers -> host L and R
//   Micro (core/converters.h):
//     host L, R -> AdcModel (DC block, clip, AD1877 mask to 48 kHz, noise, 16 bits, repeat x2)
//       -> Chain at 96 kHz -> DacModel (master volume, 18-bit code, droop, AC coupling)
//       -> down resamplers (delay lengthened by the droop filter's 6 island samples) -> host
//
// Off: at a host rate of 96 kHz both resamplers are bypassed. The island runs one sample
// at a time in a fixed order whatever the host block size: island sample m is computed
// as soon as the host input it depends on has arrived, and MIDI events act between the
// island samples that fall before and after their host sample position.
//
// prepare() allocates. reset(), handleMidi() and process() do not allocate, lock or do I/O.
#pragma once

#include "core/resampler.h"
#include "core/chain.h"
#include "core/converters.h"

#include <cstdint>
#include <vector>

namespace syd
{
class Engine
{
public:
    using Word = dsp24::Word;
    static constexpr int islandRate = 96000;

    // Converter settings (hw.*). They belong to the plugin instance, not to a
    // preset. The input drive is the plugin's INPUT gain, applied before process().
    struct Hardware
    {
        bool micro = false;      // hw.character: false = Off (ideal converters), true = Micro
        bool adcNoise = true;    // hw.adcNoise
        bool dryDroop = true;    // hw.dryDroop: DAC zero-order hold droop
        int masterVolume = 127;  // hw.masterVolume 0..127
        bool operator== (const Hardware&) const = default;
    };

    // Returns false if the host rate is not supported (then process() writes silence);
    // see RateConverter::prepare for the supported rates.
    bool prepare (double hostSampleRate, int maxBlockSize);
    bool isPrepared() const noexcept { return prepared; }

    // State after loading a patch, at island sample 0. Keeps parameters.
    void reset() noexcept;

    // Parameter changes between two process() calls (written as the Nord writes them).
    void setPatch (const Patch& p) noexcept { island.setPatch (p); }
    // Patch load: new parameters, then the state after loading (reset()).
    void loadPatch (const Patch& p) noexcept
    {
        island.setPatch (p);
        reset();
    }

    // Start value of the oscillator phase generator used by reset(). The Nord picks
    // random start phases at every patch load; the plugin sets a random seed per patch
    // load. Tests keep Chain::defaultSeed.
    void setSeed (uint32_t s) noexcept { seed = s; }
    uint32_t getSeed() const noexcept { return seed; }

    // Converter settings. A change of `micro` resets the converter states (the chain keeps
    // running) and changes latencySamples(); the others act from the next sample.
    // Real-time safe: both paths are prepared by prepare().
    void setHardware (const Hardware& h) noexcept;
    const Hardware& hardware() const noexcept { return hw; }

    // Latency in host samples of the current mode (latencySamples (hardware().micro)): the
    // resamplers, and in Micro mode the converter model's filters. The Nord's own delays
    // are not included.
    int latencySamples() const noexcept { return latencySamples (hw.micro); }
    int latencySamples (bool micro) const noexcept;
    const RateConverter::Design& design() const noexcept { return rates[0].design(); }
    const AdcModel::Design& adcDesign() const noexcept { return adcs[0].design(); }

    // Tests only: the island passes its input words straight to its output (no chain), so
    // that the converter path alone can be measured.
    void setIslandBypassForTesting (bool on) noexcept { islandBypass = on; }

    // A raw MIDI message, acting between the host samples already processed and the next.
    void handleMidi (const uint8_t* data, int size) noexcept;

    // inL: host left (the voice, Nord Input L); inR: host right (Nord Input R, the
    // external carrier or the voice's right channel). Either may be nullptr (silence)
    // and may alias outL or outR.
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept;

    // Input clips since the last call, both channels. Off: island input words at full scale
    // (0x7fffff or -0x800000). Micro: samples beyond +-1 at the ADC clip and ADC words that
    // saturated. For the clip indicator; real-time safe.
    int64_t takeInputClips() noexcept
    {
        const auto c = inputClips;
        inputClips = 0;
        return c;
    }

    // Bus words at full scale (0x7fffff or -0x800000) since the last call, both channels: the
    // chain's output saturated. A statistic for level measurements (tools/level_render.cpp);
    // it does not change the signal. Real-time safe.
    int64_t takeBusClips() noexcept
    {
        const auto c = busClips;
        busClips = 0;
        return c;
    }

    Chain& chain() noexcept { return island; }
    const MasterVolumeRamp& masterVolume() const noexcept { return volumeRamp; } // tests
    int64_t islandSamples() const noexcept { return islandCount; }

    // Input converter, "Off" mode of B1: round to the nearest 24-bit word and saturate,
    // like an ideal ADC (NaN reads as 0). Micro mode uses AdcModel instead.
    static Word convertInput (double x) noexcept;

private:
    void processChunk (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;
    void resetConverters() noexcept;

    RateConverter rates[2]; // Off: left, right, each one up and one down resampler
    AdcModel adcs[2];       // Micro: B1 per input channel
    DacModel dacs[2];       // Micro: O12 per output channel
    RateConverter microDown[2]; // Micro: island -> host, lengthened by DacModel::droopDelay (up half unused)
    Hardware hw;
    bool islandBypass = false;
    bool prepared = false;
    int maxBlock = 0;
    Chain island;
    std::vector<double> hostIn[2], islandIn[2], islandOut[2], hostOut[2];
    std::vector<Word> inWords[2], outWords[2], volumeWords;
    MasterVolumeRamp volumeRamp; // master volume word, shared by both DACs (converters.h)
    int64_t islandCount = 0;
    int64_t inputClips = 0;
    int64_t busClips = 0;
    uint32_t seed = Chain::defaultSeed;
};
} // namespace syd
