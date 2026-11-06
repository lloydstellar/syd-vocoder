// Checks the carrier-side modules (oscillators, noise, control-rate modules, detectors)
// against the reference vectors in tests/vectors/carrier. Every output word must
// match exactly (0 LSB).
#include "core/control_modules.h"
#include "core/env_follower.h"
#include "core/noise.h"
#include "core/osc_a.h"
#include "core/oscillators.h"
#include "test_util.h"

#include <cstdio>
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
using Init = std::map<std::string, long long>;

// One module under test: parameters by the names used in the vectors, one row per step.
struct Adapter
{
    virtual ~Adapter() = default;
    virtual bool set (const std::string& name, int value) = 0; // false: unknown parameter
    virtual void step (long row, const Word* in, Word* out) = 0;
};

template <typename E>
using Names = std::map<std::string, E>;

template <typename E>
bool lookup (const Names<E>& names, const std::string& n, E& e)
{
    const auto it = names.find (n);
    if (it == names.end())
        return false;
    e = it->second;
    return true;
}

Word w (const Init& init, const char* key) { return static_cast<Word> (init.at (key)); }

// ---- oscillators -----------------------------------------------------------------------
struct OscAAdapter : Adapter
{
    using P = syd::OscA::Param;
    syd::OscA m;
    explicit OscAAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "coarse", P::coarse }, { "fine", P::fine }, { "kbt", P::kbt }, { "pw", P::pw },
                                      { "waveform", P::waveform }, { "pma1", P::pma1 }, { "pma2", P::pma2 }, { "fma", P::fma },
                                      { "pwma", P::pwma }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override
    {
        out[0] = m.processSample (in[0], in[1], in[2], in[3], in[4], in[5]);
        out[1] = m.slv();
    }
};

struct OscBAdapter : Adapter
{
    using P = syd::OscB::Param;
    syd::OscB m;
    explicit OscBAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "coarse", P::coarse }, { "fine", P::fine }, { "kbt", P::kbt }, { "waveform", P::waveform },
                                      { "pma1", P::pma1 }, { "pma2", P::pma2 }, { "fma", P::fma }, { "pwma", P::pwma }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long row, const Word* in, Word* out) override
    {
        if (row % 4 == 0)
            m.controlTick (in[0], in[1], in[2], in[3]);
        out[0] = m.processSample (in[4]);
        out[1] = m.slv();
    }
};

struct OscCAdapter : Adapter
{
    using P = syd::OscC::Param;
    syd::OscC m;
    explicit OscCAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "coarse", P::coarse }, { "fine", P::fine }, { "kbt", P::kbt },
                                      { "pma", P::pma }, { "fma", P::fma }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override
    {
        out[0] = m.processSample (in[0], in[1], in[2], in[3]);
        out[1] = m.slv();
    }
};

struct MasterOscAdapter : Adapter
{
    using P = syd::MasterOsc::Param;
    syd::MasterOsc m;
    explicit MasterOscAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "coarse", P::coarse }, { "fine", P::fine }, { "kbt", P::kbt }, { "pma1", P::pma1 }, { "pma2", P::pma2 } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.controlTick (in[0], in[1], in[2]); }
};

struct OscSlvCAdapter : Adapter
{
    using P = syd::OscSlvC::Param;
    syd::OscSlvC m;
    explicit OscSlvCAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "detune", P::detune }, { "fine", P::fine }, { "fma", P::fma }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.processSample (in[0], in[1]); }
};

struct OscSlvBAdapter : Adapter
{
    using P = syd::OscSlvB::Param;
    syd::OscSlvB m;
    explicit OscSlvBAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "detune", P::detune }, { "fine", P::fine }, { "pw", P::pw }, { "pwma", P::pwma }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.processSample (in[0], in[1]); }
};

struct OscSlvFMAdapter : Adapter
{
    using P = syd::OscSlvFM::Param;
    syd::OscSlvFM m;
    explicit OscSlvFMAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "detune", P::detune }, { "fine", P::fine }, { "oct3", P::oct3 }, { "fmb", P::fmb }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.processSample (in[0], in[1], in[2]); }
};

