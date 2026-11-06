// Presets: the Nord's knob and morph laws, loading every file in presets/, and the render
// check: each shipped preset, loaded with syd::Preset and played through syd::Chain with
// knob, Morph, aftertouch and CC moves, must give the words of an independent reference
// implementation at 0 LSB. Vectors: tests/vectors/presets/cases.txt.
// The presets with a fixture in tests/preset_fixtures.h (values transcribed from the .pch
// netlists by hand) must hold exactly that patch.
#include "core/chain.h"
#include "core/morph_tables.h"
#include "core/preset.h"
#include "preset_fixtures.h"
#include "test_util.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using syd::test::readFile;

namespace
{
int failures = 0;

void expect (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL: %s\n", what.c_str());
        ++failures;
    }
}

std::string readText (const std::filesystem::path& p)
{
    const auto b = readFile (p.string());
    return { b.begin(), b.end() };
}

void lawTests()
{
    using syd::knobValue;
    // Knob law: v = ((max + 1) k) >> 7, full range.
    for (int k = 0; k < 128; ++k)
        expect (knobValue (k, 0, 127) == k, "knob over 0..127 is the identity");
    expect (knobValue (127, 0, 42) == 42 && knobValue (126, 0, 42) == 42 && knobValue (64, 0, 42) == 21,
            "knob over 0..42");
    expect (knobValue (63, 0, 1) == 0 && knobValue (64, 0, 1) == 1, "switch at 64");
    expect (knobValue (31, 0, 3) == 0 && knobValue (32, 0, 3) == 1 && knobValue (64, 0, 3) == 2
                && knobValue (96, 0, 3) == 3,
            "selector 0..3 at 32, 64, 96");

    // Morph cases with known results.
    using L = syd::Preset::MorphLaw;
    const auto& curve = syd::morph_tables::kLevelCurve32;
    expect (syd::morphWord (L::lin16, 0, 50, 48) == 0x12C000, "cylon vocoder: OscA PW mod 0 + 50 at 48");
    expect (syd::morphWord (L::lin16, 0, 48, 50) == 0x12C000, "OscA PW mod 0 + 48 at 50");
    expect (syd::morphWord (L::tab32, 0, 49, 92) == curve[1135] && curve[1135] == 0x00FFD6,
            "VC_WanVocoder2: MasterOsc pitch mod 0 + 49 at 92 = index 1135");
    expect (syd::morphWord (L::linPw, 0, 127, 16) == -0x0C0000, "unvoiced: OscSlvB PW 0 + 127 at 16");
    expect (syd::morphWord (L::tab32, 0, 48, 50) == curve[604], "TAB32 0 + 48 at 50 = index 604");
    const int at[6] = { 1, 32, 64, 96, 126, 127 }, idx[6] = { 11, 370, 741, 1112, 1460, 1472 };
    for (int i = 0; i < 6; ++i)
        expect (syd::morphWord (L::tab32, 0, 46, at[i]) == curve[idx[i]], "Vocoder 2: pitch mod 0 + 46 by aftertouch");
    expect (syd::morphWord (L::lin16, 10, 30, 127) == 40 << 16, "LIN at 127 reaches the end exactly");
    expect (syd::morphWord (L::lin16, 10, 30, 0) == 10 << 16, "LIN at 0 is the base");
    expect (syd::morphWord (L::lin16, 40, -30, 64) == (40 << 16) - (15 << 16), "LIN downwards");
    expect (syd::morphStep (0, 127, 127, 127) == 127 && syd::morphStep (2, -5, 127, 3) == 0, "STEP ends and clamp");
    // DETUNE: HarmonySisters' OscSlvB 64/64, Detune -12.
    expect (syd::morphDetuneIndex (64, 64, -12, 0, 127) == 52 * 128 + 64 && syd::morphDetuneIndex (64, 64, -12, 0, 0) == 8256
                && syd::morphDetuneIndex (64, 64, -12, 0, 64) == 8256 - 12 * 64
                && syd::morphDetuneIndex (64, 64, -12, 0, 13) == 8256 - 156,
            "DETUNE: one index 128 coarse + fine");
    expect (syd::morphDetuneIndex (64, 100, 1, 50, 64) == 8292 + ((64 * (65 * 128 + 127 - 8292)) >> 7),
            "DETUNE: the fine target clamps at 127 and carries into coarse");
    expect (syd::morphStep (0, 1, 63, 1) == 0 && syd::morphStep (0, 1, 64, 1) == 1, "STEP switch");
}

