#include "core/converters.h"

#include "core/synth_tables.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace syd
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr uint64_t golden = 0x9E3779B97F4A7C15ull;

inline uint64_t splitmix64 (uint64_t& state) noexcept
{
    state += golden;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
} // namespace

void OnePoleHighpass::design (double fcHz, double fsHz) noexcept
{
    const double k = std::tan (pi * fcHz / fsHz);
    b0 = 1.0 / (1.0 + k);
    c = (1.0 - k) / (1.0 + k);
    reset();
}

// ---- B1 ----------------------------------------------------------------------------------

double AdcModel::noiseSigma() noexcept
{
    const double target = std::pow (10.0, -dynamicRangeDb / 20.0) / std::sqrt (2.0); // AES17: FS sine = 0 dBFS
    const double band = (20000.0 - 20.0) / (adcRate / 2.0);                          // 20 Hz..20 kHz of 0..24 kHz
    const double lsb = std::ldexp (1.0, -15);
    return std::sqrt (target * target / band - lsb * lsb / 12.0);
}

double AdcModel::noiseScale() noexcept
{
    return noiseSigma() * std::sqrt (3.0) / 4294967296.0;
}

bool AdcModel::prepare (double hostSampleRate, int maxBlockSize)
{
    prepared = false;
    d = Design {};
    const long rate = std::lround (hostSampleRate);
    if (! (hostSampleRate > 0) || rate < 8000 || rate > 768000)
        return false;

    d.hostRate = static_cast<int> (rate);
    d.up2 = rate < clipRateMin;
    const long clip = d.up2 ? 2 * rate : rate;
    d.clipRate = static_cast<int> (clip);
    const double beta = PolyphaseResampler::kaiserBeta (stopbandDb);

    // 2x upsampler as the host resampler's up path: passband 20 kHz or 0.45 R, stopband
    // from the host Nyquist (no images reach the clip), centred on whole host samples.
    double maskPass = maskPassHz;
    if (d.up2)
    {
        const double lower = static_cast<double> (rate);
        d.up2PassHz = lower >= 44100.0 ? std::max (20000.0, 0.45 * lower) : 0.45 * lower;
        d.up2StopHz = 0.5 * lower;
        const double h2 = 2.0 * static_cast<double> (rate);
        const double n2 = PolyphaseResampler::kaiserLength (stopbandDb, (d.up2StopHz - d.up2PassHz) / h2);
        d.up2Delay = static_cast<int> (std::ceil ((n2 - 1.0) / (2.0 * 2)));
        up2.prepareHalf (2, 1, 2 * d.up2Delay * 2, 0.5 * (d.up2PassHz + d.up2StopHz) / h2, beta);
        maskPass = std::min (maskPassHz, d.up2PassHz);
    }

    // AD1877 mask, clip rate -> 48 kHz. The stopband never starts below the lowest image of
    // the host band at the clip rate (only matters below 17.6 kHz host rate).
    d.maskPassHz = maskPass;
    d.maskStopHz = std::min (maskStopHz, static_cast<double> (clip) - 0.5 * static_cast<double> (rate));
    const long g = std::gcd (static_cast<long> (adcRate), clip);
    d.maskUp = static_cast<int> (adcRate / g);
    d.maskDown = static_cast<int> (clip / g);
    if (d.maskUp > 2048 || d.maskDown > 2048)
        return false;
    const int64_t hm = static_cast<int64_t> (clip) * d.maskUp;   // prototype rate
    const int64_t hs = hm / rate;                                // prototype samples per host sample
    const int64_t z2 = (hm + islandRate / 2) / islandRate;       // repeat delay 1/192000 s, half prototype samples
    const double nm = PolyphaseResampler::kaiserLength (stopbandDb, (d.maskStopHz - d.maskPassHz) / static_cast<double> (hm));
    d.maskDelay = static_cast<int> (std::ceil (((nm - 1.0) + static_cast<double> (z2)) / (2.0 * static_cast<double> (hs))));
    d.maskCentreTimes2 = static_cast<int> (2 * d.maskDelay * hs - z2);
    d.residualSeconds = 1.0 / (2 * islandRate) - static_cast<double> (z2) / (2.0 * static_cast<double> (hm));
    mask.prepareHalf (d.maskUp, d.maskDown, d.maskCentreTimes2,
                      0.5 * (d.maskPassHz + d.maskStopHz) / static_cast<double> (hm), beta);

    dc.design (dcBlockHz, static_cast<double> (rate));
    noiseK = noiseScale();

    maxBlock = std::max (maxBlockSize, 1);
    work.assign (static_cast<std::size_t> (maxBlock), 0.0);
    const int clipMax = d.up2 ? up2.maxOutputs (maxBlock) : maxBlock;
    clipped.assign (static_cast<std::size_t> (clipMax), 0.0);
    adc.assign (static_cast<std::size_t> (mask.maxOutputs (clipMax)), 0.0);
    prepared = true;
    reset (0, 0);
    return true;
}

