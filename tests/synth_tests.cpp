// Checks syd::OscA, syd::Adsr, syd::CarrierSynth and syd::Chain against vectors
// in tests/vectors (osc_a, adsr, synth). Every value must match exactly (0 LSB). Also
// tests the voice allocation, which has no reference vectors.
#include "core/adsr.h"
#include "core/carrier_synth.h"
#include "core/osc_a.h"
#include "core/chain.h"
#include <memory>
#include "test_util.h"

#include <array>
#include <cstdio>
#include <map>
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

std::vector<std::string> readLines (const std::string& path)
{
    std::vector<std::string> lines;
    std::istringstream s (std::string (reinterpret_cast<const char*> (readFile (path).data()), readFile (path).size()));
    for (std::string l; std::getline (s, l);)
        if (! l.empty() && l[0] != '#')
            lines.push_back (l);
    return lines;
}

void report (const std::string& name, long n, long mismatches, const char* unit)
{
    std::printf ("%-32s %7ld %s  %s", name.c_str(), n, unit, mismatches == 0 ? "ok" : "MISMATCH");
    if (mismatches)
        std::printf (" (%ld differing)", mismatches);
    std::printf ("\n");
}

// ---- OscA ----------------------------------------------------------------------------
int testOscA (long& total)
{
    int failed = 0;
    const auto lines = readLines (std::string (SYD_VECTOR_DIR) + "/osc_a/cases.txt");
    for (const auto& l : lines)
    {
        std::istringstream s (l);
        std::string op, name;
        long n = 0;
        int coarse = 0, fine = 0, kbt = 0, phase = 0;
        s >> op >> name >> n >> coarse >> fine >> kbt >> phase;
        if (op != "case")
            continue;
        const auto data = readFile (std::string (SYD_VECTOR_DIR) + "/osc_a/" + name + ".bin");
        if (static_cast<long> (data.size()) != 6 * n)
        {
            std::printf ("FAIL %s: wrong file size\n", name.c_str());
            ++failed;
            continue;
        }
        syd::OscA osc;
        osc.setParams (coarse, fine, kbt);
        osc.reset (phase);
        long mismatches = 0;
        for (long i = 0; i < n; ++i)
        {
            const Word note = read24 (&data[static_cast<std::size_t> (6 * i)]);
            const Word want = read24 (&data[static_cast<std::size_t> (6 * i + 3)]);
            const Word got = osc.processSample (note);
            if (got != want && mismatches++ == 0)
                std::printf ("FAIL %s: first difference at sample %ld: got %d, expected %d\n", name.c_str(), i, got, want);
        }
        report (name, n, mismatches, "samples");
        total += n;
        failed += mismatches != 0;
    }
    return lines.empty() ? 1 : failed;
}

// ---- ADSR ----------------------------------------------------------------------------
int testAdsr (long& total)
{
    int failed = 0;
    const auto lines = readLines (std::string (SYD_VECTOR_DIR) + "/adsr/cases.txt");
    std::string name;
    long n = 0;
    std::map<long, std::array<int, 6>> sets;
    for (const auto& l : lines)
    {
        std::istringstream s (l);
        std::string op;
        s >> op;
        if (op == "case")
        {
            s >> name >> n;
            sets.clear();
        }
        else if (op == "set")
        {
            long at = 0;
            std::array<int, 6> p {};
            s >> at;
            for (auto& v : p)
                s >> v;
            sets[at] = p;
        }
        else if (op == "end")
        {
            const auto data = readFile (std::string (SYD_VECTOR_DIR) + "/adsr/" + name + ".bin");
            if (static_cast<long> (data.size()) != 12 * n)
            {
                std::printf ("FAIL %s: wrong file size\n", name.c_str());
                ++failed;
                continue;
            }
            syd::Adsr env;
            long mismatches = 0;
            for (long i = 0; i < n; ++i)
            {
                if (auto e = sets.find (i); e != sets.end())
                {
                    const auto& p = e->second;
                    env.setParams (static_cast<syd::Adsr::Shape> (p[0]), p[1], p[2], p[3], p[4], p[5] != 0);
                }
                const unsigned char* d = &data[static_cast<std::size_t> (12 * i)];
                const Word got = env.tick (read24 (d), read24 (d + 3), read24 (d + 6));
                const Word want = read24 (d + 9);
                if (got != want && mismatches++ == 0)
                    std::printf ("FAIL %s: first difference at tick %ld: got %d, expected %d\n", name.c_str(), i, got, want);
            }
            report (name, n, mismatches, "ticks  ");
            total += n;
            failed += mismatches != 0;
        }
    }
    return lines.empty() ? 1 : failed;
}

