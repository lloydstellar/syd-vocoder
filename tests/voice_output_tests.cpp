// Checks the voice and output blocks (src/core/dynamics.*, filters.*, effects.*) against
// the reference vectors in tests/vectors/voice_output.
// Every output word must match exactly (0 LSB). Also checks defaults, clamping and reset().
#include "core/dynamics.h"
#include "core/effects.h"
#include "core/filters.h"
#include "test_util.h"

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#ifndef SYD_VECTOR_DIR
#error "SYD_VECTOR_DIR must point to tests/vectors"
#endif

namespace
{
using syd::test::read24;
using syd::test::readFile;
using Word = syd::dsp24::Word;

std::string underscored (const char* s)
{
    std::string r (s);
    for (auto& c : r)
        if (c == ' ')
            c = '_';
    return r;
}

// Uniform test interface over the module classes: named parameters, all input channels
// in, all output channels out (in the order of the export script's SPECS).
struct Adapter
{
    std::vector<std::string> ins, outs;
    std::function<bool (const std::string&, int)> set;
    std::function<void (const Word*, Word*)> process;
};

template <class T>
bool setByName (T& m, const std::string& name, int value)
{
    for (std::size_t i = 0; i < T::params.size(); ++i)
        if (underscored (T::params[i].name) == name)
        {
            m.setParam (static_cast<typename T::Param> (i), value);
            return true;
        }
    return false;
}

template <class T, class Fn>
Adapter adapt (std::shared_ptr<T> m, std::vector<std::string> ins, std::vector<std::string> outs, Fn fn,
               std::function<void (T&)> afterSet = {})
{
    Adapter a;
    a.ins = std::move (ins);
    a.outs = std::move (outs);
    a.set = [m, afterSet] (const std::string& n, int v) {
        const bool ok = setByName (*m, n, v);
        if (afterSet)
            afterSet (*m);
        return ok;
    };
    a.process = [m, fn] (const Word* in, Word* out) { fn (*m, in, out); };
    return a;
}

bool makeAdapter (const std::string& module, const std::map<std::string, long>& opts, Adapter& a)
{
    using namespace syd;
    const auto opt = [&] (const char* k) { auto it = opts.find (k); return it == opts.end() ? 0L : it->second; };
    if (module == "Compressor" || module == "Expander")
    {
        const std::vector<std::string> ins { "left", "right", "side" }, outs { "left", "right", "flag" };
        if (module == "Compressor")
            a = adapt (std::make_shared<Compressor>(), ins, outs, [] (Compressor& m, const Word* i, Word* o) {
                const auto y = m.processSample (i[0], i[1], i[2]);
                o[0] = y.left, o[1] = y.right, o[2] = m.limiterFlag();
            });
        else
            a = adapt (std::make_shared<Expander>(), ins, outs, [] (Expander& m, const Word* i, Word* o) {
                const auto y = m.processSample (i[0], i[1], i[2]);
                o[0] = y.left, o[1] = y.right, o[2] = m.gateFlag();
            });
    }
    else if (module == "Amplifier")
        a = adapt (std::make_shared<Amplifier>(), { "in" }, { "out" },
                   [] (Amplifier& m, const Word* i, Word* o) { o[0] = m.processSample (i[0]); });
    else if (module == "FilterA")
        a = adapt (std::make_shared<FilterA>(), { "in" }, { "out" },
                   [] (FilterA& m, const Word* i, Word* o) { o[0] = m.processSample (i[0]); });
    else if (module == "FilterB")
        a = adapt (std::make_shared<FilterB>(), { "in" }, { "out" },
                   [] (FilterB& m, const Word* i, Word* o) { o[0] = m.processSample (i[0]); });
    else if (module == "FilterC")
        a = adapt (std::make_shared<FilterC>(), { "in" }, { "lp", "bp", "hp" }, [] (FilterC& m, const Word* i, Word* o) {
            const auto y = m.processSample (i[0]);
            o[0] = y.lp, o[1] = y.bp, o[2] = y.hp;
        });
    else if (module == "FilterD")
        a = adapt (std::make_shared<FilterD>(), { "in", "note", "fm" }, { "lp", "bp", "hp" },
                   [] (FilterD& m, const Word* i, Word* o) {
                       const auto y = m.processSample (i[0], i[1], i[2]);
                       o[0] = y.lp, o[1] = y.bp, o[2] = y.hp;
                   });
    else if (module == "FilterE")
        a = adapt (std::make_shared<FilterE>(), { "in", "note", "fm1", "fm2", "resmod" }, { "out" },
                   [] (FilterE& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2], i[3], i[4]); });
    else if (module == "FilterF")
        a = adapt (std::make_shared<FilterF>(), { "in", "note", "fm1", "fm2" }, { "out" },
                   [] (FilterF& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2], i[3]); });
    else if (module == "EqMid")
    {
        auto m = std::make_shared<EqMid>();
        std::function<void (EqMid&)> after;
        if (opt ("settle"))
        {
            m->snapCoefficients();
            after = [] (EqMid& e) { e.snapCoefficients(); };
        }
        a = adapt (m, { "in" }, { "out" }, [] (EqMid& e, const Word* i, Word* o) { o[0] = e.processSample (i[0]); }, after);
    }
    else if (module == "VocalFilter")
        a = adapt (std::make_shared<VocalFilter>(), { "in", "navmod", "fm" }, { "out" },
                   [] (VocalFilter& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2]); });
    else if (module == "EqShelving")
        a = adapt (std::make_shared<EqShelving>(), { "in" }, { "out" },
                   [] (EqShelving& m, const Word* i, Word* o) { o[0] = m.processSample (i[0]); });
    else if (module == "StereoChorus")
        a = adapt (std::make_shared<StereoChorus> (static_cast<uint32_t> (opt ("phase"))), { "in" }, { "left", "right" },
                   [] (StereoChorus& m, const Word* i, Word* o) {
                       const auto y = m.processSample (i[0]);
                       o[0] = y.left, o[1] = y.right;
                   });
    else if (module == "Phaser")
        a = adapt (std::make_shared<Phaser>(), { "in", "cf_mod", "spread_mod" }, { "out" },
                   [] (Phaser& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2]); });
    else if (module == "Overdrive")
        a = adapt (std::make_shared<Overdrive>(), { "in", "mod" }, { "out" },
                   [] (Overdrive& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1]); });
    else if (module == "Mixer3")
        a = adapt (std::make_shared<Mixer3>(), { "in1", "in2", "in3" }, { "out" },
                   [] (Mixer3& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2]); });
    else if (module == "Mixer8")
        a = adapt (std::make_shared<Mixer8>(), { "in1", "in2", "in3", "in4", "in5", "in6", "in7", "in8" }, { "out" },
                   [] (Mixer8& m, const Word* i, Word* o) { o[0] = m.processSample (i); });
    else if (module == "XFade")
        a = adapt (std::make_shared<XFade>(), { "in1", "in2", "mod" }, { "out" },
                   [] (XFade& m, const Word* i, Word* o) { o[0] = m.processSample (i[0], i[1], i[2]); });
    else if (module == "Pan")
        a = adapt (std::make_shared<Pan>(), { "in", "mod" }, { "left", "right" }, [] (Pan& m, const Word* i, Word* o) {
            const auto y = m.processSample (i[0], i[1]);
            o[0] = y.left, o[1] = y.right;
        });
    else
        return false;
    return true;
}

