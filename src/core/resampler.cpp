#include "core/resampler.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace syd
{
namespace
{
constexpr double pi = 3.14159265358979323846;

// Modified Bessel function of the first kind, order 0 (power series).
double besselI0 (double x) noexcept
{
    double sum = 1.0, term = 1.0;
    const double q = 0.25 * x * x;
    for (int k = 1; k < 200; ++k)
    {
        term *= q / (static_cast<double> (k) * k);
        sum += term;
        if (term < 1e-17 * sum)
            break;
    }
    return sum;
}

// Dot product with four partial sums in a fixed order: deterministic, and faster than
// one serial sum because the additions do not wait for each other.
inline double dot (const double* a, const double* b, int n) noexcept
{
    double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    int k = 0;
    for (; k + 4 <= n; k += 4)
    {
        s0 += a[k] * b[k];
        s1 += a[k + 1] * b[k + 1];
        s2 += a[k + 2] * b[k + 2];
        s3 += a[k + 3] * b[k + 3];
    }
    for (; k < n; ++k)
        s0 += a[k] * b[k];
    return (s0 + s1) + (s2 + s3);
}
} // namespace

double PolyphaseResampler::kaiserBeta (double a) noexcept
{
    return a > 50.0 ? 0.1102 * (a - 8.7) : a >= 21.0 ? 0.5842 * std::pow (a - 21.0, 0.4) + 0.07886 * (a - 21.0) : 0.0;
}

double PolyphaseResampler::kaiserLength (double a, double transitionOverH) noexcept
{
    return (a - 7.95) / (2.285 * 2.0 * pi * transitionOverH) + 1.0;
}

void PolyphaseResampler::prepareHalf (int up, int down, int centreTimes2, double fcOverH, double beta)
{
    upFactor = std::max (up, 1);
    downFactor = std::max (down, 1);
    centreTimes2 = std::max (centreTimes2, 0);
    const int n = centreTimes2 + 1;
    const double centre = 0.5 * centreTimes2;
    taps = (n - 1) / upFactor + 1;

    // Prototype: windowed sinc, cutoff fcOverH, Kaiser window centred on `centre`.
    std::vector<double> h (static_cast<std::size_t> (n));
    const double i0Beta = besselI0 (beta);
    for (int k = 0; k < n; ++k)
    {
        const double t = k - centre;
        const double x = 2.0 * fcOverH * t;
        const double sinc = t == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
        const double r = centre > 0 ? t / centre : 0.0;
        const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        h[static_cast<std::size_t> (k)] = sinc * w;
    }

    coefs.assign (static_cast<std::size_t> (upFactor) * static_cast<std::size_t> (taps), 0.0);
    for (int p = 0; p < upFactor; ++p)
    {
        double* c = coefs.data() + static_cast<std::size_t> (p) * static_cast<std::size_t> (taps);
        double sum = 0.0;
        for (int j = 0; j < taps; ++j)
        {
            const int k = p + j * upFactor;
            if (k < n)
                sum += h[static_cast<std::size_t> (k)];
        }
        for (int j = 0; j < taps; ++j)
        {
            const int k = p + j * upFactor;
            // Reversed: c[taps - 1] multiplies the newest input (j = 0).
            c[taps - 1 - j] = k < n ? h[static_cast<std::size_t> (k)] / sum : 0.0;
        }
    }
    history.assign (2 * static_cast<std::size_t> (taps), 0.0);
    reset();
}

void PolyphaseResampler::reset() noexcept
{
    std::fill (history.begin(), history.end(), 0.0);
    writePos = taps - 1;
    phase = 0;
    need = 1;
}

int PolyphaseResampler::process (const double* in, int numIn, double* out) noexcept
{
    int numOut = 0;
    double* hist = history.data();
    for (int i = 0; i < numIn; ++i)
    {
        writePos = writePos + 1 == taps ? 0 : writePos + 1;
        hist[writePos] = hist[writePos + taps] = in[i];
        if (--need > 0)
            continue;
        while (need == 0)
        {
            out[numOut++] = dot (hist + writePos + 1, coefs.data() + static_cast<std::size_t> (phase) * static_cast<std::size_t> (taps), taps);
            phase += downFactor;
            need = phase / upFactor;
            phase -= static_cast<int> (need) * upFactor;
        }
    }
    return numOut;
}

bool RateConverter::prepare (double hostSampleRate, int outIslandDelay)
{
    outIslandDelay = std::max (outIslandDelay, 0);
    prepared = false;
    d = Design {};
    const long rate = std::lround (hostSampleRate);
    if (! (hostSampleRate > 0) || rate < 8000 || rate > 768000)
        return false;
    const long g = std::gcd (static_cast<long> (islandRate), rate);
    const int up = static_cast<int> (islandRate / g);
    const int down = static_cast<int> (rate / g);
    if (up > 2048 || down > 2048)
        return false;

    d.hostRate = static_cast<int> (rate);
    d.up = up;
    d.down = down;
    d.bypass = rate == islandRate;
    if (d.bypass)
        d.delayDown = outIslandDelay; // one island sample = one host sample
    else
    {
        // Passband to 20 kHz, or to 0.45 of the lower rate when that is higher (88.2 kHz:
        // 39.7 kHz); rates below 44.1 kHz get 0.45 of their rate.
        const double lower = static_cast<double> (std::min<long> (rate, islandRate));
        d.passHz = lower >= 44100.0 ? std::max (20000.0, 0.45 * lower) : 0.45 * lower;
        // Into the island: stopband from the lower Nyquist, so no image of the host signal
        // reaches the vocoder. Out of the island: stopband from (lower rate - passband),
        // so nothing aliases into the passband (only into the transition band).
        d.stopUpHz = 0.5 * lower;
        d.stopDownHz = lower - d.passHz;

        const double highRate = static_cast<double> (rate) * up;
        const double beta = PolyphaseResampler::kaiserBeta (stopbandDb);
        // One host sample is `up` samples at the prototype rate and one island sample is
        // `down`, so both delays are whole host samples and the reported latency is exact.
        // The down filter is centred outIslandDelay island samples earlier.
        auto delayFor = [&] (double stopHz, int islandShift) {
            const double n = PolyphaseResampler::kaiserLength (stopbandDb, (stopHz - d.passHz) / highRate);
            return static_cast<int> (std::ceil (((n - 1.0) + 2.0 * islandShift * down) / (2.0 * up))); // host samples
        };
        d.delayUp = delayFor (d.stopUpHz, 0);
        d.delayDown = delayFor (d.stopDownHz, outIslandDelay);
        upSampler.prepare (up, down, d.delayUp * up, 0.5 * (d.passHz + d.stopUpHz) / highRate, beta);
        downSampler.prepareHalf (down, up, 2 * (d.delayDown * up - outIslandDelay * down),
                                 0.5 * (d.passHz + d.stopDownHz) / highRate, beta);
    }
    prepared = true;
    reset();
    return true;
}

void RateConverter::reset() noexcept
{
    upSampler.reset();
    downSampler.reset();
    carryCount = 0;
}

int RateConverter::toIsland (const double* host, int numHost, double* island) noexcept
{
    if (d.bypass)
    {
        std::copy (host, host + numHost, island);
        return numHost;
    }
    return upSampler.process (host, numHost, island);
}

int RateConverter::toHost (const double* island, int numIsland, double* host) noexcept
{
    if (d.bypass)
    {
        std::copy (island, island + numIsland, host);
        return numIsland;
    }
    return downSampler.process (island, numIsland, host);
}

int RateConverter::toHostBlock (const double* island, int numIsland, double* host, int numHost) noexcept
{
    // At 96 kHz one island sample is one host sample; the carry still matters when the
    // island runs ahead (the converter model makes its 48 kHz words two at a time).
    int w = 0;
    int c = 0;
    for (; c < carryCount && w < numHost; ++c)
        host[w++] = carry[c];
    std::copy (carry + c, carry + carryCount, carry);
    carryCount -= c;
    double tmp[carrySize];
    for (int i = 0; i < numIsland; ++i)
    {
        int n = 1;
        if (d.bypass)
            tmp[0] = island[i];
        else
            n = downSampler.process (island + i, 1, tmp); // at most up/down + 1 <= 9
        for (int j = 0; j < n; ++j)
        {
            if (w < numHost)
                host[w++] = tmp[j];
            else if (carryCount < carrySize)
                carry[carryCount++] = tmp[j];
        }
    }
    const int written = w;
    for (; w < numHost; ++w) // never reached when called as documented
        host[w] = 0.0;
    return written;
}
} // namespace syd