struct SpectralOscAdapter : Adapter
{
    using P = syd::SpectralOsc::Param;
    syd::SpectralOsc m;
    explicit SpectralOscAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "coarse", P::coarse }, { "fine", P::fine }, { "shape", P::shape }, { "partials", P::partials },
                                      { "pma1", P::pma1 }, { "pma2", P::pma2 }, { "fma", P::fma }, { "shape_ma", P::shapeMa },
                                      { "kbt", P::kbt }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long row, const Word* in, Word* out) override
    {
        if (row % 4 == 0)
            m.controlTick (in[0], in[1], in[2], in[3]);
        out[0] = m.processSample (in[4]);
        out[1] = m.slv();
    }
};

struct OscSineBankAdapter : Adapter
{
    using P = syd::OscSineBank::Param;
    syd::OscSineBank m;
    explicit OscSineBankAdapter (const Init& i)
    {
        Word ph[6];
        for (int k = 0; k < 6; ++k)
            ph[k] = w (i, ("phase" + std::to_string (k + 1)).c_str());
        m.reset (ph);
    }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "detune", P::detune }, { "fine", P::fine }, { "level", P::level }, { "mute", P::mute } };
        if (n.empty() || n.back() < '1' || n.back() > '6')
            return false;
        P p;
        if (! lookup (names, n.substr (0, n.size() - 1), p))
            return false;
        m.setParam (p, n.back() - '1', v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.processSample (in[0], in[1], in[2], in + 3); }
};

struct NoiseAdapter : Adapter
{
    syd::Noise m;
    explicit NoiseAdapter (const Init& i) { m.reset (static_cast<uint32_t> (i.at ("seed"))); }
    bool set (const std::string& n, int v) override
    {
        if (n != "color")
            return false;
        m.setColor (v);
        return true;
    }
    void step (long, const Word*, Word* out) override { out[0] = m.processSample(); }
};

// ---- control-rate modules --------------------------------------------------------------
struct LfoAAdapter : Adapter
{
    using P = syd::LfoA::Param;
    syd::LfoA m;
    explicit LfoAAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "rate", P::rate }, { "range", P::range }, { "waveform", P::waveform }, { "rate_mod", P::rateMod },
                                      { "mono", P::mono }, { "kbt", P::kbt }, { "phase", P::phase }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override
    {
        out[0] = m.tick (in[0], in[1], in[2]);
        out[1] = m.slv();
    }
};

struct LfoCAdapter : Adapter
{
    using P = syd::LfoC::Param;
    syd::LfoC m;
    explicit LfoCAdapter (const Init& i) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "rate", P::rate }, { "range", P::range }, { "waveform", P::waveform },
                                      { "rate_mod", P::rateMod }, { "mono", P::mono }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override
    {
        out[0] = m.tick (in[0]);
        out[1] = m.slv();
    }
};

struct LfoSlaveAdapter : Adapter
{
    using P = syd::LfoSlave::Param;
    syd::LfoSlave m;
    explicit LfoSlaveAdapter (const Init& i) : m (static_cast<syd::LfoSlave::Kind> (i.at ("kind"))) { m.reset (w (i, "phase")); }
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "rate", P::rate }, { "phase", P::phase }, { "waveform", P::waveform }, { "mono", P::mono }, { "mute", P::mute } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0], in[1]); }
};

template <typename M>
struct TimeAdapter : Adapter
{
    M m;
    explicit TimeAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        if (n != "time")
            return false;
        m.setTime (v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0], in[1]); }
};

struct AdEnvAdapter : Adapter
{
    using P = syd::AdEnv::Param;
    syd::AdEnv m;
    explicit AdEnvAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "attack", P::attack }, { "decay", P::decay }, { "gate", P::gate } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0], in[1]); }
};

struct ControlMixerAdapter : Adapter
{
    using P = syd::ControlMixer::Param;
    syd::ControlMixer m;
    explicit ControlMixerAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        static const Names<P> names { { "inv1", P::inv1 }, { "level1", P::level1 }, { "inv2", P::inv2 }, { "level2", P::level2 }, { "mode", P::mode } };
        P p;
        if (! lookup (names, n, p))
            return false;
        m.setParam (p, v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0], in[1]); }
};