// Every preset file parses; the shipped ones are listed in shipped.txt.
std::vector<std::string> loadAll (std::vector<std::unique_ptr<syd::Preset>>& shipped)
{
    const std::filesystem::path dir (SYD_PRESET_DIR);
    std::vector<std::string> ids;
    std::istringstream list (readText (dir / "shipped.txt"));
    for (std::string line; std::getline (list, line);)
        if (! line.empty() && line[0] != '#')
            ids.push_back (line);
    expect (! ids.empty(), "shipped.txt lists presets");

    int files = 0;
    for (const auto& e : std::filesystem::directory_iterator (dir))
    {
        if (e.path().extension() != ".json")
            continue;
        ++files;
        syd::Preset p;
        std::string err;
        const bool ok = syd::parsePreset (readText (e.path()), p, err);
        const bool isShipped = std::find (ids.begin(), ids.end(), e.path().stem().string()) != ids.end();
        // A preset that cannot ship yet may refer to patch fields that do not exist.
        if (isShipped)
            expect (ok, e.path().filename().string() + ": " + err);
        if (ok)
        {
            expect (p.id == e.path().stem().string(), p.id + ": id matches the file name");
            // At the stored control values the patch is the base patch plus morph words.
            auto made = syd::makePatch (p, syd::presetControls (p));
            made.morphWords = p.base.morphWords;
            bool sameExceptMorph = true;
            for (int t = 0; t < p.morph.count; ++t)
            {
                const auto& tg = p.morph.targets[static_cast<std::size_t> (t)];
                if (tg.law == syd::Preset::MorphLaw::step || tg.law == syd::Preset::MorphLaw::tab1)
                    *syd::patchValue (made, tg.index) = *syd::patchValue (p.base, tg.index);
            }
            sameExceptMorph = made == p.base;
            expect (sameExceptMorph, p.id + ": stored knob positions give the stored values");
        }
    }
    for (const auto& id : ids)
    {
        auto p = std::make_unique<syd::Preset>();
        std::string err;
        if (! syd::parsePreset (readText (dir / (id + ".json")), *p, err))
            continue;
        shipped.push_back (std::move (p));
    }
    std::printf ("%d preset files, %zu shipped\n", files, ids.size());
    return ids;
}

// Bad input is refused with a message, not a crash.
void parserTests()
{
    syd::Preset p;
    std::string err;
    expect (! syd::parsePreset ("", p, err) && ! err.empty(), "empty file refused");
    expect (! syd::parsePreset ("{\"format\": \"syd-preset 1\"", p, err), "truncated file refused");
    expect (! syd::parsePreset ("[1, 2, 3]", p, err), "not an object");
    expect (! syd::parsePreset ("{\"format\": \"other\"}", p, err), "other format refused");
    const std::string tail = R"(, "synthesis": "per voice", "carrier": "internal", "voices": {"default": 1},
        "knobs": [], "morph": {"label": "Morph", "value": 0, "midi": "none", "targets": []}})";
    expect (! syd::parsePreset (R"({"format": "syd-preset 1", "id": "x", "name": "x", "credit": "x", "status": "x",
        "blocks": [{"fields": {"no.such.field": 1}}])" + tail, p, err), "unknown field refused");
    expect (! syd::parsePreset (R"({"format": "syd-preset 1", "id": "x", "name": "x", "credit": "x", "status": "x",
        "blocks": [{"fields": {"voc.level": 90}}])" + tail, p, err), "seven knobs required");
    // Level trims: both or neither, within range.
    const std::string head = R"({"format": "syd-preset 1", "id": "x", "name": "x", "credit": "x", "status": "x",
        "blocks": [], )";
    const std::string rest = R"("synthesis": "per voice", "carrier": "internal", "voices": {"default": 1},
        "knobs": [], "morph": {"label": "Morph", "value": 0, "midi": "none", "targets": []}})";
    expect (! syd::parsePreset (head + R"("inputTrimDb": 1.0, )" + rest, p, err)
                && err.find ("together") != std::string::npos,
            "one level trim alone refused");
    expect (! syd::parsePreset (head + R"("inputTrimDb": 30.0, "outputTrimDb": 0.0, )" + rest, p, err)
                && err == "bad level trim",
            "level trim out of range refused");
    expect (! syd::parsePreset (head + R"("inputTrimDb": 0.0, "outputTrimDb": "loud", )" + rest, p, err)
                && err == "bad level trim",
            "non-numeric level trim refused");
}

