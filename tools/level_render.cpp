// Offline render of one preset, used for level measurements. Not a test: a measurement
// script runs it once per preset and MIDI part.
//
//   syd_level_render PRESET.json VOICE.f32 EVENTS.txt OUT.f32 [options]
//     --rate R          host rate (default 48000)
//     --block N         host block size (default 512)
//     --voices N        VOICES (default 4)
//     --input-db DB     INPUT plus the input trim, in dB (default 0)
//     --hardware micro|off  (default micro; ADC noise, DAC droop on, Micro volume 127)
//     --seed S          patch-load seed (default Chain::defaultSeed)
//
// VOICE.f32: the voice, raw float32 mono at the host rate (host left; right is silent).
// EVENTS.txt: one MIDI message per line, "SAMPLE BYTE0 BYTE1 [BYTE2]" in decimal, sorted.
// OUT.f32: the engine output before OUTPUT, raw float32, stereo interleaved.
// Prints one line of JSON: samples, input clips (the clip LED's count), bus clips (chain
// output words at full scale) and the peak of the output.
//
// The voice and the controls reach syd::Engine as in SydVocoderProcessor::processBlock: the
// INPUT gain as a float multiply before the engine, blocks split at every MIDI event, the
// preset's stored knobs and Morph through makePatch, the internal carrier.
#include "core/engine.h"
#include "core/preset.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace
{
struct Event
{
    int64_t pos = 0;
    uint8_t data[3] {};
    int size = 0;
};

[[noreturn]] void die (const std::string& what)
{
    std::fprintf (stderr, "syd_level_render: %s\n", what.c_str());
    std::exit (2);
}

std::string readText (const char* path)
{
    std::ifstream in (path, std::ios::binary);
    if (! in)
        die (std::string ("cannot read ") + path);
    return { std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>() };
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 5)
        die ("usage: syd_level_render PRESET.json VOICE.f32 EVENTS.txt OUT.f32 [--rate R] [--block N] "
             "[--voices N] [--input-db DB] [--hardware micro|off] [--seed S]");
    double rate = 48000.0, inputDb = 0.0;
    int block = 512, voices = 4;
    bool micro = true;
    uint32_t seed = syd::Chain::defaultSeed;
    for (int i = 5; i + 1 < argc; i += 2)
    {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--rate")
            rate = std::stod (v);
        else if (k == "--block")
            block = std::stoi (v);
        else if (k == "--voices")
            voices = std::stoi (v);
        else if (k == "--input-db")
            inputDb = std::stod (v);
        else if (k == "--hardware")
            micro = v == "micro";
        else if (k == "--seed")
            seed = static_cast<uint32_t> (std::stoul (v, nullptr, 0));
        else
            die ("unknown option " + k);
    }

    syd::Preset preset;
    std::string error;
    if (! syd::parsePreset (readText (argv[1]), preset, error))
        die (std::string (argv[1]) + ": " + error);

    const std::string raw = readText (argv[2]);
    std::vector<float> voice (raw.size() / sizeof (float));
    std::memcpy (voice.data(), raw.data(), voice.size() * sizeof (float));
    const int64_t total = static_cast<int64_t> (voice.size());

    std::vector<Event> events;
    {
        std::istringstream in (readText (argv[3]));
        std::string line;
        while (std::getline (in, line))
        {
            std::istringstream ls (line);
            Event e;
            int b = 0;
            if (! (ls >> e.pos))
                continue;
            while (e.size < 3 && ls >> b)
                e.data[e.size++] = static_cast<uint8_t> (b);
            if (e.size >= 2)
                events.push_back (e);
        }
        if (! std::is_sorted (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.pos < b.pos; }))
            die ("events are not sorted");
    }

    syd::Engine engine;
    syd::Engine::Hardware hw;
    hw.micro = micro; // ADC noise, DAC droop and Micro volume 127: the plugin defaults
    engine.setHardware (hw);
    if (! engine.prepare (rate, block))
        die ("host rate not supported");
    auto c = syd::presetControls (preset);
    c.voices = voices;
    c.sidechainCarrier = false; // the plugin's carrier is always internal
    engine.setSeed (seed);
    engine.loadPatch (syd::makePatch (preset, c));

    const float gain = static_cast<float> (std::pow (10.0, inputDb / 20.0));
    std::vector<float> in (static_cast<std::size_t> (block)), outL (static_cast<std::size_t> (block)),
        outR (static_cast<std::size_t> (block));
    std::vector<float> out;
    out.reserve (static_cast<std::size_t> (2 * total));
    int64_t inputClips = 0, busClips = 0;
    double peak = 0.0;
    std::size_t next = 0;
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = static_cast<int> (std::min<int64_t> (block, total - start));
        for (int i = 0; i < n; ++i)
        {
            const float x = voice[static_cast<std::size_t> (start + i)] * gain;
            in[static_cast<std::size_t> (i)] = std::isfinite (x) ? x : 0.0f;
        }
        int done = 0;
        auto run = [&] (int upTo) {
            if (upTo > done)
                engine.process (in.data() + done, nullptr, outL.data() + done, outR.data() + done, upTo - done);
            done = std::max (done, upTo);
        };
        while (next < events.size() && events[next].pos < start + n)
        {
            run (static_cast<int> (std::max<int64_t> (events[next].pos - start, 0)));
            const auto& e = events[next++];
            int m = 0;
            if (syd::morphFromMidi (preset, e.data, e.size, m))
            {
                c.morph = m;
                engine.setPatch (syd::makePatch (preset, c));
            }
            engine.handleMidi (e.data, e.size);
        }
        run (n);
        inputClips += engine.takeInputClips();
        busClips += engine.takeBusClips();
        for (int i = 0; i < n; ++i)
        {
            out.push_back (outL[static_cast<std::size_t> (i)]);
            out.push_back (outR[static_cast<std::size_t> (i)]);
            peak = std::max ({ peak, std::abs (static_cast<double> (outL[static_cast<std::size_t> (i)])),
                               std::abs (static_cast<double> (outR[static_cast<std::size_t> (i)])) });
        }
    }

    std::ofstream o (argv[4], std::ios::binary);
    o.write (reinterpret_cast<const char*> (out.data()), static_cast<std::streamsize> (out.size() * sizeof (float)));
    if (! o)
        die (std::string ("cannot write ") + argv[4]);
    std::printf ("{\"id\": \"%s\", \"samples\": %lld, \"inputClips\": %lld, \"busClips\": %lld, \"peak\": %.9g}\n",
                 preset.id.c_str(), static_cast<long long> (total), static_cast<long long> (inputClips),
                 static_cast<long long> (busClips), peak);
    return 0;
}
