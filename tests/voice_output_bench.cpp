// CPU cost of one instance of each voice/output block: processes 10 s of 96 kHz noise
// (about 0.25 FS, modulation inputs moving) and prints the time per second of audio.
// Not a ctest test; run build/syd_voice_output_bench.
#include "core/dynamics.h"
#include "core/effects.h"
#include "core/filters.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
using Word = syd::dsp24::Word;
constexpr int rate = 96000;
constexpr int seconds = 10;

std::vector<Word> noise (uint32_t seed, int shift)
{
    std::vector<Word> v (rate);
    for (auto& w : v)
    {
        seed = seed * 1664525u + 1013904223u;
        w = (static_cast<int32_t> (seed) >> shift);
    }
    return v;
}

const std::vector<Word> a = noise (1, 10), b = noise (2, 10), m = noise (3, 9);
volatile int64_t sink = 0;

// Runs fn(i) for every sample of `seconds` seconds; prints mean ms per second of audio.
template <class Fn>
void bench (const char* name, Fn fn)
{
    int64_t acc = 0;
    double best = 1e9, total = 0;
    for (int s = 0; s < seconds; ++s)
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < rate; ++i)
            acc += fn (static_cast<std::size_t> (i));
        const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        total += dt;
        best = dt < best ? dt : best;
    }
    sink = sink + acc;
    std::printf ("%-24s mean %7.3f ms, best %7.3f ms per second of audio (%.3f %% of one core)\n", name,
                 1000 * total / seconds, 1000 * best, 100 * total / seconds);
}
} // namespace

int main()
{
    using namespace syd;
    std::printf ("One instance per block, %d s of 96 kHz audio each:\n", seconds);
    {
        Compressor c;
        c.setParam (Compressor::threshold, 10);
        c.setParam (Compressor::ratio, 40);
        bench ("Compressor (stereo)", [&] (std::size_t i) { return c.processSample (a[i], b[i]).left; });
    }
    {
        Expander e;
        e.setParam (Expander::gate, 40);
        bench ("Expander (stereo)", [&] (std::size_t i) { return e.processSample (a[i], b[i]).left; });
    }
    {
        Amplifier amp;
        amp.setParam (Amplifier::gain, 100);
        bench ("Amplifier", [&] (std::size_t i) { return amp.processSample (a[i]); });
    }
    {
        FilterA f;
        bench ("FilterA", [&] (std::size_t i) { return f.processSample (a[i]); });
    }
    {
        FilterB f;
        bench ("FilterB", [&] (std::size_t i) { return f.processSample (a[i]); });
    }
    {
        FilterC f;
        f.setParam (FilterC::resonance, 100);
        bench ("FilterC", [&] (std::size_t i) { return f.processSample (a[i]).lp; });
    }
    {
        FilterD f;
        f.setParam (FilterD::freqMod, 64);
        bench ("FilterD", [&] (std::size_t i) { return f.processSample (a[i], 0, m[i]).lp; });
    }
    {
        FilterE f;
        f.setParam (FilterE::freqMod1, 64);
        bench ("FilterE (24 dB)", [&] (std::size_t i) { return f.processSample (a[i], 0, m[i]); });
    }
    {
        FilterF f;
        f.setParam (FilterF::freqMod1, 64);
        bench ("FilterF", [&] (std::size_t i) { return f.processSample (a[i], 0, m[i]); });
    }
    {
        EqMid e;
        e.setParam (EqMid::gain, 100);
        bench ("EqMid", [&] (std::size_t i) { return e.processSample (a[i]); });
    }
    {
        EqShelving e;
        e.setParam (EqShelving::gain, 30);
        bench ("EqShelving", [&] (std::size_t i) { return e.processSample (a[i]); });
    }
    {
        VocalFilter v;
        v.setParam (VocalFilter::navMod, 64);
        bench ("VocalFilter", [&] (std::size_t i) { return v.processSample (a[i], m[i]); });
    }
    {
        StereoChorus c (0x123456);
        bench ("StereoChorus", [&] (std::size_t i) { return c.processSample (a[i]).left; });
    }
    {
        Phaser p;
        p.setParam (Phaser::lfo, 1);
        bench ("Phaser", [&] (std::size_t i) { return p.processSample (a[i]); });
    }
    {
        Overdrive o;
        o.setParam (Overdrive::overdrive, 60);
        bench ("Overdrive", [&] (std::size_t i) { return o.processSample (a[i]); });
    }
    {
        Mixer3 x;
        bench ("Mixer3", [&] (std::size_t i) { return x.processSample (a[i], b[i], m[i]); });
    }
    {
        Mixer8 x;
        bench ("Mixer8", [&] (std::size_t i) {
            const Word in[8] = { a[i], b[i], m[i], a[i], b[i], m[i], a[i], b[i] };
            return x.processSample (in);
        });
    }
    {
        XFade x;
        x.setParam (XFade::mod, 64);
        bench ("XFade", [&] (std::size_t i) { return x.processSample (a[i], b[i], m[i]); });
    }
    {
        Pan p;
        p.setParam (Pan::panMod, 64);
        bench ("Pan", [&] (std::size_t i) { return p.processSample (a[i], m[i]).left; });
    }
    return 0;
}