struct ClkDivAdapter : Adapter
{
    syd::ClkDiv m;
    explicit ClkDivAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        if (n != "divider")
            return false;
        m.setDivider (v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0], in[1]); }
};

struct RndPulsGenAdapter : Adapter
{
    syd::RndPulsGen m;
    explicit RndPulsGenAdapter (const Init& i) { m.reset (static_cast<uint32_t> (i.at ("seed"))); }
    bool set (const std::string& n, int v) override
    {
        if (n != "density")
            return false;
        m.setDensity (v);
        return true;
    }
    void step (long, const Word*, Word* out) override { out[0] = m.tick(); }
};

struct PartialGenAdapter : Adapter
{
    syd::PartialGen m;
    explicit PartialGenAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        if (n != "range")
            return false;
        m.setRange (v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0]); }
};

struct ConstantAdapter : Adapter
{
    explicit ConstantAdapter (const Init&) {}
    bool set (const std::string&, int) override { return false; }
    void step (long, const Word* in, Word* out) override { out[0] = syd::Constant::value (in[0], in[1] != 0); }
};

// ---- detectors -------------------------------------------------------------------------
struct EnvFollowerAdapter : Adapter
{
    syd::EnvFollower m;
    explicit EnvFollowerAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        if (n == "Attack")
            m.setAttack (v);
        else if (n == "Release")
            m.setRelease (v);
        else
            return false;
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.processSample (in[0]); }
};

struct SmoothAdapter : Adapter
{
    syd::Smooth m;
    explicit SmoothAdapter (const Init&) {}
    bool set (const std::string& n, int v) override
    {
        if (n != "Time")
            return false;
        m.setTime (v);
        return true;
    }
    void step (long, const Word* in, Word* out) override { out[0] = m.tick (in[0]); }
};

struct CompareABAdapter : Adapter
{
    explicit CompareABAdapter (const Init&) {}
    bool set (const std::string&, int) override { return false; }
    void step (long, const Word* in, Word* out) override { out[0] = syd::CompareAB::tick (in[0], in[1]); }
};

std::unique_ptr<Adapter> make (const std::string& module, const Init& init)
{
    if (module == "OscA") return std::make_unique<OscAAdapter> (init);
    if (module == "OscB") return std::make_unique<OscBAdapter> (init);
    if (module == "OscC") return std::make_unique<OscCAdapter> (init);
    if (module == "MasterOsc") return std::make_unique<MasterOscAdapter> (init);
    if (module == "OscSlvC") return std::make_unique<OscSlvCAdapter> (init);
    if (module == "OscSlvB") return std::make_unique<OscSlvBAdapter> (init);
    if (module == "OscSlvFM") return std::make_unique<OscSlvFMAdapter> (init);
    if (module == "SpectralOsc") return std::make_unique<SpectralOscAdapter> (init);
    if (module == "OscSineBank") return std::make_unique<OscSineBankAdapter> (init);
    if (module == "Noise") return std::make_unique<NoiseAdapter> (init);
    if (module == "LfoA") return std::make_unique<LfoAAdapter> (init);
    if (module == "LfoC") return std::make_unique<LfoCAdapter> (init);
    if (module == "LfoSlave") return std::make_unique<LfoSlaveAdapter> (init);
    if (module == "PortamentoA") return std::make_unique<TimeAdapter<syd::PortamentoA>> (init);
    if (module == "PortamentoB") return std::make_unique<TimeAdapter<syd::PortamentoB>> (init);
    if (module == "AdEnv") return std::make_unique<AdEnvAdapter> (init);
    if (module == "ControlMixer") return std::make_unique<ControlMixerAdapter> (init);
    if (module == "ClkDiv") return std::make_unique<ClkDivAdapter> (init);
    if (module == "RndPulsGen") return std::make_unique<RndPulsGenAdapter> (init);
    if (module == "PartialGen") return std::make_unique<PartialGenAdapter> (init);
    if (module == "Constant") return std::make_unique<ConstantAdapter> (init);
    if (module == "EnvFollower") return std::make_unique<EnvFollowerAdapter> (init);
    if (module == "Smooth") return std::make_unique<SmoothAdapter> (init);
    if (module == "CompareAB") return std::make_unique<CompareABAdapter> (init);
    return nullptr;
}

