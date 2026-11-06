// CPU cost of the whole engine (rate conversion and island) at 44.1 kHz, block 512, for
// the init patch and every configuration of the chain vectors, with 1, 4 and 8 voices,
// all voices held. Not a ctest test: build/syd_chain_bench [seconds [case ...]].
// SYD_BENCH_MOVES=1: every block changes the Vocoder level, the output level and the
// first knob-like targets (osc 1 coarse and PW, filter frequency), so the parameter
// ramp (core/param_ramp.h) runs all the time.
// SYD_BENCH_MICRO=1: the Micro converter models (core/converters.h) instead of Off.
// SYD_BENCH_PRESETS=n: the first n presets of presets/shipped.txt (with their stored
// knobs and Morph) instead of the chain cases.
// SYD_BENCH_HASH=1: also print a hash of every output sample (both channels), to check
// that a speed change keeps the output bit for bit.
#include "core/engine.h"
#include "core/patch.h"
#include "core/preset.h"
#include "test_util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>
#include <string>
#include <vector>

#if defined(__linux__)
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace
{
// SYD_BENCH_INSTR=1 (Linux): retired user-space instructions in millions per second of audio
// instead of time; it does not depend on what else the machine runs.
struct InstrCounter
{
    int fd = -1;
    InstrCounter()
    {
#if defined(__linux__)
        perf_event_attr a {};
        a.type = PERF_TYPE_HARDWARE;
        a.size = sizeof (a);
        a.config = PERF_COUNT_HW_INSTRUCTIONS;
        a.disabled = 1;
        a.exclude_kernel = 1;
        a.exclude_hv = 1;
        fd = static_cast<int> (syscall (SYS_perf_event_open, &a, 0, -1, -1, 0));
#endif
    }
    ~InstrCounter()
    {
#if defined(__linux__)
        if (fd >= 0)
            close (fd);
#endif
    }
    void start() const
    {
#if defined(__linux__)
        if (fd >= 0)
        {
            ioctl (fd, PERF_EVENT_IOC_RESET, 0);
            ioctl (fd, PERF_EVENT_IOC_ENABLE, 0);
        }
#endif
    }
    double stop() const
    {
        long long v = 0;
#if defined(__linux__)
        if (fd >= 0)
        {
            ioctl (fd, PERF_EVENT_IOC_DISABLE, 0);
            if (read (fd, &v, sizeof (v)) != static_cast<ssize_t> (sizeof (v)))
                v = 0;
        }
#endif
        return static_cast<double> (v);
    }
};

std::vector<std::pair<std::string, syd::Patch>> readPatches()
{
    std::vector<std::pair<std::string, syd::Patch>> out;
    const auto bytes = syd::test::readFile (std::string (SYD_VECTOR_DIR) + "/chain/cases.txt");
    std::istringstream all (std::string (bytes.begin(), bytes.end()));
    std::string line;
    while (std::getline (all, line))
    {
        std::istringstream s (line);
        std::string op, a, b;
        s >> op >> a >> b;
        if (op == "case")
            out.emplace_back (a, syd::Patch {});
        else if (op == "p" && ! out.empty())
            syd::setPatchField (out.back().second, a, b);
    }
    return out;
}

std::vector<std::pair<std::string, syd::Patch>> readPresets (int count)
{
    std::vector<std::pair<std::string, syd::Patch>> out;
    const std::string dir = SYD_PRESET_DIR;
    const auto list = syd::test::readFile (dir + "/shipped.txt");
    std::istringstream all (std::string (list.begin(), list.end()));
    std::string id;
    while (static_cast<int> (out.size()) < count && std::getline (all, id))
    {
        if (id.empty() || id[0] == '#')
            continue;
        const auto bytes = syd::test::readFile (dir + "/" + id + ".json");
        syd::Preset pr;
        std::string err;
        if (! syd::parsePreset (std::string (bytes.begin(), bytes.end()), pr, err))
        {
            std::fprintf (stderr, "%s: %s\n", id.c_str(), err.c_str());
            std::exit (1);
        }
        out.emplace_back (id, syd::makePatch (pr, syd::presetControls (pr)));
    }
    return out;
}

uint64_t outputHash = 0;

double run (const syd::Patch& patch, int voices, double seconds)
{
    const int rate = 44100, block = 512;
    const int n = static_cast<int> (seconds * rate);
    std::vector<float> inL (static_cast<std::size_t> (n)), inR (static_cast<std::size_t> (n)), outL (inL), outR (inL);
    uint32_t x = 1;
    for (int i = 0; i < n; ++i)
    {
        // Voice: noise bursts with a 150 Hz buzz (sung syllables); right: a saw chord.
        x = x * 1664525u + 1013904223u;
        const double t = static_cast<double> (i) / rate;
        const double env = std::fmod (t, 0.5) < 0.35 ? 0.5 : 0.02;
        const double buzz = std::fmod (t * 150.0, 1.0) - 0.5;
        inL[static_cast<std::size_t> (i)] = static_cast<float> (env * (0.6 * buzz + 0.2 * ((x >> 8) / 16777216.0 - 0.5)));
        inR[static_cast<std::size_t> (i)] = static_cast<float> (0.2 * (std::fmod (t * 110.0, 1.0) + std::fmod (t * 165.0, 1.0) - 1.0));
    }
    syd::Engine e;
    if (std::getenv ("SYD_BENCH_MICRO") != nullptr)
    {
        syd::Engine::Hardware hw;
        hw.micro = true;
        e.setHardware (hw);
    }
    e.prepare (rate, block);
    auto p = patch;
    p.midiVoices = voices;
    // SYD_BENCH_SET="field=value;field=value": change fields first (the cost of one block:
    // the same patch with and without it).
    if (const char* set = std::getenv ("SYD_BENCH_SET"))
    {
        std::istringstream all (set);
        std::string kv;
        while (std::getline (all, kv, ';'))
            if (const auto eq = kv.find ('='); eq != std::string::npos)
                syd::setPatchField (p, kv.substr (0, eq), kv.substr (eq + 1));
    }
    e.loadPatch (p);
    for (int k = 0; k < voices; ++k)
    {
        const uint8_t on[3] = { 0x90, static_cast<uint8_t> (40 + 3 * k), 100 };
        e.handleMidi (on, 3);
    }
    const bool moves = std::getenv ("SYD_BENCH_MOVES") != nullptr;
    // SYD_BENCH_CPUTIME=1: thread CPU time instead of wall time (a busy machine).
    const bool cpuTime = std::getenv ("SYD_BENCH_CPUTIME") != nullptr;
    auto cpuNow = [] {
#if defined(CLOCK_THREAD_CPUTIME_ID)
        timespec ts {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
        return static_cast<double> (ts.tv_sec) + 1e-9 * static_cast<double> (ts.tv_nsec);
#else
        // No per-thread CPU clock (MSVC): process CPU time; the bench is single-threaded.
        return static_cast<double> (std::clock()) / CLOCKS_PER_SEC;
#endif
    };
    const bool instr = std::getenv ("SYD_BENCH_INSTR") != nullptr;
    InstrCounter counter;
    if (instr)
        counter.start();
    const double c0 = cpuNow();
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0, b = 0; i < n; i += block, ++b)
    {
        if (moves)
        {
            const int k = (b & 1) ? 30 : 0;
            p.vocLevel = std::clamp (patch.vocLevel + (k ? -k : 0), 0, 127);
            p.outLevel = std::clamp (patch.outLevel - k, 0, 127);
            p.osc1.coarse = std::clamp (patch.osc1.coarse - k / 3, 0, 127);
            p.osc1.pw = std::clamp (patch.osc1.pw + k, 0, 127);
            p.cfFreq = std::clamp (patch.cfFreq + k, 0, 127);
            e.setPatch (p);
        }
        const int m = std::min (block, n - i);
        e.process (inL.data() + i, inR.data() + i, outL.data() + i, outR.data() + i, m);
    }
    const double count = instr ? counter.stop() : 0.0;
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < n; ++i)
        for (const float v : { outL[static_cast<std::size_t> (i)], outR[static_cast<std::size_t> (i)] })
        {
            uint32_t b;
            std::memcpy (&b, &v, sizeof (b));
            h = (h ^ b) * 1099511628211ull;
        }
    outputHash = h;
    if (instr)
        return count / seconds / 1e6;
    if (cpuTime)
        return (cpuNow() - c0) / seconds * 1000.0;
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / seconds * 1000.0;
}
} // namespace

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof (argv[1]) : 5.0;
    std::vector<std::pair<std::string, syd::Patch>> patches;
    if (const char* np = std::getenv ("SYD_BENCH_PRESETS"))
        patches = readPresets (std::max (1, std::atoi (np)));
    else
    {
        patches = readPatches();
        patches.insert (patches.begin(), { "initPatch()", syd::initPatch() });
    }
    const bool hash = std::getenv ("SYD_BENCH_HASH") != nullptr;
    if (argc > 2) // only the named cases
    {
        std::vector<std::pair<std::string, syd::Patch>> some;
        for (int a = 2; a < argc; ++a)
            for (const auto& c : patches)
                if (c.first == argv[a])
                    some.push_back (c);
        patches = some;
    }
    // SYD_BENCH_VOICES=1,3,4,8,16: the voice counts (default 1, 4, 8).
    std::vector<int> counts { 1, 4, 8 };
    if (const char* v = std::getenv ("SYD_BENCH_VOICES"))
    {
        counts.clear();
        std::istringstream vs (v);
        std::string item;
        while (std::getline (vs, item, ','))
            counts.push_back (std::max (1, std::atoi (item.c_str())));
    }
    std::printf ("Engine at 44.1 kHz, block 512, all voices held; ms per second of audio (%% of one core = ms / 10)\n");
    std::printf ("%-24s", "patch");
    for (int c : counts)
        std::printf (" %6d v", c);
    std::printf ("  synthesis\n");
    for (const auto& [name, p] : patches)
    {
        std::printf ("%-24s", name.c_str());
        for (int c : counts)
        {
            double ms = 1e9;
            uint64_t first = 0;
            for (int rep = 0; rep < 2; ++rep)
            {
                ms = std::min (ms, run (p, c, seconds));
                if (rep == 0)
                    first = outputHash;
                else if (outputHash != first)
                    std::printf (" (not deterministic)");
            }
            std::printf (" %8.1f", ms);
            if (hash)
                std::printf (" %016llx", static_cast<unsigned long long> (outputHash));
        }
        std::printf ("  %s\n", p.archSynthesis == syd::pv::synthShared ? "shared" : "per voice");
        std::fflush (stdout);
    }
    return 0;
}
