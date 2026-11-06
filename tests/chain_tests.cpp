// Checks the composition of syd::Chain (src/core/chain.cpp) against an independent
// reference composition (vectors in tests/vectors/chain): every case of
// tests/vectors/chain/cases.txt runs through syd::Chain at 96 kHz with the same patch,
// MIDI and parameter changes, and must give the same output words (0 LSB): the FNV-1a
// hash over all words, and every word for the cases stored in full.
//
// Also checks that the vector file sets every patch field and only known ones, so the
// Python and C++ field tables stay in step; that the preset cases ("preset_<name>") hold
// exactly the patches of tests/preset_fixtures.h; and the per-voice voice cap.
#include "core/chain.h"
#include "core/engine.h"
#include "core/patch.h"
#include "preset_fixtures.h"
#include "test_util.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using syd::test::read24;
using syd::test::readFile;

namespace
{
struct Event
{
    long at = 0;
    std::string op, field, value;
    int a = 0;
};

struct Case
{
    std::string name;
    long n = 0;
    uint32_t seed = 0;
    bool full = false;
    std::vector<std::pair<std::string, std::string>> fields;
    std::vector<Event> events;
    uint64_t hash = 0;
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
            int full = 0;
            s >> c.name >> c.n >> c.seed >> full;
            c.full = full != 0;
            cases.push_back (c);
        }
        else if (op == "p" && ! cases.empty())
        {
            std::string k, v;
            s >> k >> v;
            cases.back().fields.emplace_back (k, v);
        }
        else if (op == "ev" && ! cases.empty())
        {
            Event e;
            s >> e.at >> e.op;
            if (e.op == "set")
                s >> e.field >> e.value;
            else
                s >> e.a;
            cases.back().events.push_back (e);
        }
        else if (op == "hash" && ! cases.empty())
        {
            std::string h;
            s >> h;
            cases.back().hash = std::stoull (h, nullptr, 16);
        }
    }
    return cases;
}

struct Fnv
{
    uint64_t h = 0xcbf29ce484222325ull;
    void word (int32_t w)
    {
        const auto u = static_cast<uint32_t> (w) & 0xffffff;
        for (int b = 0; b < 3; ++b)
        {
            h ^= (u >> (8 * b)) & 0xff;
            h *= 0x100000001b3ull;
        }
    }
};

