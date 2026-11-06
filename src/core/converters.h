// Models of the Micro Modular's converters around the 96 kHz island ("hardware
// character", blocks B1 and O12), tested against tests/vectors/converters
// (tests/converter_tests.cpp).
//
//   AdcModel (B1, one input channel), host rate R:
//     DC block (5 Hz, PLACEHOLDER) -> [2x upsampler when R < 88.2 kHz] -> hard clip at +-1
//     -> linear-phase resampler to 48 kHz with the AD1877 mask (pass 21.6 kHz, stop 26.4 kHz)
//     -> flat noise (switchable) -> saturate and round to 16 bits -> repeat each word twice
//   DacModel (O12, one output channel), at 96 kHz:
//     master volume (level table, truncation to the 24-bit word; the word per sample from
//     MasterVolumeRamp, shared by both channels) -> last 18 bits = DAC code
//     -> ZOH droop FIR (switchable; off = the same delay) -> AC coupling (5 Hz, PLACEHOLDER)
//
// The input drive is the plugin's INPUT gain, applied before AdcModel. The DAC's island ->
// host resampler is a RateConverter prepared with outIslandDelay = DacModel::droopDelay.
//
// prepare() allocates. reset(), the setters and process() do not allocate, lock or do I/O.
#pragma once

#include "core/dsp24.h"
#include "core/resampler.h"

#include <cstdint>
#include <vector>

namespace syd
{
// First-order high-pass, bilinear transform of s / (s + wc) with prewarping:
// y = b0 (x - x1) + c y1, float64.
struct OnePoleHighpass
{
    double b0 = 1.0, c = 0.0, x1 = 0.0, y1 = 0.0;
    void design (double fcHz, double fsHz) noexcept;
    void reset() noexcept { x1 = y1 = 0.0; }
    double process (double x) noexcept
    {
        y1 = b0 * (x - x1) + c * y1;
        x1 = x;
        return y1;
    }
};

class AdcModel
{
public:
    using Word = dsp24::Word;
    static constexpr int islandRate = 96000;
    static constexpr int adcRate = 48000;
    static constexpr double maskPassHz = 21600.0;  // AD1877 datasheet: passband 0.45 Fs at 48 kHz
    static constexpr double maskStopHz = 26400.0;  // stopband from 0.55 Fs, >= 90 dB
    static constexpr double stopbandDb = RateConverter::stopbandDb; // Kaiser design target
    static constexpr int clipRateMin = 88200;      // clip at the host rate from here, else at 2x
    static constexpr double dcBlockHz = 5.0;       // PLACEHOLDER: board values UNKNOWN
    static constexpr double dynamicRangeDb = 92.0; // AD1877 typ, 20 Hz..20 kHz, AES17 dBFS

    struct Design
    {
        int hostRate = 0;
        bool up2 = false;           // 2x upsampler before the clip
        int clipRate = 0;           // rate of the clip stage
        double up2PassHz = 0, up2StopHz = 0;
        int up2Delay = 0;           // host samples
        int maskUp = 1, maskDown = 1; // clip rate -> 48 kHz
        double maskPassHz = 0, maskStopHz = 0;
        int maskCentreTimes2 = 0;   // half prototype samples (odd: even tap count)
        int maskDelay = 0;          // host samples, sample repeat included
        double residualSeconds = 0; // delay not covered by the whole host samples (< 40 ns)
        int delay() const noexcept { return up2Delay + maskDelay; }
    };

    // Returns false if the rate is not supported (as RateConverter::prepare).
    bool prepare (double hostSampleRate, int maxBlockSize);
    const Design& design() const noexcept { return d; }
    // Converter delay in host samples (the 2x upsampler, the mask and the sample repeat).
    int latencySamples() const noexcept { return d.delay(); }

    // State at island sample 0; the noise stream of (seed, channel) starts again.
    void reset (uint32_t seed, int channel) noexcept;
    void setNoise (bool on) noexcept { noiseOn = on; }

    // Upper bound of island samples for numHost host samples (numHost <= maxBlockSize).
    int maxIslandSamples (int numHost) const noexcept;

    // numHost <= maxBlockSize host samples in (NaN reads as 0), island words out (each
    // 48 kHz word twice); returns their count. Island sample 2j, 2j+1 is ready once the host
    // sample of the newest input of ADC sample j has arrived, as for RateConverter::toIsland.
    int process (const double* host, int numHost, Word* island) noexcept;

    // Clip-stage samples beyond +-1 and ADC words that saturated, since the last call.
    int64_t takeClips() noexcept
    {
        const auto c = clips;
        clips = 0;
        return c;
    }

