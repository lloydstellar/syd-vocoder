// Tests of the converter models (blocks B1 and O12, src/core/converters.h):
//
// 1. Against the reference vectors in tests/vectors/converters: the 16-bit ADC words and the clip count of
//    AdcModel at 44.1, 48, 88.2 and 96 kHz with and without noise (0 LSB, streamed in
//    uneven blocks), the 18-bit DAC codes (0 LSB) and the float64 output of DacModel and of
//    the Micro island -> host resampler (within 1e-12), the delays and the total latency.
// 2. The target measurements: AD1877 mask passband ripple and stopband,
//    clip point, 16-bit rounding, noise level 20 Hz..20 kHz, sample repeat response,
//    output ZOH droop.
// 3. The engine with the island bypassed: latency against a measured pulse in both modes
//    (0 samples error), block-size independence and mode switching in Micro mode.
// 4. CPU cost of the converter path per host rate and mode (printed, not checked).
#include "core/converters.h"
#include "core/engine.h"
#include "test_util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr double pi = 3.14159265358979323846;
syd::test::Checker check;

std::string vec (const std::string& name) { return std::string (SYD_VECTOR_DIR) + "/converters/" + name; }

template <typename T>
std::vector<T> readArray (const std::string& path)
{
    const auto b = syd::test::readFile (path);
    std::vector<T> v (b.size() / sizeof (T));
    if (! v.empty())
        std::memcpy (v.data(), b.data(), v.size() * sizeof (T)); // little-endian host assumed
    return v;
}

double db (double g) { return 20.0 * std::log10 (std::max (g, 1e-300)); }

// Least-squares amplitude of a sine at f (with a DC term) in y[skip..].
double sineGain (const double* y, int n, double f, double fs, int skip)
{
    double s[3][3] {}, r[3] {};
    for (int i = skip; i < n; ++i)
    {
        const double t = static_cast<double> (i - skip) / fs;
        const double b[3] = { std::sin (2 * pi * f * t), std::cos (2 * pi * f * t), 1.0 };
        for (int a = 0; a < 3; ++a)
        {
            r[a] += b[a] * y[i];
            for (int c = 0; c < 3; ++c)
                s[a][c] += b[a] * b[c];
        }
    }
    // 3x3 solve (Gauss).
    for (int a = 0; a < 3; ++a)
        for (int c = a + 1; c < 3; ++c)
        {
            const double k = s[c][a] / s[a][a];
            for (int e = 0; e < 3; ++e)
                s[c][e] -= k * s[a][e];
            r[c] -= k * r[a];
        }
    double x[3];
    for (int a = 2; a >= 0; --a)
    {
        x[a] = r[a];
        for (int c = a + 1; c < 3; ++c)
            x[a] -= s[a][c] * x[c];
        x[a] /= s[a][a];
    }
    return std::hypot (x[0], x[1]);
}

// Runs an AdcModel over a whole signal in uneven blocks; returns the island words and
// (optionally) the 48 kHz values before noise and rounding.
std::vector<int32_t> runAdc (syd::AdcModel& m, const std::vector<double>& x, std::vector<double>* adc = nullptr,
                             int64_t* clips = nullptr)
{
    static const int sizes[] = { 1, 7, 512, 333, 64, 2, 1024, 129 };
    std::vector<int32_t> out;
    std::vector<int32_t> buf (static_cast<std::size_t> (m.maxIslandSamples (1024)));
    int64_t c = 0;
    for (std::size_t pos = 0, k = 0; pos < x.size(); ++k)
    {
        const int n = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (sizes[k % 8]), x.size() - pos));
        const int got = m.process (x.data() + pos, n, buf.data());
        out.insert (out.end(), buf.begin(), buf.begin() + got);
        if (adc != nullptr)
            adc->insert (adc->end(), m.adcValues(), m.adcValues() + m.adcCount());
        c += m.takeClips();
        pos += static_cast<std::size_t> (n);
    }
    if (clips != nullptr)
        *clips = c;
    return out;
}