// The converted patch of every preset with a fixture equals the fixture, field by field.
// A sidechain preset also carries the converter's fallback synth for CARRIER = INT
// (written by the preset converter), which is not part of the Nord patch.
void fixtureTests()
{
    const std::filesystem::path dir (SYD_PRESET_DIR);
    int checked = 0;
    for (const auto& e : std::filesystem::directory_iterator (dir))
    {
        if (e.path().extension() != ".json")
            continue;
        const auto id = e.path().stem().string();
        const auto fixture = syd::fixtures::fixtureForPreset (id);
        if (fixture == nullptr)
            continue;
        syd::Preset p;
        std::string err;
        if (! syd::parsePreset (readText (e.path()), p, err))
        {
            expect (false, id + ": " + err);
            continue;
        }
        syd::Patch want = fixture();
        if (p.sidechainCarrier)
            for (const auto& [k, v] : { std::pair { "osc1.type", "2" }, { "osc1.wave", "2" }, { "vca.on", "1" },
                                        { "vca.shape", "0" }, { "vca.attack", "23" }, { "vca.decay", "77" },
                                        { "vca.sustain", "127" }, { "vca.release", "51" } })
                syd::setPatchField (want, k, v);
        const syd::Patch& got = p.base;
        for (const auto name : syd::patchFieldNames())
        {
            const std::string n (name);
            const int idx = syd::patchValueIndex (n);
            for (int k = 0; k < (idx >= 0 ? 1 : syd::GainStage::maxStages); ++k)
            {
                const int i = idx >= 0 ? idx : syd::patchValueIndex (n + "[" + std::to_string (k) + "]");
                const int* a = syd::patchValue (got, i);
                const int* b = syd::patchValue (want, i);
                if ((a == nullptr) != (b == nullptr) || (a != nullptr && *a != *b))
                    expect (false, id + ": field " + n + (idx >= 0 ? "" : "[" + std::to_string (k) + "]") + " is "
                                       + (a ? std::to_string (*a) : "unset") + ", the fixture has "
                                       + (b ? std::to_string (*b) : "unset"));
            }
        }
        expect (got == want, id + ": converted patch equals tests/preset_fixtures.h");
        ++checked;
    }
    std::printf ("%d presets equal their fixtures\n", checked);
    expect (checked >= 11, "every preset with a fixture was found");
}

struct Event
{
    long at = 0;
    std::string op;
    int a = 0, b = 0;
};

struct Case
{
    std::string id;
    long n = 0, checkpoint = 0;
    uint32_t seed = 0;
    std::vector<Event> events;
    std::vector<uint64_t> sums;
    uint64_t hash = 0;
};