struct Case
{
    std::string name, module;
    long n = 0;
    std::vector<std::string> ins, outs;
    std::map<std::string, long> opts;
    std::multimap<long, std::pair<std::string, int>> events;
};

std::vector<Case> readCases()
{
    const auto raw = readFile (std::string (SYD_VECTOR_DIR) + "/voice_output/cases.txt");
    std::istringstream s (std::string (raw.begin(), raw.end()));
    std::vector<Case> cases;
    Case c;
    for (std::string line; std::getline (s, line);)
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream l (line);
        std::string op;
        l >> op;
        if (op == "case")
        {
            c = Case {};
            l >> c.name >> c.module >> c.n;
        }
        else if (op == "in" || op == "out")
            for (std::string ch; l >> ch;)
                (op == "in" ? c.ins : c.outs).push_back (ch);
        else if (op == "opt")
        {
            std::string k;
            long v = 0;
            l >> k >> v;
            c.opts[k] = v;
        }
        else if (op == "set")
        {
            long at = 0;
            std::string p;
            int v = 0;
            l >> at >> p >> v;
            c.events.emplace (at, std::make_pair (p, v));
        }
        else if (op == "end")
            cases.push_back (c);
    }
    return cases;
}

int indexOf (const std::vector<std::string>& v, const std::string& s)
{
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i] == s)
            return static_cast<int> (i);
    return -1;
}

struct Totals
{
    long samples = 0, words = 0, mismatches = 0;
    int cases = 0;
};