// ---- 1. vectors ------------------------------------------------------------------------

void vectorTests()
{
    const auto text = syd::test::readFile (vec ("cases.txt"));
    check.expect (! text.empty(), "converter vectors present");
    std::istringstream all (std::string (text.begin(), text.end()));
    std::string line;
    std::vector<double> y96Main;
    int cases = 0;
    while (std::getline (all, line))
    {
        std::istringstream s (line);
        std::string kind, name;
        s >> kind;
        if (kind == "adc")
        {
            int rate, noise, channel, hostN, adcN, delay;
            uint32_t seed;
            int64_t clips;
            s >> name >> rate >> noise >> seed >> channel >> hostN >> adcN >> clips >> delay;
            const auto in = readArray<float> (vec ("adc_in_" + std::to_string (rate) + ".f32"));
            const auto want = readArray<int16_t> (vec (name + ".i16"));
            std::vector<double> x (in.begin(), in.end());
            syd::AdcModel m;
            check.expect (m.prepare (rate, 1024), "AdcModel prepares");
            m.reset (seed, channel);
            m.setNoise (noise != 0);
            int64_t gotClips = 0;
            const auto words = runAdc (m, x, nullptr, &gotClips);
            int bad = 0, maxDiff = 0;
            bool pairs = words.size() == 2 * want.size();
            for (std::size_t j = 0; j < want.size() && pairs; ++j)
            {
                const int32_t w = words[2 * j];
                pairs = pairs && words[2 * j + 1] == w && (w & 0xff) == 0;
                const int diff = std::abs ((w >> 8) - want[j]);
                maxDiff = std::max (maxDiff, diff);
                bad += diff != 0 ? 1 : 0;
            }
            std::printf ("%-18s %zu words: %d differ (max %d LSB), clips %lld (model %lld), delay %d (model %d)\n",
                         name.c_str(), want.size(), bad, maxDiff, static_cast<long long> (gotClips),
                         static_cast<long long> (clips), m.latencySamples(), delay);
            check.expect (static_cast<int> (in.size()) == hostN && static_cast<int> (want.size()) == adcN, "ADC vector sizes");
            check.expect (pairs, "ADC: each 16-bit word twice, low 8 bits zero, count = 2 x model");
            check.expect (bad == 0, "ADC words equal the reference model (0 LSB)");
            check.expect (gotClips == clips, "ADC clip count equals the reference model");
            check.expect (m.latencySamples() == delay, "ADC delay equals the reference model");
            ++cases;
        }
        else if (kind == "dac")
        {
            int mv, droop, n;
            s >> name >> mv >> droop >> n;
            const auto raw = syd::test::readFile (vec ("dac_in.i24"));
            std::vector<syd::DacModel::Word> words (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
                words[static_cast<std::size_t> (i)] = syd::test::read24 (raw.data() + 3 * i);
            const auto codes = readArray<int32_t> (vec (name + ".codes"));
            const auto y96 = readArray<double> (vec (name + ".y96"));
            syd::DacModel d;
            d.prepare();
            d.setMasterVolume (mv);
            d.setDroop (droop != 0);
            std::vector<double> y (static_cast<std::size_t> (n));
            for (int pos = 0; pos < n; pos += 500)
                d.process (words.data() + pos, std::min (500, n - pos), y.data() + pos);
            int badCodes = 0;
            double maxErr = 0;
            const auto mvw = syd::DacModel::masterVolumeWord (mv);
            for (int i = 0; i < n; ++i)
            {
                badCodes += syd::DacModel::dacCode (words[static_cast<std::size_t> (i)], mvw) != codes[static_cast<std::size_t> (i)] ? 1 : 0;
                maxErr = std::max (maxErr, std::abs (y[static_cast<std::size_t> (i)] - y96[static_cast<std::size_t> (i)]));
            }
            std::printf ("%-18s %d samples: %d codes differ, max |output - model| %.3g\n", name.c_str(), n, badCodes, maxErr);
            check.expect (static_cast<int> (codes.size()) == n && static_cast<int> (y96.size()) == n, "DAC vector sizes");
            check.expect (badCodes == 0, "DAC codes equal the reference model (0 LSB)");
            check.expect (maxErr <= 1e-12, "DAC output equals the reference model (1e-12)");
            if (name == "dac_mv127_droop")
                y96Main = y;
            ++cases;
        }
        else if (kind == "ramp")
        {
            int mv0, n, ne;
            s >> name >> mv0 >> n >> ne;
            std::vector<std::pair<int, int>> ev (static_cast<std::size_t> (ne));
            for (auto& e : ev)
                s >> e.first >> e.second;
            const auto raw = syd::test::readFile (vec ("dac_in.i24"));
            std::vector<syd::DacModel::Word> words (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
                words[static_cast<std::size_t> (i)] = syd::test::read24 (raw.data() + 3 * i);
            const auto wantW = readArray<int32_t> (vec (name + ".mvw"));
            const auto wantC = readArray<int32_t> (vec (name + ".codes"));
            syd::MasterVolumeRamp r;
            r.setVolume (mv0);
            r.reset();
            std::vector<syd::DacModel::Word> mvw (static_cast<std::size_t> (n));
            for (int i = 0; i < n; ++i)
            {
                for (const auto& e : ev)
                    if (e.first == i)
                    {
                        if (e.second < 0)
                            r.reset();
                        else
                            r.setVolume (e.second);
                    }
                mvw[static_cast<std::size_t> (i)] = r.next();
            }
            // The DAC with one volume word per sample, in uneven blocks.
            syd::DacModel d;
            d.prepare();
            d.setMasterVolume (0); // must not be used when words are given
            std::vector<double> y (static_cast<std::size_t> (n));
            for (int pos = 0; pos < n; pos += 333)
                d.process (words.data() + pos, std::min (333, n - pos), y.data() + pos, mvw.data() + pos);
            int badW = 0, badC = 0, badY = 0;
            for (int i = 0; i < n; ++i)
            {
                const auto k = static_cast<std::size_t> (i);
                badW += mvw[k] != wantW[k] ? 1 : 0;
                badC += syd::DacModel::dacCode (words[k], mvw[k]) != wantC[k] ? 1 : 0;
            }
            // DacModel output with the words = the codes / 2^17 through the same droop as
            // a fixed-volume run whose codes are equal: compare against a second model fed
            // code by code (the droop and AC coupling are linear in the codes).
            {
                syd::DacModel ref;
                ref.prepare();
                std::vector<double> yr (static_cast<std::size_t> (n));
                for (int i = 0; i < n; ++i)
                {
                    const auto k = static_cast<std::size_t> (i);
                    ref.process (&words[k], 1, &yr[k], &mvw[k]);
                }
                for (int i = 0; i < n; ++i)
                    badY += y[static_cast<std::size_t> (i)] != yr[static_cast<std::size_t> (i)] ? 1 : 0;
            }
            std::printf ("%-18s %d samples: %d volume words differ, %d codes differ, %d block-split outputs differ\n",
                         name.c_str(), n, badW, badC, badY);
            check.expect (static_cast<int> (wantW.size()) == n && static_cast<int> (wantC.size()) == n, "ramp vector sizes");
            check.expect (badW == 0, "master volume ramp words equal the reference model (0 LSB)");
            check.expect (badC == 0, "DAC codes with the ramp equal the reference model (0 LSB)");
            check.expect (badY == 0, "DAC output with per-sample volume words does not depend on the block size");
            if (name == "ramp_a")
            {
                // The engine: a patch load (prepare, loadPatch) starts the ramp at word 0 and
                // the engine steps it once per island sample, from the volume of setHardware.
                syd::Engine e;
                syd::Engine::Hardware h;
                h.micro = true;
                h.masterVolume = mv0;
                e.setHardware (h);
                check.expect (e.prepare (96000, 512), "engine prepares at 96 kHz");
                std::vector<float> zl (700, 0.0f), zr (700, 0.0f), ol (700), orr (700);
                int bad = 0;
                for (int round = 0; round < 2; ++round)
                {
                    if (round == 1)
                        e.loadPatch (e.chain().patch());
                    for (int blk = 0; blk < 2; ++blk)
                    {
                        e.process (zl.data(), zr.data(), ol.data(), orr.data(), 700);
                        const auto k = static_cast<std::size_t> (e.islandSamples() - 1);
                        bad += e.masterVolume().word() != wantW[k] ? 1 : 0;
                    }
                }
                check.expect (bad == 0, "engine: the master volume ramp restarts at every patch load (0 LSB)");
            }
            ++cases;
        }
        else if (kind == "down")
        {
            std::string dacCase;
            int rate, n, delay;
            s >> name >> dacCase >> rate >> n >> delay;
            const auto want = readArray<double> (vec (name + ".f64"));
            syd::RateConverter rc;
            check.expect (rc.prepare (rate, syd::DacModel::droopDelay), "Micro down resampler prepares");
            std::vector<double> host (y96Main.size() + 64);
            int got = 0;
            for (std::size_t pos = 0; pos < y96Main.size(); pos += 300)
                got += rc.toHost (y96Main.data() + pos, static_cast<int> (std::min<std::size_t> (300, y96Main.size() - pos)),
                                  host.data() + got);
            double maxErr = 0;
            for (int i = 0; i < std::min (got, n); ++i)
                maxErr = std::max (maxErr, std::abs (host[static_cast<std::size_t> (i)] - want[static_cast<std::size_t> (i)]));
            std::printf ("%-18s %d host samples (model %d), max |output - model| %.3g, delay %d (model %d)\n", name.c_str(),
                         got, n, maxErr, rc.design().delayDown, delay);
            check.expect (got == n && static_cast<int> (want.size()) == n, "down: same sample count as the model");
            check.expect (maxErr <= 1e-12, "down: output equals the reference model (1e-12)");
            check.expect (rc.design().delayDown == delay, "down: delay equals the reference model");
            ++cases;
        }
        else if (kind == "latency")
        {
            int rate, off, micro;
            s >> rate >> off >> micro;
            syd::Engine e;
            check.expect (e.prepare (rate, 512), "engine prepares");
            std::printf ("latency %6d Hz: Off %d (model %d), Micro %d (model %d)\n", rate, e.latencySamples (false), off,
                         e.latencySamples (true), micro);
            check.expect (e.latencySamples (false) == off && e.latencySamples (true) == micro, "latency equals the model");
        }
    }
    check.expect (cases == 17, "17 vector cases");
}

// ---- 2. measurements -------------------------------------------------------------------

std::vector<double> sine (int rate, double f, double amp, double seconds)
{
    std::vector<double> x (static_cast<std::size_t> (seconds * rate));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = amp * std::sin (2 * pi * f * static_cast<double> (i) / rate);
    return x;
}

// The DC block's own response at f (divided out of the mask measurement).
double dcBlockGain (double f, int rate)
{
    syd::OnePoleHighpass h;
    h.design (syd::AdcModel::dcBlockHz, rate);
    const std::complex<double> z = std::polar (1.0, -2 * pi * f / rate);
    return std::abs (h.b0 * (1.0 - z) / (1.0 - h.c * z));
}

void maskTests()
{
    for (int rate : { 44100, 48000, 88200, 96000 })
    {
        syd::AdcModel m;
        m.prepare (rate, 1024);
        const double top = std::min (syd::AdcModel::maskPassHz, m.design().maskPassHz);
        double lo = 1e9, hi = -1e9;
        for (int k = 0; k < 40; ++k)
        {
            const double f = 100.0 * std::pow (top / 100.0, k / 39.0);
            m.reset (1, 0);
            m.setNoise (false);
            std::vector<double> adc;
            runAdc (m, sine (rate, f, 0.5, 0.5), &adc);
            const double g = db (sineGain (adc.data(), static_cast<int> (adc.size()), f, 48000, 12000) / 0.5 / dcBlockGain (f, rate));
            lo = std::min (lo, g);
            hi = std::max (hi, g);
        }
        double worst = -999;
        if (rate / 2 > syd::AdcModel::maskStopHz)
            for (int k = 0; k < 30; ++k)
            {
                const double f = syd::AdcModel::maskStopHz + (rate / 2 - 100.0 - syd::AdcModel::maskStopHz) * k / 29.0;
                m.reset (1, 0);
                m.setNoise (false);
                std::vector<double> adc;
                runAdc (m, sine (rate, f, 0.5, 0.5), &adc);
                const double fa = std::abs (f - 48000.0 * std::round (f / 48000.0));
                worst = std::max (worst, db (sineGain (adc.data(), static_cast<int> (adc.size()), fa, 48000, 12000) / 0.5));
            }
        std::printf ("mask %6d Hz: passband 100..%.0f Hz %+.6f..%+.6f dB (ripple %.6f dB), stopband from 26.4 kHz %s%.1f dB\n",
                     rate, top, lo, hi, hi - lo, worst > -999 ? "" : "(above the host Nyquist) ", worst > -999 ? worst : 0.0);
        check.expect (hi - lo <= 0.006 && std::abs (lo) <= 0.006 && std::abs (hi) <= 0.006, "mask passband ripple <= 0.006 dB");
        check.expect (worst <= -90.0, "mask stopband >= 90 dB");
    }
}

void clipAndRoundingTests()
{
    for (int rate : { 44100, 96000 })
    {
        // Clip point: host 0 dBFS = ADC full scale (drive 0 dB).
        for (double level : { -0.1, 0.1, 6.0 })
        {
            syd::AdcModel m;
            m.prepare (rate, 1024);
            m.reset (1, 0);
            m.setNoise (false);
            int64_t clips = 0;
            std::vector<double> adc;
            const auto words = runAdc (m, sine (rate, 997.0, std::pow (10.0, level / 20.0), 0.2), &adc, &clips);
            int32_t wmax = -0x800000, wmin = 0x7fffff;
            for (std::size_t i = 2000; i < words.size(); ++i)
            {
                wmax = std::max (wmax, words[i]);
                wmin = std::min (wmin, words[i]);
            }
            std::printf ("clip %6d Hz, sine %+.1f dBFS: %lld clips, words %d..%d\n", rate, level, static_cast<long long> (clips),
                         wmin >> 8, wmax >> 8);
            if (level < 0)
                check.expect (clips == 0 && wmax < (32767 << 8), "no clip below full scale");
            else
                check.expect (clips > 0, "clips above full scale");
            if (level > 3)
                check.expect (wmax >= (32700 << 8) && wmin <= -(32700 << 8) && wmax <= (32767 << 8), "hard clip at full scale");
        }
        // 16-bit rounding: every word is round-to-nearest of the 48 kHz value (noise off).
        syd::AdcModel m;
        m.prepare (rate, 1024);
        m.reset (1, 0);
        m.setNoise (false);
        std::vector<double> adc;
        const auto words = runAdc (m, sine (rate, 1234.5, 0.003, 0.2), &adc);
        int bad = 0;
        for (std::size_t j = 0; j < adc.size(); ++j)
            bad += (words[2 * j] >> 8) != static_cast<int32_t> (std::nearbyint (adc[j] * 32768.0)) || (words[2 * j] & 0xff) ? 1 : 0;
        check.expect (bad == 0, "16-bit words are the rounded 48 kHz values");
    }
}

void fft (std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2 * pi / static_cast<double> (len));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> v (1.0);
            for (std::size_t k = 0; k < len / 2; ++k, v *= w)
            {
                const auto u = a[i + k], t = v * a[i + k + len / 2];
                a[i + k] = u + t;
                a[i + k + len / 2] = u - t;
            }
        }
    }
}

