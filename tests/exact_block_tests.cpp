// Bit-exact tests of the modules added for the exact presets: RingMod (type 117),
// ModEnv (Mod-Env, type 23), DrumSynth (type 58) and, for the P2 blocks, WaveWrap
// (type 74), against the reference vectors in tests/vectors/exact. Every output word of
// every row must be equal (0 LSB).
#include "core/adsr.h"
#include "core/drum_synth.h"
#include "core/effects.h"
#include "test_util.h"

#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using syd::test::read24;
using syd::test::readFile;

namespace
{
struct Case
{
    std::string name, module;
    long rows = 0;
    std::vector<std::string> ins, outs;
    std::vector<std::pair<std::string, int>> params;
    std::multimap<long, std::pair<std::string, int>> sets;
};

std::vector<Case> readCases (const std::string& path)
{
    std::vector<Case> cases;
    const auto bytes = readFile (path);
    std::istringstream all (std::string (bytes.begin(), bytes.end()));
    std::string line;
    while (std::getline (all, line))
    {
        std::istringstream s (line);
        std::string op;
        s >> op;
        if (op == "case")
        {
            Case c;
            s >> c.name >> c.module >> c.rows;
            cases.push_back (c);
        }
        else if (cases.empty())
            continue;
        else if (op == "in" || op == "out")
        {
            std::string w;
            while (s >> w)
                (op == "in" ? cases.back().ins : cases.back().outs).push_back (w);
        }
        else if (op == "p")
        {
            std::string k;
            int v = 0;
            s >> k >> v;
            cases.back().params.emplace_back (k, v);
        }
        else if (op == "set")
        {
            long row = 0;
            std::string k;
            int v = 0;
            s >> row >> k >> v;
            cases.back().sets.emplace (row, std::make_pair (k, v));
        }
    }
    return cases;
}

const char* const drumNames[syd::DrumSynth::numParams] = { "Osc1Pitch", "Osc2Dtune", "Osc1Decay", "Osc2Decay",
                                                         "Osc1Level", "Osc2Level", "FiltFreq", "FiltRes",
                                                         "FiltSwp", "FiltDcy", "FiltType", "BendAmt",
                                                         "BendDecay", "Click", "Noise", "Mute" };

// One module behind a common interface: set a parameter by its vector name, run a row.
struct Runner
{
    std::string module;
    syd::RingMod ring;
    syd::WaveWrap wrap;
    syd::ModEnv env;
    syd::DrumSynth drum;
    int envA = 0, envD = 77, envS = 0, envR = 0, envInv = 0;

    bool set (const std::string& k, int v)
    {
        if (module == "RingMod")
        {
            if (k == "depth") ring.setParam (syd::RingMod::depth, v);
            else if (k == "depth_mod") ring.setParam (syd::RingMod::depthMod, v);
            else return false;
            return true;
        }
        if (module == "WaveWrap")
        {
            if (k == "wrap") wrap.setParam (syd::WaveWrap::wrap, v);
            else if (k == "wrap_mod") wrap.setParam (syd::WaveWrap::wrapMod, v);
            else return false;
            return true;
        }
        if (module == "ModEnv")
        {
            if (k == "attack") envA = v;
            else if (k == "decay") envD = v;
            else if (k == "sustain") envS = v;
            else if (k == "release") envR = v;
            else if (k == "invert") envInv = v;
            else return false;
            env.setParams (envA, envD, envS, envR, envInv != 0);
            return true;
        }
        for (int p = 0; p < syd::DrumSynth::numParams; ++p)
            if (k == drumNames[p])
            {
                drum.setParam (static_cast<syd::DrumSynth::Param> (p), v);
                return true;
            }
        return false;
    }

    int32_t row (long i, const int32_t* in)
    {
        if (module == "RingMod")
            return ring.processSample (in[0], in[1], in[2]);
        if (module == "WaveWrap")
            return wrap.processSample (in[0], in[1]);
        if (module == "ModEnv")
            return env.tick (in[0], in[1], in[2]);
        if (i % 4 == 0)
            drum.controlTick (in[0], in[1], in[2]);
        return drum.processSample();
    }
};
} // namespace

int main()
{
    const std::string dir = std::string (SYD_VECTOR_DIR) + "/exact/";
    const auto cases = readCases (dir + "cases.txt");
    if (cases.empty())
    {
        std::printf ("FAIL: no vectors in %s\n", dir.c_str());
        return 1;
    }
    int failed = 0;
    long total = 0;
    for (const auto& c : cases)
    {
        const auto data = readFile (dir + c.name + ".bin");
        const std::size_t cols = c.ins.size() + c.outs.size();
        if (c.outs.size() != 1 || data.size() != 3 * cols * static_cast<std::size_t> (c.rows))
        {
            std::printf ("FAIL %s: bad vector file\n", c.name.c_str());
            ++failed;
            continue;
        }
        Runner r;
        r.module = c.module;
        r.env.reset();
        bool ok = true;
        for (const auto& [k, v] : c.params)
            ok &= r.set (k, v);
        long mismatches = 0;
        for (long i = 0; i < c.rows; ++i)
        {
            const auto range = c.sets.equal_range (i);
            for (auto it = range.first; it != range.second; ++it)
                ok &= r.set (it->second.first, it->second.second);
            int32_t in[8] {};
            const unsigned char* p = &data[3 * cols * static_cast<std::size_t> (i)];
            for (std::size_t k = 0; k < c.ins.size(); ++k)
                in[k] = read24 (p + 3 * k);
            const int32_t want = read24 (p + 3 * c.ins.size());
            const int32_t got = r.row (i, in);
            if (got != want && mismatches++ == 0)
                std::printf ("FAIL %s: row %ld: got %d, expected %d\n", c.name.c_str(), i, got, want);
        }
        if (! ok)
            std::printf ("FAIL %s: unknown parameter\n", c.name.c_str());
        std::printf ("%-28s %6ld rows  %s\n", c.name.c_str(), c.rows, mismatches == 0 && ok ? "ok" : "MISMATCH");
        failed += mismatches != 0 || ! ok;
        total += c.rows;
    }
    std::printf ("%zu cases, %ld rows, %d failed\n", cases.size(), total, failed);
    return failed == 0 ? 0 : 1;
}