int runCase (const Case& c, std::map<std::string, Totals>& totals)
{
    Adapter a;
    if (! makeAdapter (c.module, c.opts, a))
    {
        std::printf ("FAIL %s: unknown module %s\n", c.name.c_str(), c.module.c_str());
        return 1;
    }
    std::vector<int> inMap;
    for (const auto& ch : c.ins)
        inMap.push_back (indexOf (a.ins, ch));
    if (c.outs != a.outs)
    {
        std::printf ("FAIL %s: channel lists do not match the adapter\n", c.name.c_str());
        return 1;
    }
    for (int i : inMap)
        if (i < 0)
        {
            std::printf ("FAIL %s: unknown input channel\n", c.name.c_str());
            return 1;
        }
    const std::size_t stride = c.ins.size() + c.outs.size();
    const auto data = readFile (std::string (SYD_VECTOR_DIR) + "/voice_output/" + c.name + ".bin");
    if (data.size() != 3 * stride * static_cast<std::size_t> (c.n))
    {
        std::printf ("FAIL %s: wrong file size\n", c.name.c_str());
        return 1;
    }
    std::vector<Word> in (a.ins.size(), 0), out (a.outs.size(), 0);
    long mismatches = 0;
    auto ev = c.events.begin();
    for (long t = 0; t < c.n; ++t)
    {
        for (; ev != c.events.end() && ev->first <= t; ++ev)
            if (! a.set (ev->second.first, ev->second.second))
            {
                std::printf ("FAIL %s: unknown parameter %s\n", c.name.c_str(), ev->second.first.c_str());
                return 1;
            }
        const unsigned char* p = &data[3 * stride * static_cast<std::size_t> (t)];
        for (std::size_t k = 0; k < inMap.size(); ++k)
            in[static_cast<std::size_t> (inMap[k])] = read24 (p + 3 * k);
        a.process (in.data(), out.data());
        for (std::size_t k = 0; k < out.size(); ++k)
        {
            const Word want = read24 (p + 3 * (inMap.size() + k));
            if (out[k] != want && mismatches++ < 3)
                std::printf ("FAIL %s: sample %ld (phase %ld) output %s: got %d, expected %d (diff %d)\n", c.name.c_str(), t,
                             t & 3, c.outs[k].c_str(), out[k], want, out[k] - want);
        }
    }
    auto& tot = totals[c.module];
    tot.samples += c.n;
    tot.words += c.n * static_cast<long> (c.outs.size());
    tot.mismatches += mismatches;
    ++tot.cases;
    std::printf ("%-36s %7ld samples  %s", c.name.c_str(), c.n, mismatches == 0 ? "ok" : "MISMATCH");
    if (mismatches)
        std::printf (" (%ld words differ)", mismatches);
    std::printf ("\n");
    return mismatches ? 1 : 0;
}

// Defaults, clamping and reset() for one class.
template <class T>
int checkParams (const char* name)
{
    syd::test::Checker chk;
    T m;
    for (std::size_t i = 0; i < T::params.size(); ++i)
    {
        const auto p = static_cast<typename T::Param> (i);
        chk.expect (m.param (p) == T::params[i].defaultValue, name);
        m.setParam (p, -5);
        chk.expect (m.param (p) == 0, name);
        m.setParam (p, 1000);
        chk.expect (m.param (p) == T::params[i].maxValue, name);
        m.setParam (p, T::params[i].defaultValue);
    }
    return chk.failures;
}

// After reset() a module must give the same output as a fresh one.
template <class T, class Fn>
int checkReset (const char* name, Fn run)
{
    T a, b;
    run (a);
    a.reset();
    syd::test::Checker chk;
    std::vector<Word> ya, yb;
    for (int i = 0; i < 4000; ++i)
    {
        const Word x = static_cast<Word> (((i * 7919) % 2001 - 1000) * 6000);
        ya.push_back (run.sample (a, x));
        yb.push_back (run.sample (b, x));
    }
    chk.expect (ya == yb, name);
    return chk.failures;
}