void noiseTests()
{
    for (int rate : { 48000, 96000 })
    {
        syd::AdcModel m;
        m.prepare (rate, 1024);
        m.reset (syd::Chain::defaultSeed, 0);
        m.setNoise (true);
        const int n = 1 << 17;
        const auto words = runAdc (m, std::vector<double> (static_cast<std::size_t> ((n + 8192) * (rate / 48000.0)), 0.0));
        std::vector<std::complex<double>> a (static_cast<std::size_t> (n));
        for (int j = 0; j < n; ++j)
            a[static_cast<std::size_t> (j)] = (words[2 * static_cast<std::size_t> (j + 4096)] >> 8) / 32768.0;
        fft (a);
        double band = 0, low = 0, high = 0;
        for (int k = 1; k < n / 2; ++k)
        {
            const double f = 48000.0 * k / n, p = 2 * std::norm (a[static_cast<std::size_t> (k)]) / (double (n) * n);
            band += (f >= 20 && f <= 20000) ? p : 0;
            low += (f >= 100 && f < 6000) ? p : 0;
            high += (f >= 14000 && f < 19900) ? p : 0;
        }
        const double level = 10 * std::log10 (band) + db (std::sqrt (2.0)); // AES17: full-scale sine = 0 dBFS
        const double tilt = 10 * std::log10 ((high / 5900.0) / (low / 5900.0));
        std::printf ("noise %6d Hz: %.2f dBFS (AES17) in 20 Hz..20 kHz, 14..19.9 kHz vs 0.1..6 kHz %+.2f dB\n", rate, level, tilt);
        check.expect (std::abs (level + 92.0) <= 0.2, "ADC noise -92 dBFS (AES17) in 20 Hz..20 kHz");
        check.expect (std::abs (tilt) <= 0.3, "ADC noise flat");

        m.reset (syd::Chain::defaultSeed, 0);
        m.setNoise (false);
        const auto quiet = runAdc (m, std::vector<double> (20000, 0.0));
        check.expect (std::all_of (quiet.begin(), quiet.end(), [] (int32_t w) { return w == 0; }), "noise off: silence stays 0");
    }
}