int AdcModel::maxIslandSamples (int numHost) const noexcept
{
    return 2 * mask.maxOutputs (d.up2 ? up2.maxOutputs (numHost) : numHost);
}

void AdcModel::reset (uint32_t seed, int channel) noexcept
{
    dc.reset();
    up2.reset();
    mask.reset();
    noiseState = noiseStreamStart (seed, channel);
    clips = 0;
    lastAdc = 0;
}

int AdcModel::process (const double* host, int numHost, Word* island) noexcept
{
    if (! prepared)
        return 0;
    numHost = std::min (numHost, maxBlock);
    for (int i = 0; i < numHost; ++i)
    {
        const double x = host[i];
        work[static_cast<std::size_t> (i)] = dc.process (std::isnan (x) ? 0.0 : x);
    }
    double* src = work.data();
    int k = numHost;
    if (d.up2)
    {
        k = up2.process (work.data(), numHost, clipped.data());
        src = clipped.data();
    }
    for (int i = 0; i < k; ++i)
    {
        const double v = src[i];
        clips += (v > 1.0 || v < -1.0) ? 1 : 0;
        src[i] = std::clamp (v, -1.0, 1.0);
    }
    const int m = mask.process (src, k, adc.data());
    lastAdc = m;

    constexpr double hi = 32767.0 / 32768.0;
    for (int j = 0; j < m; ++j)
    {
        // Four draws per ADC sample, also with the noise off: the noise is a function of the
        // ADC sample index since reset(), so the test vectors stay reproducible.
        int64_t s4 = 0;
        for (int t = 0; t < 4; ++t)
            s4 += static_cast<int64_t> (splitmix64 (noiseState) >> 32);
        double s = adc[static_cast<std::size_t> (j)];
        if (noiseOn)
            s = s + static_cast<double> (s4 - (int64_t { 1 } << 33)) * noiseK;
        clips += (s > hi || s < -1.0) ? 1 : 0;
        const auto v = static_cast<Word> (std::nearbyint (std::clamp (s, -1.0, hi) * 32768.0));
        island[2 * j] = island[2 * j + 1] = v * 256;
    }
    return 2 * m;
}

// ---- O12 ---------------------------------------------------------------------------------

// Droop filter, centre tap h[6] first.
const double DacModel::droopFir[droopTaps] = {
    -0.000225487375, 0.000746671467, -0.001929044377, 0.004910224282, -0.014146055339, 0.072944010045,
    0.875399362594,
    0.072944010045, -0.014146055339, 0.004910224282, -0.001929044377, 0.000746671467, -0.000225487375,
};

void DacModel::prepare()
{
    ac.design (acCouplingHz, static_cast<double> (islandRate));
    reset();
}

void DacModel::reset() noexcept
{
    std::fill (std::begin (hist), std::end (hist), 0.0);
    pos = 0;
    ac.reset();
}

DacModel::Word DacModel::masterVolumeWord (int v) noexcept
{
    return synth_tables::kMasterVolume[std::clamp (v, 0, 127)];
}

void DacModel::setMasterVolume (int v) noexcept
{
    mv = masterVolumeWord (v);
}

void MasterVolumeRamp::setVolume (int v) noexcept
{
    target = DacModel::masterVolumeWord (v);
}

int32_t DacModel::dacCode (Word bus, Word masterVolumeWord) noexcept
{
    // out = master volume word * bus, moved to the ESSI word (truncation).
    const Word w = dsp24::accToWord (dsp24::mpy (bus, masterVolumeWord));
    const int32_t c = w & 0x3ffff; // the AD1865 latches the last 18 bits
    return c >= 0x20000 ? c - 0x40000 : c;
}

void DacModel::process (const Word* bus, int n, double* out, const Word* masterVolume) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const Word w = masterVolume != nullptr ? masterVolume[i] : mv;
        const double v = static_cast<double> (dacCode (bus[i], w)) / 131072.0;
        pos = pos + 1 == droopTaps ? 0 : pos + 1;
        hist[pos] = hist[pos + droopTaps] = v;
        const double* x = hist + pos + droopTaps; // x[-k] = sample n - k
        double y;
        if (droopOn)
        {
            double acc = 0.0;
            for (int k = 0; k < droopTaps; ++k)
                acc += droopFir[k] * x[-k];
            y = acc;
        }
        else
            y = x[-droopDelay];
        out[i] = ac.process (y);
    }
}
} // namespace syd
