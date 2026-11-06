// The parameter ramp queue (src/core/param_ramp.h) against tests/vectors/ramp:
// single steps, a scripted sequence of queue, cancel and pass operations with every
// written word, and the pass schedule (tests/vectors/ramp). Plus the slot table of the
// chain (names unique, inside the bounds).
#include "core/chain.h"
#include "core/param_ramp.h"
#include "test_util.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using syd::ParamRamp;

namespace
{
std::string dir() { return std::string (SYD_VECTOR_DIR) + "/ramp/"; }

void testSteps (syd::test::Checker& c)
{
    std::ifstream in (dir() + "step.txt");
    std::string line;
    int n = 0, bad = 0;
    while (std::getline (in, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream s (line);
        long long cur, tgt, shift, res;
        s >> cur >> tgt >> shift >> res;
        ++n;
        if (ParamRamp::step (static_cast<int32_t> (cur), static_cast<int32_t> (tgt), static_cast<int> (shift)) != res)
            ++bad;
    }
    std::printf ("steps: %d, %d differ\n", n, bad);
    c.expect (n > 6000 && bad == 0, "single steps equal the reference");
}

void testQueue (syd::test::Checker& c)
{
    std::ifstream in (dir() + "queue.txt");
    std::string line;
    ParamRamp r;
    r.clear();
    std::vector<int32_t> cur;
    std::vector<std::string> got;
    int lines = 0, bad = 0;
    auto expectLine = [&] (const std::string& want) {
        ++lines;
        if (got.empty() || got.front() != want)
        {
            if (bad++ < 5)
                std::printf ("  expected '%s', got '%s'\n", want.c_str(), got.empty() ? "" : got.front().c_str());
        }
        if (! got.empty())
            got.erase (got.begin());
    };
    while (std::getline (in, line))
    {
        std::istringstream s (line);
        std::string op;
        s >> op;
        if (op == "init")
        {
            long long v;
            while (s >> v)
                cur.push_back (static_cast<int32_t> (v));
        }
        else if (op == "q")
        {
            int id, shift;
            long long t;
            s >> id >> t >> shift;
            const auto f = r.queue (id, static_cast<int32_t> (t), shift);
            if (f.id >= 0)
                got.push_back ("f " + std::to_string (f.id) + " " + std::to_string (f.target));
        }
        else if (op == "c")
        {
            int id;
            s >> id;
            r.cancel (id);
        }
        else if (op == "p")
        {
            r.pass (cur.data(), [&] (int id, int32_t w) { got.push_back ("w " + std::to_string (id) + " " + std::to_string (w)); });
            std::string e = "e";
            for (int i = 0; i < ParamRamp::numEntries; ++i)
                e += " " + std::to_string (r.entry (i));
            got.push_back (e);
        }
        else if (op == "f" || op == "w" || op == "e")
            expectLine (line);
    }
    std::printf ("queue: %d expected lines, %d differ, %zu extra\n", lines, bad, got.size());
    c.expect (lines > 10000 && bad == 0 && got.empty(), "queue sequence equals the reference");
}

void testSchedule (syd::test::Checker& c)
{
    std::ifstream in (dir() + "schedule.txt");
    std::vector<long long> want;
    long long v;
    while (in >> v)
        want.push_back (v);
    ParamRamp r;
    r.clear();
    std::vector<long long> got;
    for (long long n = 0; n < 96000; ++n)
        if (r.due (n))
            got.push_back (n);
    std::printf ("schedule: %zu passes in one second\n", got.size());
    c.expect (got.size() == 4096 && got == want, "4096 passes per 96000 samples, at ceil(375 k / 16)");
}

void testSlots (syd::test::Checker& c)
{
    const int n = syd::Chain::rampSlotCount();
    std::set<std::string> names;
    for (int i = 0; i < n; ++i)
        names.insert (syd::Chain::rampSlotName (i));
    std::printf ("slots: %d\n", n);
    c.expect (n > 100 && static_cast<int> (names.size()) == n, "ramp slot names are unique");
    // The same slots, in the same order, as the reference list in slots.txt.
    std::ifstream in (dir() + "slots.txt");
    std::vector<std::string> want;
    for (std::string line; std::getline (in, line);)
        if (! line.empty())
            want.push_back (line);
    bool same = static_cast<int> (want.size()) == n;
    for (int i = 0; same && i < n; ++i)
        if (want[static_cast<std::size_t> (i)] != syd::Chain::rampSlotName (i))
        {
            std::printf ("  slot %d: %s here, %s in the reference\n", i, syd::Chain::rampSlotName (i), want[static_cast<std::size_t> (i)].c_str());
            same = false;
        }
    c.expect (same, "ramp slots equal the reference vectors");
}
} // namespace

int main()
{
    syd::test::Checker c;
    testSteps (c);
    testQueue (c);
    testSchedule (c);
    testSlots (c);
    std::printf (c.failures == 0 ? "all ramp tests passed\n" : "%d ramp test(s) failed\n", c.failures);
    return c.failures == 0 ? 0 : 1;
}