void repeatAndDroopTests()
{
    // Sample repeat at a 96 kHz host: island gain relative to the 48 kHz words.
    for (double f : { 8500.0, 20000.0 })
    {
        syd::AdcModel m;
        m.prepare (96000, 1024);
        m.reset (1, 0);
        m.setNoise (false);
        std::vector<double> adc;
        const auto words = runAdc (m, sine (96000, f, 0.5, 0.4), &adc);
        std::vector<double> y (words.size());
        for (std::size_t i = 0; i < y.size(); ++i)
            y[i] = words[i] / 8388608.0;
        const double g = db (sineGain (y.data(), static_cast<int> (y.size()), f, 96000, 24000)
                             / sineGain (adc.data(), static_cast<int> (adc.size()), f, 48000, 12000));
        const double want = db (std::cos (pi * f / 96000.0));
        std::printf ("sample repeat %5.0f Hz: %.3f dB (|cos(pi f / 96 kHz)| %.3f dB)\n", f, g, want);
        check.expect (std::abs (g - want) <= 0.01, "sample repeat response");
    }
    check.expect (std::abs (db (std::cos (pi * 8500 / 96000.0)) + 0.34) < 0.005 && std::abs (db (std::cos (pi * 20000 / 96000.0)) + 2.0) < 0.02,
                  "sample repeat targets");
    // Output ZOH droop: DacModel with and without the droop FIR.
    for (double f : { 8500.0, 20000.0 })
    {
        const int n = 48000;
        std::vector<syd::DacModel::Word> w (static_cast<std::size_t> (n));
        for (int i = 0; i < n; ++i)
            w[static_cast<std::size_t> (i)] = static_cast<int32_t> (std::lround (0.5 * 8388608.0 * std::sin (2 * pi * f * i / 96000.0)));
        double g[2];
        for (int on = 0; on < 2; ++on)
        {
            syd::DacModel d;
            d.prepare();
            d.setMasterVolume (127);
            d.setDroop (on != 0);
            std::vector<double> y (static_cast<std::size_t> (n));
            d.process (w.data(), n, y.data());
            g[on] = sineGain (y.data(), n, f, 96000, 9600);
        }
        const double x = pi * f / 96000.0, want = db (std::sin (x) / x);
        std::printf ("ZOH droop %5.0f Hz: %.4f dB (sinc %.4f dB)\n", f, db (g[1] / g[0]), want);
        check.expect (std::abs (db (g[1] / g[0]) - want) <= 0.005, "ZOH droop within 0.005 dB of sinc");
    }
    // Master volume: full-scale bus at 127 is 0x01FEAA * 2^6 / 2^23 of DAC full scale.
    check.expect (syd::DacModel::dacCode (0x7fffff, syd::DacModel::masterVolumeWord (127)) == 130729
                      && syd::DacModel::dacCode (-0x800000, syd::DacModel::masterVolumeWord (127)) == -130730,
                  "DAC code at full scale");
}