int runCase (const Case& c, const std::vector<unsigned char>& input, long& total)
{
    int failed = 0;
    syd::Patch p;
    std::set<std::string> seen;
    for (const auto& [k, v] : c.fields)
    {
        if (! syd::setPatchField (p, k, v))
        {
            std::printf ("FAIL %s: unknown field or bad value: %s %s\n", c.name.c_str(), k.c_str(), v.c_str());
            ++failed;
        }
        seen.insert (k);
    }
    for (const auto name : syd::patchFieldNames())
        if (seen.count (std::string (name)) == 0)
        {
            std::printf ("FAIL %s: field %.*s not set by the vector file\n", c.name.c_str(), static_cast<int> (name.size()),
                         name.data());
            ++failed;
        }

    if (const auto fixture = syd::fixtures::fixtureForCase (c.name))
    {
        const syd::Patch f = fixture();
        if (! (f == p))
        {
            // Name the fields that differ: a field whose vector value changes the fixture.
            for (const auto& [k, v] : c.fields)
            {
                syd::Patch q = f;
                syd::setPatchField (q, k, v);
                if (! (q == f))
                    std::printf ("FAIL %s: field %s is %s in the vector, else in preset_fixtures.h\n", c.name.c_str(),
                                 k.c_str(), v.c_str());
            }
            ++failed;
        }
        else
            std::printf ("%-24s patch equals preset_fixtures.h\n", c.name.c_str());
    }

    if (static_cast<long> (input.size()) < 4 * c.n)
    {
        std::printf ("FAIL %s: input too short\n", c.name.c_str());
        return failed + 1;
    }
    std::vector<unsigned char> expected;
    if (c.full)
    {
        expected = readFile (std::string (SYD_VECTOR_DIR) + "/chain/" + c.name + ".bin");
        if (static_cast<long> (expected.size()) != 6 * c.n)
        {
            std::printf ("FAIL %s: wrong size of %s.bin\n", c.name.c_str(), c.name.c_str());
            return failed + 1;
        }
    }

    auto chain = std::make_unique<syd::Chain>();
    chain->setPatch (p);
    chain->reset (c.seed);
    std::size_t next = 0;
    Fnv h;
    long mismatches = 0;
    for (long i = 0; i < c.n; ++i)
    {
        for (; next < c.events.size() && c.events[next].at == i; ++next)
        {
            const auto& e = c.events[next];
            if (e.op == "on") chain->noteOn (e.a);
            else if (e.op == "off") chain->noteOff (e.a);
            else if (e.op == "bend") chain->pitchBend (e.a);
            else if (e.op == "sus") chain->sustain (e.a != 0);
            else if (e.op == "alloff") chain->allNotesOff();
            else if (e.op == "set")
            {
                syd::Patch q = chain->patch();
                if (! syd::setPatchField (q, e.field, e.value))
                {
                    std::printf ("FAIL %s: bad set %s\n", c.name.c_str(), e.field.c_str());
                    ++failed;
                }
                chain->setPatch (q);
            }
        }
        const unsigned char* in = &input[static_cast<std::size_t> (4 * i)];
        const int32_t l = static_cast<int16_t> (in[0] | (in[1] << 8)) * 256;
        const int32_t r = static_cast<int16_t> (in[2] | (in[3] << 8)) * 256;
        const auto y = chain->processSample (l, r);
        h.word (y.left);
        h.word (y.right);
        if (c.full)
        {
            const unsigned char* d = &expected[static_cast<std::size_t> (6 * i)];
            if ((y.left != read24 (d) || y.right != read24 (d + 3)) && mismatches++ == 0)
                std::printf ("FAIL %s: first difference at sample %ld: got %d %d, expected %d %d\n", c.name.c_str(), i,
                             y.left, y.right, read24 (d), read24 (d + 3));
        }
    }
    if (next != c.events.size())
    {
        std::printf ("FAIL %s: events after the last sample\n", c.name.c_str());
        ++failed;
    }
    const bool hashOk = h.h == c.hash;
    std::printf ("%-24s %6ld samples  %s%s\n", c.name.c_str(), c.n, hashOk && mismatches == 0 ? "ok" : "MISMATCH",
                 c.full ? (mismatches == 0 ? "  (all words compared)" : "  (words differ)") : "  (hash)");
    total += c.n;
    return failed + (hashOk ? 0 : 1) + (mismatches != 0 ? 1 : 0);
}
// The engine at a host rate of 96 kHz (no resampling) must give exactly the words of the
// chain on both channels, with the voice on the left input and the external carrier on
// the right, MIDI split into the host blocks: checks the stereo plumbing of syd::Engine.
int engineStereo (const std::vector<unsigned char>& input)
{
    syd::Patch p = syd::initPatch();
    p.archSynthesis = syd::pv::synthPerVoice;
    p.midiVoices = 2;
    p.carrierScR = syd::GainStage {}.add (syd::lawMixer, 100);
    p.chOn = 1;
    p.chAmount = 100;
    p.gateOut = syd::GateParams { .on = 1, .release = 10, .threshold = 40, .gate = 30, .position = syd::pv::gatePost };
    const long n = 20000;
    std::vector<float> l (static_cast<std::size_t> (n)), r (l), outL (l), outR (l);
    std::vector<int32_t> wl (static_cast<std::size_t> (n)), wr (wl);
    for (long i = 0; i < n; ++i)
    {
        const unsigned char* in = &input[static_cast<std::size_t> (4 * i)];
        wl[static_cast<std::size_t> (i)] = static_cast<int16_t> (in[0] | (in[1] << 8)) * 256;
        wr[static_cast<std::size_t> (i)] = static_cast<int16_t> (in[2] | (in[3] << 8)) * 256;
        l[static_cast<std::size_t> (i)] = static_cast<float> (wl[static_cast<std::size_t> (i)] / 8388608.0);
        r[static_cast<std::size_t> (i)] = static_cast<float> (wr[static_cast<std::size_t> (i)] / 8388608.0);
    }
    const long noteAt[3] = { 100, 5003, 12001 };
    const uint8_t notes[3][3] = { { 0x90, 48, 100 }, { 0x90, 55, 100 }, { 0x80, 48, 0 } };

    syd::Engine e;
    e.prepare (96000, 333);
    e.loadPatch (p);
    long done = 0;
    for (int k = 0; k <= 3; ++k)
    {
        const long until = k < 3 ? noteAt[k] : n;
        e.process (l.data() + done, r.data() + done, outL.data() + done, outR.data() + done, static_cast<int> (until - done));
        done = until;
        if (k < 3)
            e.handleMidi (notes[k], 3);
    }

    auto chain = std::make_unique<syd::Chain>();
    chain->setPatch (p);
    chain->reset (syd::Chain::defaultSeed);
    long mismatches = 0, differ = 0;
    int k = 0;
    for (long i = 0; i < n; ++i)
    {
        for (; k < 3 && noteAt[k] == i; ++k)
            (notes[k][0] == 0x90) ? chain->noteOn (notes[k][1]) : chain->noteOff (notes[k][1]);
        const auto y = chain->processSample (wl[static_cast<std::size_t> (i)], wr[static_cast<std::size_t> (i)]);
        const auto gl = static_cast<int32_t> (std::lround (outL[static_cast<std::size_t> (i)] * 8388608.0));
        const auto gr = static_cast<int32_t> (std::lround (outR[static_cast<std::size_t> (i)] * 8388608.0));
        if ((gl != y.left || gr != y.right) && mismatches++ == 0)
            std::printf ("FAIL engine stereo: sample %ld: got %d %d, chain %d %d\n", i, gl, gr, y.left, y.right);
        differ += y.left != y.right;
    }
    const bool ok = mismatches == 0 && differ > n / 2;
    std::printf ("%-24s %6ld samples  %s  (L != R in %ld samples)\n", "engine_stereo_96k", n, ok ? "ok" : "MISMATCH", differ);
    return ok ? 0 : 1;
}
// Per-voice synthesis runs at most 16 voices; shared mode keeps 32.
int voiceCap()
{
    int failed = 0;
    auto chain = std::make_unique<syd::Chain>();
    syd::Patch p;
    p.midiVoices = 32;
    p.archSynthesis = syd::pv::synthPerVoice;
    chain->setPatch (p);
    failed += chain->voiceCount() != syd::Chain::maxPerVoiceVoices;
    p.archSynthesis = syd::pv::synthShared;
    chain->setPatch (p);
    failed += chain->voiceCount() != 32;
    p.archSynthesis = syd::pv::synthPerVoice;
    chain->setPatch (p);
    failed += chain->voiceCount() != syd::Chain::maxPerVoiceVoices;
    p.midiVoices = 5;
    chain->setPatch (p);
    failed += chain->voiceCount() != 5;
    std::printf ("%-24s %s\n", "voice_cap_per_voice_16", failed == 0 ? "ok" : "MISMATCH");
    return failed != 0;
}
} // namespace

int main()
{
    const auto input = readFile (std::string (SYD_VECTOR_DIR) + "/chain/input.bin");
    const auto cases = readCases (std::string (SYD_VECTOR_DIR) + "/chain/cases.txt");
    if (cases.empty() || input.empty())
    {
        std::printf ("FAIL: no chain vectors\n");
        return 1;
    }
    int failed = 0;
    long total = 0;
    for (const auto& c : cases)
        failed += runCase (c, input, total) != 0;
    failed += engineStereo (input);
    failed += voiceCap();
    std::printf ("%zu cases, %ld samples, %d failed\n", cases.size(), total, failed);
    return failed == 0 ? 0 : 1;
}