std::vector<Case> readCases (const std::string& path)
{
    std::vector<Case> cases;
    std::istringstream all (readText (path));
    for (std::string line; std::getline (all, line);)
    {
        std::istringstream s (line);
        std::string op;
        s >> op;
        if (op == "case")
        {
            Case c;
            s >> c.id >> c.n >> c.seed >> c.checkpoint;
            cases.push_back (c);
        }
        else if (op == "ev" && ! cases.empty())
        {
            Event e;
            s >> e.at >> e.op >> e.a;
            if (e.op == "knob" || e.op == "cc")
                s >> e.b;
            cases.back().events.push_back (e);
        }
        else if (op == "sums" && ! cases.empty())
            for (std::string h; s >> h;)
                cases.back().sums.push_back (std::stoull (h, nullptr, 16));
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

bool render (const Case& c, const syd::Preset& p, const std::vector<unsigned char>& input)
{
    if (static_cast<long> (input.size()) < 4 * c.n)
    {
        expect (false, c.id + ": input too short");
        return false;
    }
    auto ctl = syd::presetControls (p);
    auto chain = std::make_unique<syd::Chain>();
    chain->setPatch (syd::makePatch (p, ctl));
    chain->reset (c.seed);
    std::size_t next = 0, sum = 0;
    long firstBad = -1;
    Fnv h;
    for (long i = 0; i < c.n; ++i)
    {
        bool changed = false;
        for (; next < c.events.size() && c.events[next].at == i; ++next)
        {
            const auto& e = c.events[next];
            if (e.op == "on")
                chain->noteOn (e.a);
            else if (e.op == "off")
                chain->noteOff (e.a);
            else if (e.op == "knob")
            {
                ctl.knobs[static_cast<std::size_t> (e.a)] = e.b;
                changed = true;
            }
            else if (e.op == "morph")
            {
                ctl.morph = e.a;
                changed = true;
            }
            else if (e.op == "at" || e.op == "cc")
            {
                const uint8_t msg[3] = { static_cast<uint8_t> (e.op == "at" ? 0xd0 : 0xb0),
                                         static_cast<uint8_t> (e.op == "at" ? e.a : e.a),
                                         static_cast<uint8_t> (e.op == "at" ? 0 : e.b) };
                changed |= syd::morphFromMidi (p, msg, e.op == "at" ? 2 : 3, ctl.morph);
            }
        }
        if (changed)
            chain->setPatch (syd::makePatch (p, ctl));
        const unsigned char* in = &input[static_cast<std::size_t> (4 * i)];
        const int32_t l = static_cast<int16_t> (in[0] | (in[1] << 8)) * 256;
        const int32_t r = static_cast<int16_t> (in[2] | (in[3] << 8)) * 256;
        const auto y = chain->processSample (l, r);
        h.word (y.left);
        h.word (y.right);
        if ((i + 1) % c.checkpoint == 0)
        {
            if (sum < c.sums.size() && c.sums[sum] != h.h && firstBad < 0)
                firstBad = i + 1 - c.checkpoint;
            ++sum;
        }
    }
    const bool ok = h.h == c.hash && firstBad < 0 && sum == c.sums.size() && next == c.events.size();
    if (firstBad >= 0)
        std::printf ("%-20s MISMATCH, first difference in samples %ld..%ld\n", c.id.c_str(), firstBad,
                     firstBad + c.checkpoint - 1);
    else
        std::printf ("%-20s %6ld samples  %s\n", c.id.c_str(), c.n, ok ? "ok" : "MISMATCH");
    return ok;
}
} // namespace

int main()
{
    lawTests();
    parserTests();
    fixtureTests();
    std::vector<std::unique_ptr<syd::Preset>> shipped;
    const auto ids = loadAll (shipped);

    const auto input = readFile (std::string (SYD_VECTOR_DIR) + "/chain/input.bin");
    const auto cases = readCases (std::string (SYD_VECTOR_DIR) + "/presets/cases.txt");
    std::set<std::string> rendered;
    for (const auto& c : cases)
    {
        const syd::Preset* p = nullptr;
        for (const auto& s : shipped)
            if (s->id == c.id)
                p = s.get();
        expect (p != nullptr, c.id + ": rendered preset is shipped and loads");
        if (p != nullptr)
            expect (render (c, *p, input), c.id + ": render equals the reference");
        rendered.insert (c.id);
    }
    for (const auto& id : ids)
        expect (rendered.count (id) == 1, id + ": shipped preset has a render vector");

    // CC 121 (reset all controllers) sets a Morph on a CC to 0, as the Nord does;
    // a Morph on aftertouch is not a controller and stays.
    for (const auto& s : shipped)
    {
        const uint8_t reset[3] = { 0xb0, 121, 0 };
        int m = 77;
        const bool got = syd::morphFromMidi (*s, reset, 3, m);
        if (s->morphMidi == syd::Preset::MorphMidi::cc)
            expect (got && m == 0, s->id + ": CC 121 sets the Morph CC to 0");
        else
            expect (! got && m == 77, s->id + ": CC 121 leaves a Morph without a CC");
    }
    std::printf ("%zu render cases, %d failures\n", cases.size(), failures);
    return failures == 0 ? 0 : 1;
}