int unitChecks()
{
    using namespace syd;
    int f = 0;
    f += checkParams<Compressor> ("Compressor params");
    f += checkParams<Expander> ("Expander params");
    f += checkParams<FilterC> ("FilterC params");
    f += checkParams<FilterD> ("FilterD params");
    f += checkParams<FilterE> ("FilterE params");
    f += checkParams<FilterF> ("FilterF params");
    f += checkParams<EqMid> ("EqMid params");
    f += checkParams<EqShelving> ("EqShelving params");
    f += checkParams<VocalFilter> ("VocalFilter params");
    f += checkParams<StereoChorus> ("StereoChorus params");
    f += checkParams<Phaser> ("Phaser params");
    f += checkParams<Overdrive> ("Overdrive params");
    f += checkParams<Mixer3> ("Mixer3 params");
    f += checkParams<Mixer8> ("Mixer8 params");
    f += checkParams<XFade> ("XFade params");
    f += checkParams<Pan> ("Pan params");

    // reset() returns to the state after construction (parameters kept).
    struct
    {
        void operator() (FilterD& m) const { for (int i = 0; i < 999; ++i) m.processSample (i * 4001, i << 12, -i << 10); }
        Word sample (FilterD& m, Word x) const { return m.processSample (x, 0x40000, -0x2000).hp; }
    } runD;
    f += checkReset<FilterD> ("FilterD reset", runD);
    struct
    {
        void operator() (FilterF& m) const { for (int i = 0; i < 999; ++i) m.processSample (i * 4001, -i << 12); }
        Word sample (FilterF& m, Word x) const { return m.processSample (x, 0x40000); }
    } runF;
    f += checkReset<FilterF> ("FilterF reset", runF);
    struct
    {
        void operator() (EqMid& m) const { m.setParam (EqMid::gain, 127); for (int i = 0; i < 999; ++i) m.processSample (i * 4001); m.setParam (EqMid::gain, 64); }
        Word sample (EqMid& m, Word x) const { return m.processSample (x); }
    } runEq;
    f += checkReset<EqMid> ("EqMid reset", runEq);
    struct
    {
        void operator() (Phaser& m) const { for (int i = 0; i < 999; ++i) m.processSample (i * 4001, 0x100000); }
        Word sample (Phaser& m, Word x) const { return m.processSample (x); }
    } runPh;
    f += checkReset<Phaser> ("Phaser reset", runPh);
    struct
    {
        void operator() (Compressor& m) const { for (int i = 0; i < 999; ++i) m.processSample (i * 8001, -i * 8001); }
        Word sample (Compressor& m, Word x) const { return m.processSample (x, x).left; }
    } runC;
    f += checkReset<Compressor> ("Compressor reset", runC);
    // StereoChorus::reset takes the start phase.
    {
        StereoChorus a (0x123456), b (0x123456);
        for (int i = 0; i < 999; ++i)
            a.processSample (i * 4001);
        a.reset (0x123456);
        bool same = true;
        for (int i = 0; i < 4000; ++i)
            same &= a.processSample (i * 1999).left == b.processSample (i * 1999).left;
        if (! same)
            std::printf ("FAIL: StereoChorus reset\n");
        f += same ? 0 : 1;
    }
    // Gain-stage helpers used by the integration.
    syd::test::Checker chk;
    chk.expect (Amplifier::gainWord (64) == 0x200000, "Amplifier gain 64 = x1");
    chk.expect (Amplifier::gainWord (127) == 0x7fffff, "Amplifier gain 127");
    chk.expect ((XFade::gains (64) == std::array<Word, 2> { 0x400000, 0x400000 }), "XFade gains 64");
    chk.expect ((XFade::gains (127) == std::array<Word, 2> { 0, 0x7fffff }), "XFade gains 127");
    chk.expect ((XFade::gains (0) == std::array<Word, 2> { 0x7fffff, 0 }), "XFade gains 0");
    f += chk.failures;
    std::printf ("unit checks: %s\n", f == 0 ? "ok" : "FAILED");
    std::printf ("object sizes (bytes): Compressor %zu, Expander %zu, Amplifier %zu, FilterA %zu, FilterB %zu, "
                 "FilterC %zu, FilterD %zu, FilterE %zu, FilterF %zu, EqMid %zu, EqShelving %zu, VocalFilter %zu, "
                 "StereoChorus %zu, Phaser %zu, Overdrive %zu, Mixer3 %zu, Mixer8 %zu, XFade %zu, Pan %zu\n",
                 sizeof (Compressor), sizeof (Expander), sizeof (Amplifier), sizeof (FilterA), sizeof (FilterB),
                 sizeof (FilterC), sizeof (FilterD), sizeof (FilterE), sizeof (FilterF), sizeof (EqMid),
                 sizeof (EqShelving), sizeof (VocalFilter), sizeof (StereoChorus), sizeof (Phaser), sizeof (Overdrive),
                 sizeof (Mixer3), sizeof (Mixer8), sizeof (XFade), sizeof (Pan));
    return f;
}
} // namespace

int main()
{
    int failed = unitChecks();
    const auto cases = readCases();
    if (cases.empty())
    {
        std::printf ("FAIL: no cases in voice_output/cases.txt\n");
        return 1;
    }
    std::map<std::string, Totals> totals;
    for (const auto& c : cases)
        failed += runCase (c, totals);
    long samples = 0, words = 0, mism = 0;
    std::printf ("\n%-14s %6s %9s %9s %s\n", "module", "cases", "samples", "words", "mismatches");
    for (const auto& [m, t] : totals)
    {
        std::printf ("%-14s %6d %9ld %9ld %ld\n", m.c_str(), t.cases, t.samples, t.words, t.mismatches);
        samples += t.samples;
        words += t.words;
        mism += t.mismatches;
    }
    std::printf ("total: %zu cases, %ld samples, %ld output words, %ld mismatches\n", cases.size(), samples, words, mism);
    if (failed)
        std::printf ("%d check(s) FAILED\n", failed);
    return failed ? 1 : 0;
}
