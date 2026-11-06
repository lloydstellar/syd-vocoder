// Rational polyphase resampler in float64 with a linear-phase Kaiser-windowed sinc
// prototype. Streaming: every input sample is pushed once and every
// output is computed as soon as its newest input has arrived, so the output does not
// depend on how the input is split into blocks.
//
// Rate in A, rate out B = A * up / down (up/down reduced). The prototype runs at
// H = A * up and has 2 * centre + 1 taps; its delay is centre samples at H. Output m is
// sum_j x[i - j] h[p + j up] with m down = i up + p, 0 <= p < up. Each polyphase branch
// is normalised to a DC gain of exactly 1.
//
// prepare() allocates; reset() and process() do not.
#pragma once

#include <cstdint>
#include <vector>

namespace syd
{
class PolyphaseResampler
{
public:
    // fcOverH: cutoff (-6 dB point) as a fraction of H; beta: Kaiser window parameter.
    void prepare (int up, int down, int centre, double fcOverH, double beta)
    {
        prepareHalf (up, down, 2 * centre, fcOverH, beta);
    }
    // As prepare(), with the centre given in half prototype samples: centreTimes2 + 1 taps,
    // an even number (half-sample centre) when centreTimes2 is odd. Used by the converter
    // model (core/converters.h) to absorb the half-sample delay of the 48 kHz sample repeat.
    void prepareHalf (int up, int down, int centreTimes2, double fcOverH, double beta);

    // Clears the history; the next input is input 0 and is aligned with output 0.
    void reset() noexcept;

    // Pushes numIn inputs and writes the outputs that became ready; returns their count
    // (at most maxOutputs (numIn)).
    int process (const double* in, int numIn, double* out) noexcept;

    int maxOutputs (int numIn) const noexcept
    {
        return static_cast<int> ((static_cast<int64_t> (numIn) * upFactor) / downFactor) + 2;
    }

    int tapsPerPhase() const noexcept { return taps; }
    int up() const noexcept { return upFactor; }
    int down() const noexcept { return downFactor; }

    // Kaiser window parameter and length for a stopband attenuation of `attenuationDb`
    // and a transition band of `transitionOverH` (fraction of H): Kaiser's formulas.
    static double kaiserBeta (double attenuationDb) noexcept;
    static double kaiserLength (double attenuationDb, double transitionOverH) noexcept;

private:
    int upFactor = 1, downFactor = 1, taps = 1;
    std::vector<double> coefs;   // up * taps, per phase reversed (oldest input first)
    std::vector<double> history; // 2 * taps, mirrored ring
    int writePos = 0;            // index of the newest input (and newest + taps)
    int phase = 0;               // p of the next output
    int64_t need = 1;            // inputs to push before the next output is ready
};

// The two resamplers between the host rate and the 96 kHz island, designed for a host
// rate.
class RateConverter
{
public:
    static constexpr int islandRate = 96000;
    static constexpr double stopbandDb = 110.0; // Kaiser design target; >= 100 dB required

    struct Design
    {
        int hostRate = 0;
        bool bypass = false;   // host rate 96 kHz: no resampling
        int up = 1, down = 1;  // 96000 / hostRate = up / down, reduced
        double passHz = 0;     // passband edge, both directions
        double stopUpHz = 0;   // stopband edge host -> island (no imaging)
        double stopDownHz = 0; // stopband edge island -> host (no aliasing into the passband)
        int delayUp = 0;       // group delay host -> island, host samples
        int delayDown = 0;     // group delay island -> host, host samples
    };

    // Returns false if the rate is not supported. Supported: every integer rate from
    // 8 kHz to 768 kHz whose ratio to 96 kHz reduces to factors of at most 2048.
    // outIslandDelay: island samples by which the island -> host filter is moved earlier
    // (its delay grows by whole host samples to keep its length), so that a linear-phase
    // stage of that delay inside the island keeps the total latency whole: the converter
    // model's droop filter (core/converters.h). 0 = the plain design. At 96 kHz the delay
    // is reported as is (delayDown = outIslandDelay).
    bool prepare (double hostSampleRate, int outIslandDelay = 0);
    bool isPrepared() const noexcept { return prepared; }
    void reset() noexcept;

    const Design& design() const noexcept { return d; }
    int latencySamples() const noexcept { return d.delayUp + d.delayDown; }

    // Upper bound of island samples for numHost host samples.
    int maxIslandSamples (int numHost) const noexcept
    {
        return d.bypass ? numHost : upSampler.maxOutputs (numHost);
    }
    int maxHostSamples (int numIsland) const noexcept
    {
        return d.bypass ? numIsland : downSampler.maxOutputs (numIsland);
    }

    // Host samples in, island samples out (returns their count). Island sample m is
    // produced as soon as host sample floor(m down / up) has arrived.
    int toIsland (const double* host, int numHost, double* island) noexcept;

    // Island samples in, host samples out as they become ready (returns their count).
    // Host sample n is ready once island sample floor(n up / down) is in; that is often
    // one sample before host sample n has come in, so the count per block varies.
    int toHost (const double* island, int numIsland, double* host) noexcept;

    // As toHost(), but writes exactly numHost samples: outputs that are ready early wait
    // in a small carry buffer for the next call. Called with the island samples of the
    // same numHost host samples it never runs short.
    int toHostBlock (const double* island, int numIsland, double* host, int numHost) noexcept;

private:
    static constexpr int carrySize = 32;

    Design d;
    bool prepared = false;
    PolyphaseResampler upSampler, downSampler;
    double carry[carrySize] {};
    int carryCount = 0;
};
} // namespace syd
