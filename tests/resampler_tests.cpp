// Tests of the host <-> 96 kHz rate conversion (syd::RateConverter): passband flatness,
// imaging and aliasing at >= 100 dB,
// exact latency, island sample counts, and identical output for any block size.
#include "core/resampler.h"
#include "test_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int islandRate = syd::RateConverter::islandRate;

// Least-squares fit of a sine of known frequency (plus DC) to x[from..to): returns the
// amplitude and the rms of what is left (everything that is not that sine).
struct Fit
{
    double amplitude = 0, phase = 0, residualRms = 0;
};

Fit fitSine (const std::vector<double>& x, double freqOverRate, std::size_t from, std::size_t to)
{
    // Normal equations for [sin, cos, 1].
    double ss = 0, cc = 0, sc = 0, s1 = 0, c1 = 0, n = 0, xs = 0, xc = 0, x1 = 0;
    for (std::size_t i = from; i < to; ++i)
    {
        const double w = 2 * pi * freqOverRate * static_cast<double> (i);
        const double s = std::sin (w), c = std::cos (w);
        ss += s * s; cc += c * c; sc += s * c; s1 += s; c1 += c; n += 1;
        xs += x[i] * s; xc += x[i] * c; x1 += x[i];
    }
    // Solve the 3x3 system by Cramer's rule.
    const double a[3][3] = { { ss, sc, s1 }, { sc, cc, c1 }, { s1, c1, n } };
    const double b[3] = { xs, xc, x1 };
    auto det3 = [] (const double m[3][3]) {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
               + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    const double d = det3 (a);
    double sol[3];
    for (int k = 0; k < 3; ++k)
    {
        double m[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                m[r][c] = c == k ? b[r] : a[r][c];
        sol[k] = det3 (m) / d;
    }
    double res = 0;
    for (std::size_t i = from; i < to; ++i)
    {
        const double w = 2 * pi * freqOverRate * static_cast<double> (i);
        const double e = x[i] - (sol[0] * std::sin (w) + sol[1] * std::cos (w) + sol[2]);
        res += e * e;
    }
    Fit f;
    f.amplitude = std::hypot (sol[0], sol[1]);
    f.phase = std::atan2 (sol[1], sol[0]);
    f.residualRms = std::sqrt (res / n);
    return f;
}

double rms (const std::vector<double>& x, std::size_t from, std::size_t to)
{
    double s = 0;
    for (std::size_t i = from; i < to; ++i)
        s += x[i] * x[i];
    return std::sqrt (s / static_cast<double> (to - from));
}

double db (double x) { return 20 * std::log10 (std::max (x, 1e-300)); }

std::vector<double> toIsland (syd::RateConverter& rc, const std::vector<double>& in)
{
    std::vector<double> out (static_cast<std::size_t> (rc.maxIslandSamples (static_cast<int> (in.size()))));
    out.resize (static_cast<std::size_t> (rc.toIsland (in.data(), static_cast<int> (in.size()), out.data())));
    return out;
}

std::vector<double> toHost (syd::RateConverter& rc, const std::vector<double>& in)
{
    std::vector<double> out (static_cast<std::size_t> (rc.maxHostSamples (static_cast<int> (in.size()))));
    out.resize (static_cast<std::size_t> (rc.toHost (in.data(), static_cast<int> (in.size()), out.data())));
    return out;
}

// Round trip in blocks with the exact-count API, as the engine uses it.
std::vector<double> roundTrip (syd::RateConverter& rc, const std::vector<double>& in)
{
    std::vector<double> island (static_cast<std::size_t> (rc.maxIslandSamples (static_cast<int> (in.size()))));
    const int k = rc.toIsland (in.data(), static_cast<int> (in.size()), island.data());
    std::vector<double> out (in.size());
    rc.toHostBlock (island.data(), k, out.data(), static_cast<int> (in.size()));
    return out;
}

std::vector<double> sine (std::size_t n, double freqOverRate, double amp)
{
    std::vector<double> x (n);
    for (std::size_t i = 0; i < n; ++i)
        x[i] = amp * std::sin (2 * pi * freqOverRate * static_cast<double> (i));
    return x;
}

struct Worst
{
    double maxRipple = 0, worstImage = -999, worstAlias = -999;
};

int testRate (int rate, Worst& w)
{
    syd::test::Checker c;
    syd::RateConverter rc;
    if (! rc.prepare (rate))
    {
        std::printf ("FAIL: rate %d not supported\n", rate);
        return 1;
    }
    const auto& d = rc.design();
    const double amp = 0.5;
    const std::size_t nHost = static_cast<std::size_t> (rate) / 4; // 0.25 s
    const std::size_t skipHost = static_cast<std::size_t> (4 * (d.delayUp + d.delayDown) + 64);

    if (d.bypass)
    {
        c.expect (rc.latencySamples() == 0, "96 kHz: no latency");
        std::vector<double> x = sine (1000, 0.1, 0.5);
        c.expect (toHost (rc, toIsland (rc, x)) == x, "96 kHz: bypass is the identity");
        std::printf ("%6d Hz  bypass, latency 0\n", rate);
        return c.failures;
    }

    // Island sample count: ceil(n up / down) after n host samples.
    {
        rc.reset();
        std::vector<double> x (nHost, 0.0);
        const auto k = toIsland (rc, x).size();
        const auto want = (nHost * static_cast<std::size_t> (d.up) + static_cast<std::size_t> (d.down) - 1) / static_cast<std::size_t> (d.down);
        c.expect (k == want, "island sample count is ceil(n up / down)");
    }

    // Passband: host -> island and island -> host, gain flat to 0.001 dB, and the residual
    // (images or aliases of the sine plus numerical noise) at least 100 dB down.
    const double lower = std::min (rate, islandRate);
    std::vector<double> freqs;
    for (double f : { 20.0, 100.0, 1000.0, 5000.0 })
        freqs.push_back (f);
    for (double f = 10000; f < d.passHz; f += 1000)
        freqs.push_back (f);
    freqs.push_back (d.passHz);
    for (double f : freqs)
    {
        rc.reset();
        const auto y = toIsland (rc, sine (nHost, f / rate, amp));
        const std::size_t skipIsland = skipHost * static_cast<std::size_t> (d.up) / static_cast<std::size_t> (d.down);
        const Fit up = fitSine (y, f / islandRate, skipIsland, y.size());
        rc.reset();
        const std::size_t nIsland = static_cast<std::size_t> (islandRate) / 4;
        const auto z = toHost (rc, sine (nIsland, f / islandRate, amp));
        const Fit dn = fitSine (z, f / rate, skipHost, z.size());
        const double rippleUp = std::abs (db (up.amplitude / amp)), rippleDn = std::abs (db (dn.amplitude / amp));
        w.maxRipple = std::max ({ w.maxRipple, rippleUp, rippleDn });
        w.worstImage = std::max (w.worstImage, db (up.residualRms / (amp / std::sqrt (2.0))));
        w.worstAlias = std::max (w.worstAlias, db (dn.residualRms / (amp / std::sqrt (2.0))));
        c.expect (rippleUp < 0.001 && rippleDn < 0.001, "passband flat to 0.001 dB");
        c.expect (db (up.residualRms / (amp / std::sqrt (2.0))) < -100, "host -> island: images and noise below -100 dB");
        c.expect (db (dn.residualRms / (amp / std::sqrt (2.0))) < -100, "island -> host: aliases and noise below -100 dB");
    }

    // Stopband of island -> host: island sines from the stopband edge to 48 kHz must not
    // come out (aliasing), at least 100 dB down.
    for (double f = d.stopDownHz; f < 0.5 * islandRate; f += (0.5 * islandRate - d.stopDownHz) / 7.0)
    {
        rc.reset();
        const std::size_t nIsland = static_cast<std::size_t> (islandRate) / 4;
        const auto z = toHost (rc, sine (nIsland, f / islandRate, amp));
        const double lvl = db (rms (z, skipHost, z.size()) / (amp / std::sqrt (2.0)));
        w.worstAlias = std::max (w.worstAlias, lvl);
        c.expect (lvl < -100, "island -> host stopband (aliasing) below -100 dB");
    }
    // Stopband of host -> island: host sines above the lower Nyquist cannot exist; at
    // rates above 96 kHz, host sines from 48 kHz up must not reach the island.
    if (rate > islandRate)
        for (double f = 0.5 * islandRate; f < 0.5 * rate; f += (0.5 * rate - 0.5 * islandRate) / 7.0)
        {
            rc.reset();
            const auto y = toIsland (rc, sine (nHost, f / rate, amp));
            const std::size_t skipIsland = skipHost * static_cast<std::size_t> (d.up) / static_cast<std::size_t> (d.down);
            const double lvl = db (rms (y, skipIsland, y.size()) / (amp / std::sqrt (2.0)));
            w.worstImage = std::max (w.worstImage, lvl);
            c.expect (lvl < -100, "host -> island stopband (aliasing) below -100 dB");
        }

    // Latency: a 100 Hz sine through both converters comes out delayed by exactly
    // latencySamples() host samples (phase of the fit; tolerance 1e-6 samples), and an
    // impulse peaks at that sample.
    {
        rc.reset();
        const double f = 100.0;
        const auto x = sine (nHost, f / rate, amp);
        const auto z = roundTrip (rc, x);
        const Fit fit = fitSine (z, f / rate, skipHost, z.size());
        double delay = -fit.phase / (2 * pi * f / rate);
        c.expect (std::abs (delay - rc.latencySamples()) < 1e-6, "sine delay equals the reported latency");

        rc.reset();
        std::vector<double> imp (4096, 0.0);
        imp[1000] = 1.0;
        const auto zi = roundTrip (rc, imp);
        const auto peak = std::max_element (zi.begin(), zi.end(), [] (double a, double b) { return std::abs (a) < std::abs (b); });
        c.expect (peak - zi.begin() == 1000 + rc.latencySamples(), "impulse peak at the reported latency");
    }

    // Block-size independence: noise in blocks of 1, 7, 64, 512, 4096 and random sizes
    // gives bit-identical output, and every block gives back as many samples as it got.
    {
        std::mt19937 rng (static_cast<unsigned> (rate));
        std::uniform_real_distribution<double> u (-0.9, 0.9);
        std::vector<double> x (static_cast<std::size_t> (rate) / 5);
        for (auto& v : x)
            v = u (rng);
        rc.reset();
        const auto ref = roundTrip (rc, x);
        for (int bs : { 1, 7, 64, 512, 4096, -1 })
        {
            rc.reset();
            std::vector<double> out;
            std::uniform_int_distribution<int> sizes (1, 3000);
            bool countsOk = true;
            for (std::size_t pos = 0; pos < x.size();)
            {
                const auto n = std::min<std::size_t> (bs > 0 ? static_cast<std::size_t> (bs) : static_cast<std::size_t> (sizes (rng)), x.size() - pos);
                std::vector<double> blk (x.begin() + static_cast<long> (pos), x.begin() + static_cast<long> (pos + n));
                std::vector<double> island (static_cast<std::size_t> (rc.maxIslandSamples (static_cast<int> (n))));
                const int k = rc.toIsland (blk.data(), static_cast<int> (n), island.data());
                std::vector<double> o (n);
                countsOk = countsOk && rc.toHostBlock (island.data(), k, o.data(), static_cast<int> (n)) == static_cast<int> (n);
                out.insert (out.end(), o.begin(), o.end());

                pos += n;
            }
            c.expect (countsOk, "toHostBlock never runs short");
            c.expect (out == ref, "output does not depend on the block size");
        }
    }

    std::printf ("%6d Hz  up/down %d/%d  pass %.0f Hz  stop %.0f / %.0f Hz  latency %d + %d = %d samples (%.3f ms)  %s\n",
                 rate, d.up, d.down, d.passHz, d.stopUpHz, d.stopDownHz, d.delayUp, d.delayDown,
                 rc.latencySamples(), 1000.0 * rc.latencySamples() / rate, c.failures == 0 ? "ok" : "FAILED");
    (void) lower;
    return c.failures;
}
} // namespace

int main()
{
    int failed = 0;
    Worst w;
    for (int rate : { 44100, 48000, 88200, 96000, 32000, 22050, 176400, 192000 })
        failed += testRate (rate, w);

    syd::RateConverter rc;
    syd::test::Checker c;
    c.expect (! rc.prepare (44099), "odd rate 44099 Hz is rejected (factors above 2048)");
    c.expect (! rc.prepare (0) && ! rc.prepare (-1) && ! rc.prepare (1e9), "invalid rates are rejected");
    failed += c.failures;

    std::printf ("worst passband deviation %.6f dB, worst image/noise %.1f dB, worst alias/noise %.1f dB; %d failed\n",
                 w.maxRipple, w.worstImage, w.worstAlias, failed);
    return failed == 0 ? 0 : 1;
}