// ---- Carrier synth and island chain ---------------------------------------------------
struct SynthEvent
{
    std::string op;
    int a = 0, b = 0;
};

int testSynth (long& total)
{
    int failed = 0;
    const auto lines = readLines (std::string (SYD_VECTOR_DIR) + "/synth/cases.txt");
    std::string name, kind;
    long n = 0;
    uint32_t seed = 0;
    int voices = 0;
    std::array<int, 10> params {};
    int vocLevel = 64, emphasis = 1, outLevel = 100;
    std::array<int, 16> bands {};
    std::multimap<long, SynthEvent> events;
    for (const auto& l : lines)
    {
        std::istringstream s (l);
        std::string op;
        s >> op;
        if (op == "case")
        {
            s >> name >> n >> kind >> seed >> voices;
            events.clear();
        }
        else if (op == "params")
            for (auto& v : params)
                s >> v;
        else if (op == "vocoder")
        {
            s >> vocLevel >> emphasis >> outLevel;
            for (auto& b : bands)
                s >> b;
        }
        else if (op == "ev")
        {
            long at = 0;
            SynthEvent e;
            s >> at >> e.op >> e.a >> e.b;
            events.emplace (at, e);
        }
        else if (op == "end")
        {
            const auto data = readFile (std::string (SYD_VECTOR_DIR) + "/synth/" + name + ".bin");
            if (static_cast<long> (data.size()) != 6 * n)
            {
                std::printf ("FAIL %s: wrong file size\n", name.c_str());
                ++failed;
                continue;
            }
            syd::CarrierSynth synth;
            syd::CarrierSynth::Params p;
            p.coarse = params[0];
            p.fine = params[1];
            p.kbt = params[2];
            p.shape = static_cast<syd::Adsr::Shape> (params[3]);
            p.attack = params[4];
            p.decay = params[5];
            p.sustain = params[6];
            p.release = params[7];
            p.voiceLevel = params[8];
            p.plus6 = params[9] != 0;
            synth.setParams (p);
            synth.setNumVoices (voices);
            const bool isChain = kind == "chain";
            // Chain cases run through syd::Chain with the equivalent patch: shared
            // synthesis, OscA saw direct into the ADSR VCA, no other block.
            auto chain = std::make_unique<syd::Chain>();
            syd::Patch cp;
            cp.archSynthesis = syd::pv::synthShared;
            cp.midiVoices = voices;
            cp.osc1.coarse = p.coarse;
            cp.osc1.fine = p.fine;
            cp.osc1.kbt = p.kbt;
            cp.vca = syd::EnvParams { params[3], p.attack, p.decay, p.sustain, p.release, 0 };
            cp.voiceOutLevel = p.voiceLevel;
            cp.voicePlus6 = p.plus6 ? 1 : 0;
            cp.vocLevel = vocLevel;
            cp.vocEmphasis = emphasis;
            cp.vocBands = bands;
            cp.outLevel = outLevel;
            chain->setPatch (cp);
            chain->reset (seed);
            synth.reset (seed);
            auto& alloc = chain->voices();
            long mismatches = 0;
            for (long i = 0; i < n; ++i)
            {
                auto [lo, hi] = events.equal_range (i);
                for (auto e = lo; e != hi; ++e)
                {
                    const auto& ev = e->second;
                    if (ev.op == "start") (isChain ? alloc.startVoice (ev.a, ev.b) : synth.startVoice (ev.a, ev.b));
                    else if (ev.op == "retrig") (isChain ? alloc.retriggerVoice (ev.a, ev.b) : synth.retriggerVoice (ev.a, ev.b));
                    else if (ev.op == "release") (isChain ? alloc.releaseVoice (ev.a) : synth.releaseVoice (ev.a));
                    else if (ev.op == "bend") (isChain ? alloc.setBendOffset (ev.a) : synth.setBendOffset (ev.a));
                }
                const unsigned char* d = &data[static_cast<std::size_t> (6 * i)];
                const Word want = read24 (d + 3);
                Word got = 0;
                if (isChain)
                {
                    const auto y = chain->processSample (read24 (d), 0);
                    got = y.left;
                    if (y.right != y.left && mismatches++ == 0)
                        std::printf ("FAIL %s: left and right differ at sample %ld\n", name.c_str(), i);
                }
                else
                    got = synth.processSample();
                if (got != want && mismatches++ == 0)
                    std::printf ("FAIL %s: first difference at sample %ld: got %d, expected %d\n", name.c_str(), i, got, want);
            }
            report (name, n, mismatches, "samples");
            total += n;
            failed += mismatches != 0;
        }
    }
    return lines.empty() ? 1 : failed;
}