    // The 48 kHz values of the last process() call before noise and rounding (tests).
    const double* adcValues() const noexcept { return adc.data(); }
    int adcCount() const noexcept { return lastAdc; }

    // Noise: rms (fraction of full scale) of the flat noise added before the rounding, so
    // that noise plus quantisation in 20 Hz..20 kHz is dynamicRangeDb below a full-scale
    // sine; and the factor applied to the centred sum of four uniform 32-bit numbers.
    static double noiseSigma() noexcept;
    static double noiseScale() noexcept;
    // Start of the splitmix64 noise stream of a channel.
    static uint64_t noiseStreamStart (uint32_t seed, int channel) noexcept
    {
        return (static_cast<uint64_t> (seed) << 8) | static_cast<uint64_t> (channel & 0xff);
    }

private:
    Design d;
    bool prepared = false;
    int maxBlock = 0;
    OnePoleHighpass dc;
    PolyphaseResampler up2, mask;
    std::vector<double> work, clipped, adc;
    int lastAdc = 0;
    bool noiseOn = true;
    double noiseK = 0.0;
    uint64_t noiseState = 0;
    int64_t clips = 0;
};

// The ramp of the master volume word. A volume change only sets the target. A patch load
// sets the current word to 0 (the output is muted at once). Each ramp pass of slot 0 then
// does, when cur != target,
//     cur -= asr(cur - target, 5); if -255 < cur - target < 255: cur = target
// and writes cur. The passes run on the parameter ramp's fixed schedule (ParamRamp):
// pass k at island sample ceil(375 k / 16), counted from sample 0 after a patch load.
// So the output fades in over about 47 ms (volume 127) after every patch load.
class MasterVolumeRamp
{
public:
    using Word = dsp24::Word;
    static constexpr int shift = 5;   // arithmetic shift right by 5
    static constexpr int snap = 255;  // snap window
    static constexpr int64_t passNum = 375, passDen = 16; // as ParamRamp

    // Patch load: word 0, the next pass at island sample 0. Keeps the target.
    void reset() noexcept
    {
        cur = 0;
        k = 0;
        nextSample = 0;
        n = 0;
    }
    // New volume 0..127: the target word; the next pass starts to move toward it.
    void setVolume (int v) noexcept;
    // The word for the next island sample (runs the pass that is due at it first).
    Word next() noexcept
    {
        if (n >= nextSample)
        {
            if (cur != target)
                cur = step (cur, target);
            ++k;
            nextSample = (passNum * k + passDen - 1) / passDen;
        }
        ++n;
        return cur;
    }
    Word word() const noexcept { return cur; }
    Word targetWord() const noexcept { return target; }
    static Word step (Word cur, Word target) noexcept
    {
        int64_t c = int64_t { cur } - ((int64_t { cur } - target) >> shift);
        const int64_t r = c - target;
        if (r > -snap && r < snap)
            c = target;
        return static_cast<Word> (c);
    }

private:
    Word cur = 0, target = 0;
    int64_t k = 0, nextSample = 0, n = 0;
};

class DacModel
{
public:
    using Word = dsp24::Word;
    static constexpr int islandRate = 96000;
    static constexpr int droopTaps = 13;
    static constexpr int droopDelay = 6; // island samples, also when the droop is off
    static constexpr double acCouplingHz = 5.0; // PLACEHOLDER: output coupling UNKNOWN

    // Zero-order hold droop at 96 kHz, h[0..12]: least-squares fit of a linear-phase FIR to
    // |sinc(f / 96 kHz)| on 0..40 kHz, DC gain 1.
    static const double droopFir[droopTaps];

    void prepare();
    void reset() noexcept;
    void setMasterVolume (int v) noexcept; // 0..127, the Micro's volume knob (ADC value / 2)
    void setDroop (bool on) noexcept { droopOn = on; }

    // Bus word -> 18-bit DAC code: floor(bus * mv / 2^23) (mpy, move to a word), last 18 bits.
    static int32_t dacCode (Word bus, Word masterVolumeWord) noexcept;
    static Word masterVolumeWord (int v) noexcept;

    // Bus words in, 96 kHz values (DAC code / 2^17, droop, AC coupling) out. Without
    // masterVolume the fixed word of setMasterVolume(); with it one word per sample
    // (MasterVolumeRamp::next).
    void process (const Word* bus, int n, double* out, const Word* masterVolume = nullptr) noexcept;

private:
    Word mv = 0;
    bool droopOn = true;
    double hist[2 * droopTaps] {}; // mirrored ring of the last droopTaps values
    int pos = 0;
    OnePoleHighpass ac;
};
} // namespace syd
