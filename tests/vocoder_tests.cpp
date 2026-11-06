// Checks syd::Vocoder against the reference vectors in tests/vectors/vocoder. Every
// output sample and the final envelopes must match exactly (0 LSB).
#include "core/vocoder.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifndef SYD_VECTOR_DIR
#error "SYD_VECTOR_DIR must point to tests/vectors"
#endif

namespace
{
using syd::Vocoder;
using Word = Vocoder::Word;

struct ParamSet
{
    bool hasBands = false;
    std::array<int, 16> bands {};
    int level = -1, voice = -1, monitor = -1;
};

struct Case
{
    std::string name;
    long numSamples = 0;
    std::map<long, ParamSet> events;
    std::array<Word, 16> finalEnv {};
};

std::vector<Case> readCases (const std::string& path, bool& ok)
{
    std::vector<Case> cases;
    std::ifstream in (path);
    ok = static_cast<bool> (in);
    std::string line;
    Case cur;
    while (std::getline (in, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream s (line);
        std::string op;
        s >> op;
        if (op == "case")
            s >> cur.name >> cur.numSamples;
        else if (op == "set")
        {
            long at = 0;
            s >> at;
            ParamSet& p = cur.events[at];
            std::string key;
            while (s >> key)
            {
                if (key == "bands")
                {
                    p.hasBands = true;
                    for (auto& b : p.bands)
                        s >> b;
                }
                else if (key == "level") s >> p.level;
                else if (key == "voice") s >> p.voice;
                else if (key == "monitor") s >> p.monitor;
                else
                {
                    std::printf ("FAIL: unknown key '%s' in %s\n", key.c_str(), line.c_str());
                    ok = false;
                }
            }
        }
        else if (op == "final_env")
        {
            for (auto& e : cur.finalEnv)
                s >> e;
        }
        else if (op == "end")
        {
            cases.push_back (cur);
            cur = Case {};
        }
    }
    return cases;
}

Word read24 (const unsigned char* p)
{
    const int32_t v = p[0] | (p[1] << 8) | (p[2] << 16);
    return (v & 0x800000) ? v - 0x1000000 : v;
}

void apply (Vocoder& v, const ParamSet& p)
{
    if (p.hasBands) v.setBandMap (p.bands);
    if (p.level >= 0) v.setLevel (p.level);
    if (p.voice >= 0) v.setEmphasis (p.voice != 0);
    if (p.monitor >= 0) v.setMonitor (p.monitor != 0);
}

// Returns true when every sample and the final envelopes match.
bool runCase (const Case& c, long& samplesChecked)
{
    const std::string path = std::string (SYD_VECTOR_DIR) + "/vocoder/" + c.name + ".bin";
    std::ifstream in (path, std::ios::binary);
    std::vector<unsigned char> data ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    if (! in.good() && ! in.eof())
    {
        std::printf ("FAIL %s: cannot read %s\n", c.name.c_str(), path.c_str());
        return false;
    }
    if (static_cast<long> (data.size()) != 9 * c.numSamples)
    {
        std::printf ("FAIL %s: %s has %zu bytes, expected %ld\n", c.name.c_str(), path.c_str(), data.size(), 9 * c.numSamples);
        return false;
    }

    Vocoder v;
    long mismatches = 0;
    for (long i = 0; i < c.numSamples; ++i)
    {
        if (auto e = c.events.find (i); e != c.events.end())
            apply (v, e->second);
        const unsigned char* p = data.data() + 9 * i;
        const Word mod = read24 (p), car = read24 (p + 3), want = read24 (p + 6);
        const Word got = v.processSample (mod, car);
        if (got != want && mismatches++ == 0)
            std::printf ("FAIL %s: first difference at sample %ld (block counter %d): got %d, expected %d (%+d LSB)\n",
                         c.name.c_str(), i, static_cast<int> (i % 4) + 1, got, want, got - want);
    }
    samplesChecked += c.numSamples;

    int envMismatches = 0;
    for (int k = 0; k < 16; ++k)
        if (v.envelope (k) != c.finalEnv[static_cast<std::size_t> (k)] && envMismatches++ == 0)
            std::printf ("FAIL %s: final envelope of band %d: got %d, expected %d\n",
                         c.name.c_str(), k + 1, v.envelope (k), c.finalEnv[static_cast<std::size_t> (k)]);

    std::printf ("%-32s %7ld samples  %s", c.name.c_str(), c.numSamples,
                 mismatches == 0 && envMismatches == 0 ? "ok" : "MISMATCH");
    if (mismatches)
        std::printf (" (%ld differing samples)", mismatches);
    std::printf ("  band 1 envelope at end %d\n", v.envelope (0));
    return mismatches == 0 && envMismatches == 0;
}

// Parameter handling that the vectors do not cover.
bool testParameters()
{
    bool ok = true;
    auto expect = [&ok] (bool cond, const char* what) {
        if (! cond)
        {
            std::printf ("FAIL: %s\n", what);
            ok = false;
        }
    };
    Vocoder v;
    expect (v.level() == 64 && ! v.emphasis() && ! v.monitor(), "defaults Level 64, Voice off, Monitor off");
    for (int i = 0; i < 16; ++i)
        expect (v.bandSource (i) == i + 1, "default band map is the identity");
    v.setLevel (-5);
    expect (v.level() == 0, "Level clamps at 0");
    v.setLevel (500);
    expect (v.level() == 127, "Level clamps at 127");
    v.setBandSource (3, 99);
    expect (v.bandSource (3) == 16, "band source clamps at 16");
    v.setBandSource (3, -1);
    expect (v.bandSource (3) == 0, "band source clamps at 0");
    expect (v.blockCounter() == 1, "block counter starts at 1");
    for (int i = 0; i < 3; ++i)
        v.processSample (0, 0);
    expect (v.blockCounter() == 4, "block counter after 3 samples");
    v.processSample (0, 0);
    expect (v.blockCounter() == 1, "block counter wraps after 4 samples");
    v.setMonitor (true);
    expect (v.processSample (0x7fffff + 10, 0) == 0x7fffff, "inputs saturate to 24 bits");
    v.reset();
    expect (v.blockCounter() == 1 && v.level() == 127, "reset restarts the counter and keeps parameters");
    return ok;
}
} // namespace

int main()
{
    bool ok = false;
    const auto cases = readCases (std::string (SYD_VECTOR_DIR) + "/vocoder/cases.txt", ok);
    if (! ok || cases.empty())
    {
        std::printf ("FAIL: cannot read vocoder/cases.txt\n");
        return 1;
    }
    int failed = 0;
    long samples = 0;
    for (const auto& c : cases)
        if (! runCase (c, samples))
            ++failed;
    if (! testParameters())
        ++failed;
    std::printf ("%zu cases, %ld samples, %d failed\n", cases.size(), samples, failed);
    return failed == 0 ? 0 : 1;
}