// ---- 3. engine -------------------------------------------------------------------------

// Engine with the island bypassed (input words straight to the output), left channel.
std::vector<float> runEngine (syd::Engine& e, const std::vector<float>& in, int block)
{
    std::vector<float> out (in.size()), outR (in.size());
    uint32_t r = 5;
    for (std::size_t pos = 0; pos < in.size();)
    {
        r = r * 1664525u + 1013904223u;
        const int n = static_cast<int> (std::min<std::size_t> (block > 0 ? static_cast<std::size_t> (block) : 1 + (r >> 8) % 700,
                                                                in.size() - pos));
        e.process (in.data() + pos, in.data() + pos, out.data() + pos, outR.data() + pos, n);
        pos += static_cast<std::size_t> (n);
    }
    return out;
}

void engineTests()
{
    double worst = 0;
    for (int rate : { 44100, 48000, 88200, 96000 })
        for (int micro = 0; micro < 2; ++micro)
        {
            syd::Engine e;
            e.prepare (rate, 512);
            e.setIslandBypassForTesting (true);
            syd::Engine::Hardware hw;
            hw.micro = micro != 0;
            hw.adcNoise = false;
            e.setHardware (hw);
            const int lat = e.latencySamples();
            // Gabor pulses (3 kHz, sigma 0.4 ms) at four host positions: centroid of y^2.
            const double sigma = 0.0004 * rate;
            for (int c0 = 0; c0 < 4; ++c0)
            {
                e.reset();
                const int c = 2000 + c0;
                std::vector<float> in (static_cast<std::size_t> (c + lat + 8 * sigma + 600), 0.0f);
                for (int i = 0; i < static_cast<int> (in.size()); ++i)
                {
                    const double t = i - c;
                    in[static_cast<std::size_t> (i)] = static_cast<float> (0.5 * std::exp (-t * t / (2 * sigma * sigma))
                                                                           * std::cos (2 * pi * 3000.0 * t / rate));
                }
                const auto y = runEngine (e, in, 512);
                double s0 = 0, s1 = 0;
                for (int i = c + lat - static_cast<int> (6 * sigma); i <= c + lat + static_cast<int> (6 * sigma); ++i)
                {
                    const double v = y[static_cast<std::size_t> (i)];
                    s0 += v * v;
                    s1 += v * v * i;
                }
                const double measured = s1 / s0 - c;
                worst = std::max (worst, std::abs (measured - lat));
                if (c0 == 0)
                    std::printf ("latency %6d Hz %-5s: reported %d, measured %.4f samples\n", rate, micro ? "Micro" : "Off", lat,
                                 measured);
                check.expect (std::lround (measured) == lat, "reported latency = measured pulse delay (0 samples error)");
            }
            if (! micro) // Off: an impulse peaks exactly at the latency
            {
                e.reset();
                std::vector<float> in (static_cast<std::size_t> (lat + 400), 0.0f);
                in[100] = 0.5f;
                const auto y = runEngine (e, in, 64);
                const auto peak = std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
                check.expect (peak - y.begin() == 100 + lat, "Off: impulse peak at the latency");
            }
        }
    std::printf ("latency: worst |measured - reported| %.4f samples\n", worst);

    // Block-size independence in Micro mode (noise on, fixed seed).
    for (int rate : { 44100, 96000 })
    {
        std::vector<float> in (static_cast<std::size_t> (rate / 4));
        uint32_t x = 3;
        for (auto& v : in)
        {
            x = x * 1664525u + 1013904223u;
            v = static_cast<float> (1.4 * ((x >> 8) / 16777216.0 - 0.5));
        }
        std::vector<float> ref;
        for (int block : { 512, 1, 7, 0 })
        {
            syd::Engine e;
            e.prepare (rate, 512);
            e.setIslandBypassForTesting (true);
            syd::Engine::Hardware hw;
            hw.micro = true;
            e.setHardware (hw);
            e.reset();
            const auto y = runEngine (e, in, block);
            if (ref.empty())
                ref = y;
            else
                check.expect (y == ref, "Micro: output independent of the block size");
        }
    }

    // Mode switch: latency follows, no NaN, the converters restart.
    syd::Engine e;
    e.prepare (44100, 512);
    std::vector<float> in (4410, 0.1f);
    syd::Engine::Hardware hw;
    for (int k = 0; k < 4; ++k)
    {
        hw.micro = (k & 1) != 0;
        e.setHardware (hw);
        check.expect (e.latencySamples() == e.latencySamples (hw.micro), "latency of the current mode");
        const auto y = runEngine (e, in, 300);
        check.expect (std::all_of (y.begin(), y.end(), [] (float v) { return std::isfinite (v); }), "finite after a mode switch");
    }
}