// ---- Voice allocation (no reference vectors) ------------------------------------------
int testAllocation()
{
    syd::test::Checker c;
    syd::CarrierSynth s;
    c.expect (s.numVoices() == 4, "default 4 voices");

    // The Nord's allocation rules. Poly: the free voices in the order of a
    // patch load (1, 2, .., N-1, 0), then the oldest note is stolen.
    s.noteOn (60);
    s.noteOn (64);
    s.noteOn (67);
    s.noteOn (71);
    c.expect (s.voiceKey (1) == 60 && s.voiceKey (2) == 64 && s.voiceKey (3) == 67 && s.voiceKey (0) == 71,
              "four notes on voices 1, 2, 3, 0");
    s.noteOn (74);
    c.expect (s.voiceKey (2) == 74 && s.voiceGate (2) && s.voiceKey (1) == 60,
              "fifth note above the lowest held key: the oldest (voice 1, the lowest key) is kept, the next oldest stolen");
    s.noteOn (76);
    c.expect (s.voiceKey (3) == 76 && s.voiceKey (1) == 60, "sixth note: voice 1 kept again, voice 3 stolen");
    s.noteOn (40);
    c.expect (s.voiceKey (1) == 40, "a key below the lowest held key steals the oldest voice");
    s.noteOff (64); // stolen note: no effect
    c.expect (s.voiceGate (2) && s.voiceKey (2) == 74, "note-off of a stolen note is ignored");

    // Release and reuse: the voice that became free first is taken.
    s.noteOff (71); // voice 0
    s.noteOff (74); // voice 2
    s.noteOn (50);
    c.expect (s.voiceKey (0) == 50, "the voice released first is reused");
    s.noteOn (50);
    c.expect (s.voiceKey (2) == 50 && s.voiceGate (0) && s.voiceGate (2), "a repeated note-on takes another voice");
    s.noteOff (50);
    c.expect (s.voiceGate (0) && ! s.voiceGate (2), "a note-off releases the newest voice with that key");

    // Retrigger: the envelope sees the gate low for exactly one tick.
    syd::CarrierSynth r;
    r.noteOn (60); // voice 1
    for (int i = 0; i < 4 * 2000; ++i)
        r.processSample();
    const Word before = r.voiceEnv (1);
    c.expect (before > 0x100000, "envelope open after the attack");
    r.noteOn (61);
    r.noteOn (62);
    r.noteOn (63);
    r.noteOn (59); // below the lowest held key: steals the oldest, voice 1, while its gate is high
    c.expect (r.voiceKey (1) == 59, "steal of voice 1");
    for (int i = 0; i < 4; ++i)
        r.processSample();
    c.expect (r.voiceEnv (1) < before, "stolen voice: one release tick");
    for (int i = 0; i < 4 * 100; ++i)
        r.processSample();
    c.expect (r.voiceEnv (1) >= before - 0x1000, "stolen voice: attack again from the current level");

    // Mono: the same rules; no return to a key that is still held.
    syd::CarrierSynth m;
    m.setNumVoices (1);
    m.noteOn (60);
    m.noteOn (64);
    c.expect (m.voiceKey (0) == 64 && m.voiceGate (0), "mono: last note wins");
    m.noteOff (64);
    c.expect (m.voiceKey (0) == 64 && ! m.voiceGate (0), "mono: releasing the sounding key releases the voice");
    m.noteOff (60);
    c.expect (! m.voiceGate (0) && m.voiceKey (0) == 64, "mono: a key that no longer sounds has no effect");

    // Sustain pedal (CC 64) and all notes off (CC 123).
    syd::CarrierSynth q;
    q.noteOn (60); // voice 1
    q.noteOn (64); // voice 2
    q.sustain (true);
    q.noteOff (60);
    q.noteOff (64);
    c.expect (q.voiceGate (1) && q.voiceGate (2), "pedal: released keys keep their gates");
    q.noteOn (67); // voice 3: the pedal-held voices still count as held
    q.noteOn (60); // voice 0, the same key again
    c.expect (q.voiceKey (3) == 67 && q.voiceKey (0) == 60, "pedal: new notes take the free voices");
    q.noteOff (60); // marks voice 0 (the newest with key 60)
    q.sustain (false);
    c.expect (! q.voiceGate (0) && ! q.voiceGate (1) && ! q.voiceGate (2) && q.voiceGate (3),
              "pedal up: every pedal-held voice released, the held key stays");
    q.noteOn (62);
    q.sustain (true);
    q.allNotesOff();
    c.expect (! q.voiceGate (3) && ! q.sustainDown(), "CC 123: every voice released, pedal up");

    // Pitch bend law: +-2 semitones, centre 0.
    s.pitchBend (8192);
    c.expect (s.bendOffset() == 0, "bend centre");
    s.pitchBend (0);
    c.expect (s.bendOffset() == -0x10000, "bend down 2 semitones");
    s.pitchBend (16383);
    c.expect (s.bendOffset() == 0x10000, "bend up 2 semitones");
    s.setBendRange (12);
    s.pitchBend (16383);
    c.expect (s.bendOffset() == 12 * 0x8000, "bend range 12");

    // All notes off and voice count.
    s.allNotesOff();
    bool any = false;
    for (int i = 0; i < s.numVoices(); ++i)
        any = any || s.voiceGate (i);
    c.expect (! any, "all notes off releases every voice");
    s.setNumVoices (99);
    c.expect (s.numVoices() == syd::CarrierSynth::maxVoices, "voice count clamps at 32");
    s.setNumVoices (0);
    c.expect (s.numVoices() == 1, "voice count clamps at 1");

    // LCG start phases are deterministic.
    c.expect (syd::CarrierSynth::lcgNext (0) == 0x3619636Bu, "LCG step from 0");
    std::printf ("%-32s %s\n", "voice allocation and MIDI", c.failures == 0 ? "ok" : "FAILED");
    return c.failures;
}
} // namespace

int main()
{
    long oscSamples = 0, ticks = 0, synthSamples = 0;
    int failed = testOscA (oscSamples);
    failed += testAdsr (ticks);
    failed += testSynth (synthSamples);
    failed += testAllocation();
    std::printf ("OscA %ld samples, ADSR %ld ticks, synth and chain %ld samples; %d failed\n",
                 oscSamples, ticks, synthSamples, failed);
    return failed == 0 ? 0 : 1;
}
