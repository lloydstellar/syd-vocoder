// CPU cost per instance of the carrier-side modules: runs each one for 20 s of island
// time (96 kHz audio, 24 kHz control) with modulation on its inputs and prints the time
// per second of audio. Not a ctest test; run build/syd_carrier_bench.
#include "core/control_modules.h"
#include "core/env_follower.h"
#include "core/noise.h"
#include "core/osc_a.h"
#include "core/oscillators.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
using Word = syd::dsp24::Word;
constexpr int rate = 96000;
constexpr int seconds = 20;

// Deterministic test signals: a slow sine-like triangle and white noise, about 0.25 FS.
std::vector<Word> makeNoise (uint32_t seed)
{
    std::vector<Word> v (rate);
    for (auto& x : v)
    {
        seed = seed * 1664525u + 1013904223u;
        x = static_cast<int32_t> (seed >> 8) / 4 - 0x200000;
    }
    return v;
}

std::vector<Word> makeTri (int period)
{
    std::vector<Word> v (rate);
    for (int i = 0; i < rate; ++i)
    {
        const int p = i % period;
        v[static_cast<std::size_t> (i)] = static_cast<Word> ((p < period / 2 ? p : period - p) * (0x400000LL / period) - 0x100000);
    }
    return v;
}

const std::vector<Word> noiseIn = makeNoise (1), triIn = makeTri (9600);
int64_t sink = 0;

template <typename F>
void bench (const char* name, F&& perSample)
{
    double best = 1e9;
    for (int s = 0; s < seconds; ++s)
    {
        const auto t0 = std::chrono::steady_clock::now();
        int64_t acc = 0;
        for (int i = 0; i < rate; ++i)
            acc += perSample (i);
        const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        best = dt < best ? dt : best;
        sink += acc;
    }
    std::printf ("%-28s %8.3f ms per second of audio (%.3f %% of one core)\n", name, 1000 * best, 100 * best);
}
} // namespace

int main()
{
    const Word note = (60 << 15) - 0x200000;
    std::printf ("Best of %d runs of 1 s, one instance each, 96 kHz island\n", seconds);
    for (int wave = 0; wave < 4; ++wave)
    {
        syd::OscA o;
        o.reset (0x123456);
        o.setParam (syd::OscA::Param::waveform, wave);
        o.setParam (syd::OscA::Param::pma1, 64);
        o.setParam (syd::OscA::Param::pwma, 64);
        static const char* names[] = { "OscA sine", "OscA triangle", "OscA saw", "OscA pulse" };
        bench (names[wave], [&] (int i) {
            const Word m = triIn[static_cast<std::size_t> (i)];
            return o.processSample (note, m, 0, m);
        });
    }
    for (int wave = 0; wave < 4; ++wave)
    {
        syd::OscB o;
        o.reset (0x123456);
        o.setParam (syd::OscB::Param::waveform, wave);
        o.setParam (syd::OscB::Param::pma1, 64);
        o.setParam (syd::OscB::Param::fma, 30);
        static const char* names[] = { "OscB sine", "OscB triangle", "OscB saw", "OscB pulse" };
        bench (names[wave], [&] (int i) {
            if ((i & 3) == 0)
                o.controlTick (note, triIn[static_cast<std::size_t> (i)], 0, triIn[static_cast<std::size_t> (i)]);
            return o.processSample (noiseIn[static_cast<std::size_t> (i)] >> 4);
        });
    }
    {
        syd::OscC o;
        o.reset (0x123456);
        o.setParam (syd::OscC::Param::pma, 64);
        bench ("OscC", [&] (int i) { return o.processSample (note, triIn[static_cast<std::size_t> (i)]); });
    }
    {
        syd::MasterOsc m;
        bench ("MasterOsc (24 kHz)", [&] (int i) { return (i & 3) == 0 ? m.controlTick (note, triIn[static_cast<std::size_t> (i)]) : 0; });
    }
    const Word mst = 0x23456;
    {
        syd::OscSlvC o;
        o.reset (0x123456);
        o.setParam (syd::OscSlvC::Param::detune, 71);
        bench ("OscSlvC", [&] (int i) { return o.processSample (mst, noiseIn[static_cast<std::size_t> (i)] >> 6); });
    }
    {
        syd::OscSlvB o;
        o.reset (0x123456);
        o.setParam (syd::OscSlvB::Param::pwma, 64);
        bench ("OscSlvB", [&] (int i) { return o.processSample (mst, triIn[static_cast<std::size_t> (i)]); });
    }
    {
        syd::OscSlvFM o;
        o.reset (0x123456);
        o.setParam (syd::OscSlvFM::Param::fmb, 64);
        bench ("OscSlvFM", [&] (int i) { return o.processSample (mst, triIn[static_cast<std::size_t> (i)]); });
    }
    {
        syd::SpectralOsc o;
        o.reset (0x123456);
        bench ("SpectralOsc", [&] (int i) {
            if ((i & 3) == 0)
                o.controlTick (note, 0, 0, triIn[static_cast<std::size_t> (i)]);
            return o.processSample();
        });
    }
    {
        syd::OscSineBank o;
        const Word ph[6] { 1, 2, 3, 4, 5, 6 };
        o.reset (ph);
        bench ("OscSineBank", [&] (int) { return o.processSample (mst); });
    }
    {
        syd::Noise n;
        n.reset (0x123456);
        n.setColor (41);
        bench ("Noise", [&] (int) { return n.processSample(); });
    }
    {
        syd::EnvFollower e;
        e.setParams (10, 30);
        bench ("EnvFollower", [&] (int i) { return e.processSample (noiseIn[static_cast<std::size_t> (i)]); });
    }
    // Control-rate modules: one tick every 4th audio sample.
    {
        syd::LfoA l;
        l.setParam (syd::LfoA::Param::rateMod, 64);
        bench ("LfoA sine (24 kHz)", [&] (int i) { return (i & 3) == 0 ? l.tick (triIn[static_cast<std::size_t> (i)], note) : 0; });
    }
    {
        syd::LfoC l;
        bench ("LfoC sine (24 kHz)", [&] (int i) { return (i & 3) == 0 ? l.tick (triIn[static_cast<std::size_t> (i)]) : 0; });
    }
    {
        syd::LfoSlave l (syd::LfoSlave::Kind::C);
        bench ("LfoSlvC (24 kHz)", [&] (int i) { return (i & 3) == 0 ? l.tick() : 0; });
    }
    {
        syd::PortamentoA p;
        bench ("PortamentoA (24 kHz)", [&] (int i) { return (i & 3) == 0 ? p.tick (noiseIn[static_cast<std::size_t> (i)]) : 0; });
    }
    {
        syd::AdEnv e;
        bench ("AdEnv (24 kHz)", [&] (int i) { return (i & 3) == 0 ? e.tick ((i / 4800) & 1 ? 0x200000 : 0) : 0; });
    }
    {
        syd::Smooth s;
        bench ("Smooth (24 kHz)", [&] (int i) { return (i & 3) == 0 ? s.tick (noiseIn[static_cast<std::size_t> (i)]) : 0; });
    }
    std::printf ("checksum %lld\n", static_cast<long long> (sink));
    return 0;
}