// ---- 4. CPU ----------------------------------------------------------------------------

void cpu()
{
    std::printf ("CPU of the converter path (island bypassed, both channels), ms per second of audio:\n");
    for (int rate : { 44100, 48000, 88200, 96000 })
    {
        double ms[2];
        for (int micro = 0; micro < 2; ++micro)
        {
            syd::Engine e;
            e.prepare (rate, 512);
            e.setIslandBypassForTesting (true);
            syd::Engine::Hardware hw;
            hw.micro = micro != 0;
            e.setHardware (hw);
            std::vector<float> in (static_cast<std::size_t> (rate), 0.0f), out (in), outR (in);
            for (std::size_t i = 0; i < in.size(); ++i)
                in[i] = static_cast<float> (0.3 * std::sin (0.05 * static_cast<double> (i)));
            ms[micro] = 1e9;
            for (int rep = 0; rep < 3; ++rep)
            {
                const auto t0 = std::chrono::steady_clock::now();
                for (std::size_t pos = 0; pos < in.size(); pos += 512)
                {
                    const int n = static_cast<int> (std::min<std::size_t> (512, in.size() - pos));
                    e.process (in.data() + pos, in.data() + pos, out.data() + pos, outR.data() + pos, n);
                }
                ms[micro] = std::min (ms[micro], std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 1000.0);
            }
        }
        std::printf ("  %6d Hz: Off %.2f ms, Micro %.2f ms\n", rate, ms[0], ms[1]);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const bool cpuOnly = argc > 1 && std::string (argv[1]) == "--cpu";
    if (! cpuOnly)
    {
        vectorTests();
        maskTests();
        clipAndRoundingTests();
        noiseTests();
        repeatAndDroopTests();
        engineTests();
    }
    cpu();
    if (check.failures != 0)
    {
        std::printf ("%d check(s) FAILED\n", check.failures);
        return 1;
    }
    std::printf ("converter tests passed\n");
    return 0;
}