struct Case
{
    std::string name, module;
    long rows = 0;
    std::vector<std::string> in, out;
    Init init;
    std::multimap<long, std::pair<std::string, int>> sets;
};

std::vector<std::string> words (std::istringstream& s)
{
    std::vector<std::string> r;
    for (std::string t; s >> t;)
        r.push_back (t);
    return r;
}

// Runs one case. Returns the number of differing output words (or 1 on a format error).
long runCase (const Case& c)
{
    const auto data = readFile (std::string (SYD_VECTOR_DIR) + "/carrier/" + c.name + ".bin");
    const std::size_t nin = c.in.size(), nout = c.out.size(), cols = nin + nout;
    if (data.size() != 3 * cols * static_cast<std::size_t> (c.rows))
    {
        std::printf ("FAIL %s: wrong file size\n", c.name.c_str());
        return 1;
    }
    auto m = make (c.module, c.init);
    if (! m)
    {
        std::printf ("FAIL %s: unknown module %s\n", c.name.c_str(), c.module.c_str());
        return 1;
    }
    std::vector<Word> in (nin + 1), got (nout), want (nout);
    long mismatches = 0;
    for (long row = 0; row < c.rows; ++row)
    {
        const auto range = c.sets.equal_range (row);
        for (auto it = range.first; it != range.second; ++it)
            if (! m->set (it->second.first, it->second.second))
            {
                std::printf ("FAIL %s: unknown parameter %s\n", c.name.c_str(), it->second.first.c_str());
                return 1;
            }
        const unsigned char* p = &data[3 * cols * static_cast<std::size_t> (row)];
        for (std::size_t k = 0; k < nin; ++k)
            in[k] = read24 (p + 3 * k);
        for (std::size_t k = 0; k < nout; ++k)
            want[k] = read24 (p + 3 * (nin + k));
        m->step (row, in.data(), got.data());
        for (std::size_t k = 0; k < nout; ++k)
            if (got[k] != want[k] && mismatches++ == 0)
                std::printf ("FAIL %s: first difference at row %ld, output %s: got %d, expected %d\n", c.name.c_str(), row,
                             c.out[k].c_str(), got[k], want[k]);
    }
    return mismatches;
}
} // namespace

int main()
{
    const auto raw = readFile (std::string (SYD_VECTOR_DIR) + "/carrier/cases.txt");
    std::istringstream file (std::string (reinterpret_cast<const char*> (raw.data()), raw.size()));
    int failed = 0, cases = 0;
    long total = 0;
    Case c;
    for (std::string line; std::getline (file, line);)
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream s (line);
        std::string op;
        s >> op;
        if (op == "case")
        {
            c = Case {};
            s >> c.name >> c.module >> c.rows;
        }
        else if (op == "in")
            c.in = words (s);
        else if (op == "out")
            c.out = words (s);
        else if (op == "init")
        {
            for (std::string k; s >> k;)
                s >> c.init[k];
        }
        else if (op == "set")
        {
            long at = 0;
            s >> at;
            std::string k;
            int v = 0;
            while (s >> k >> v)
                c.sets.emplace (at, std::make_pair (k, v));
        }
        else if (op == "end")
        {
            const long bad = runCase (c);
            std::printf ("%-32s %-12s %7ld rows  %s", c.name.c_str(), c.module.c_str(), c.rows, bad == 0 ? "ok" : "MISMATCH");
            if (bad)
                std::printf (" (%ld differing words)", bad);
            std::printf ("\n");
            failed += bad != 0;
            total += c.rows;
            ++cases;
        }
    }
    std::printf ("%d cases, %ld rows, %d failed\n", cases, total, failed);
    return cases == 0 || failed ? 1 : 0;
}
