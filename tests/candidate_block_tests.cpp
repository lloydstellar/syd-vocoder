// Bit-exact tests of the modules of the candidate "Try:" presets: OscSlvE (type 13),
// Sample&Hold (53), LogicInv (70), GainControl (44), 4-1Switch (79), FormantOsc (96), LevAdd (112)
// and 1-4Switch (88),
// against the reference vectors in tests/vectors/candidates. Every output word of every
// row must be equal (0 LSB).
#include "core/candidate_modules.h"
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
    std::map<std::string, int> params;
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
            cases.back().params[k] = v;
        }
    }
    return cases;
}

int param (const Case& c, const char* k, int def = 0)
{
    const auto it = c.params.find (k);
    return it == c.params.end() ? def : it->second;
}
} // namespace

int main()
{
    using P = syd::FormantOsc::Param;
    const std::string dir = std::string (SYD_VECTOR_DIR) + "/candidates/";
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
        if (data.size() != 3 * cols * static_cast<std::size_t> (c.rows))
        {
            std::printf ("FAIL %s: bad vector file\n", c.name.c_str());
            ++failed;
            continue;
        }
        syd::OscSlvE slv;
        syd::SampleHold sh;
        syd::GainControl gc;
        syd::Switch4 sw;
        syd::FormantOsc fo;
        syd::LevAdd la;
        la.setParams (param (c, "offset", 64), param (c, "unipolar"));
        syd::Switch14 s14;
        s14.setLevel (param (c, "level", 127));
        s14.setMute (param (c, "mute"));
        if (c.module == "OscSlvE")
        {
            slv.setParam (syd::OscSlvE::Param::detune, param (c, "detune", 64));
            slv.setParam (syd::OscSlvE::Param::fine, param (c, "fine", 64));
            slv.reset (param (c, "phase"));
        }
        gc.setShift (param (c, "shift"));
        sw.setLevel (param (c, "level", 127));
        sw.setMute (param (c, "mute"));
        if (c.module == "FormantOsc")
        {
            const char* names[] = { "coarse", "fine", "kbt", "mute", "timbre", "pma1", "pma2" };
            for (int k = 0; k < 7; ++k)
                fo.setParam (static_cast<P> (k), param (c, names[k], k == 2 ? 1 : (k < 2 ? 64 : 0)));
            fo.reset (param (c, "phase"));
        }
        long mismatches = 0;
        for (long i = 0; i < c.rows; ++i)
        {
            const unsigned char* p = &data[3 * cols * static_cast<std::size_t> (i)];
            int32_t in[4] {}, want[2] {}, got[2] {};
            for (std::size_t k = 0; k < c.ins.size(); ++k)
                in[k] = read24 (p + 3 * k);
            for (std::size_t k = 0; k < c.outs.size(); ++k)
                want[k] = read24 (p + 3 * (c.ins.size() + k));
            if (c.module == "OscSlvE")
                got[0] = slv.processSample (in[0]);
            else if (c.module == "SampleHold")
                got[0] = sh.processSample (in[0], in[1]);
            else if (c.module == "LogicInv")
                got[0] = syd::LogicInv::tick (in[0]);
            else if (c.module == "GainControl")
                got[0] = gc.processSample (in[0], in[1]);
            else if (c.module == "Switch4")
                got[0] = sw.processSample (in[0]);
            else if (c.module == "LevAdd")
                got[0] = la.processSample (in[0]);
            else if (c.module == "Switch14")
                got[0] = s14.processSample (in[0]);
            else
            {
                if (i % 4 == 0)
                    fo.controlTick (in[0], in[1], in[2]);
                got[0] = fo.processSample();
                got[1] = fo.slv();
            }
            bool same = true;
            for (std::size_t k = 0; k < c.outs.size(); ++k)
                same = same && got[k] == want[k];
            if (! same && mismatches++ == 0)
                std::printf ("FAIL %s: row %ld: got %d, expected %d\n", c.name.c_str(), i, got[0], want[0]);
        }
        std::printf ("%-28s %6ld rows  %s\n", c.name.c_str(), c.rows, mismatches == 0 ? "ok" : "MISMATCH");
        failed += mismatches != 0;
        total += c.rows;
    }
    std::printf ("%zu cases, %ld rows, %d failed\n", cases.size(), total, failed);
    return failed == 0 ? 0 : 1;
}
