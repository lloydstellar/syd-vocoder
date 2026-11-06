// Offline render of the whole chain, as the plugin runs it, without JUCE.
//
//   syd_render_test OUTPUT_DIR
//
// 1. Renders 8 s at 44.1 kHz in blocks of 512 (a typical DAW setup): a speech-like
//    test voice (synthetic vowels and fricatives) and a four-note chord sequence with a
//    pitch bend. Writes OUTPUT_DIR/syd_render_44k.wav (24-bit stereo) and the voice as
//    OUTPUT_DIR/syd_render_voice_44k.wav. Checks: no NaN or inf, silence before the first
//    note, output level in a sane range while singing, the same output for any host
//    block size.
//    The engine plays the plugin's init patch (syd::initPatch()).
// 2. At a host rate of 96 kHz the engine must give exactly the words of the 96 kHz core
//    path (CarrierSynth + Vocoder + 2Outputs Level wired by hand), sample for sample,
//    for the init patch with Vocoder Level 64 and output Level 100.
// 3. Measures the CPU cost per second of audio at 44.1 kHz for 1 to 32 voices.
#include "core/carrier_synth.h"
#include "core/engine.h"
#include "core/synth_tables.h"
#include "test_util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace
{
constexpr double pi = 3.14159265358979323846;

// Deterministic generator (same numbers on every platform).
struct Rng
{
    uint32_t x;
    double uniform() // [0, 1)
    {
        x = x * 1664525u + 1013904223u;
        return (x >> 8) / 16777216.0;
    }
    double range (double a, double b) { return a + (b - a) * uniform(); }
};

// Speech-like test voice: syllables of 80..250 ms with gaps; vowels are a glottal pulse
// train at 105..145 Hz (with a glide) through three formant resonators, fricatives are
// high-passed noise. Peak normalised to `peak`.
std::vector<double> speechLike (int rate, double seconds, uint32_t seed, double peak)
{
    static const double formants[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 },
                                           { 570, 840, 2410 }, { 300, 870, 2240 } };
    static const double bandwidths[3] = { 70, 100, 140 };
    static const double gains[3] = { 1.0, 0.5, 0.3 };
    Rng rng { seed };
    const auto n = static_cast<std::size_t> (seconds * rate);
    std::vector<double> y (n, 0.0);
    std::size_t pos = static_cast<std::size_t> (0.15 * rate);
    while (pos < n)
    {
        const auto seg = static_cast<std::size_t> (rng.range (0.08, 0.25) * rate);
        const bool fricative = rng.uniform() < 0.25;
        const int vowel = static_cast<int> (rng.uniform() * 5) % 5;
        const double f0a = rng.range (105, 145), f0b = f0a * rng.range (0.9, 1.1);
        double r1[3] {}, r2[3] {}, phase = 0, hp1 = 0, hp2 = 0;
        for (std::size_t i = 0; i < seg && pos + i < n; ++i)
        {
            const double t = static_cast<double> (i) / static_cast<double> (seg);
            const double env = std::pow (std::sin (pi * t), 2);
            double v = 0;
            if (fricative)
            {
                const double w = rng.range (-1, 1);
                v = 0.6 * (w - 2 * hp1 + hp2); // second difference: a high-pass
                hp2 = hp1;
                hp1 = w;
            }
            else
            {
                phase += (f0a + (f0b - f0a) * t) / rate;
                const double pulse = phase >= 1.0 ? 1.0 : 0.0;
                phase -= std::floor (phase);
                for (int k = 0; k < 3; ++k)
                {
                    const double r = std::exp (-pi * bandwidths[k] / rate);
                    const double c = 2 * r * std::cos (2 * pi * formants[vowel][k] / rate);
                    const double o = (1 - r) * gains[k] * pulse + c * r1[k] - r * r * r2[k];
                    r2[k] = r1[k];
                    r1[k] = o;
                    v += o;
                }
            }
            y[pos + i] = env * v;
        }
        pos += seg + static_cast<std::size_t> (rng.range (0.03, 0.12) * rate);
    }
    double m = 0;
    for (double v : y)
        m = std::max (m, std::abs (v));
    for (double& v : y)
        v *= peak / m;
    return y;
}

struct Midi
{
    double time; // seconds
    uint8_t bytes[3];
};

// Chord sequence: Cm, Ab, Eb, Bb (four notes each, two seconds each), a bend up by
// two semitones and back on the last chord, all notes off at 7.6 s.
std::vector<Midi> chordSequence()
{
    const int chords[4][4] = { { 48, 55, 60, 63 }, { 44, 56, 60, 63 }, { 51, 55, 58, 63 }, { 46, 53, 58, 62 } };
    std::vector<Midi> ev;
    for (int c = 0; c < 4; ++c)
    {
        const double on = 0.2 + 1.85 * c, off = on + 1.8;
        for (int k : chords[c])
            ev.push_back ({ on, { 0x90, static_cast<uint8_t> (k), 100 } });
        for (int k : chords[c])
            ev.push_back ({ off, { 0x80, static_cast<uint8_t> (k), 0 } });
    }
    for (int i = 0; i <= 20; ++i) // bend up and back between 6.0 and 6.6 s
    {
        const double t = 6.0 + 0.03 * i;
        const int v = 8192 + static_cast<int> (std::lround (8191 * std::sin (pi * i / 20.0)));
        ev.push_back ({ t, { 0xe0, static_cast<uint8_t> (v & 0x7f), static_cast<uint8_t> (v >> 7) } });
    }
    std::stable_sort (ev.begin(), ev.end(), [] (const Midi& a, const Midi& b) { return a.time < b.time; });
    return ev;
}

// Runs the engine like the plugin: blocks of `block` samples (or random sizes when
// block <= 0), split at MIDI events.
std::vector<float> render (syd::Engine& e, const std::vector<float>& voice, const std::vector<Midi>& midi, int rate, int block,
                           std::vector<float>* right = nullptr)
{
    std::vector<float> outL (voice.size()), outR (voice.size());
    Rng sizes { 99 };
    std::size_t next = 0;
    for (std::size_t pos = 0; pos < voice.size();)
    {
        const auto n = std::min<std::size_t> (block > 0 ? static_cast<std::size_t> (block)
                                                        : 1 + static_cast<std::size_t> (sizes.uniform() * 2047),
                                              voice.size() - pos);
        std::size_t done = pos;
        while (next < midi.size())
        {
            const auto at = static_cast<std::size_t> (std::llround (midi[next].time * rate));
            if (at >= pos + n)
                break;
            const auto p = std::max (at, done);
            if (p > done)
                e.process (voice.data() + done, nullptr, outL.data() + done, outR.data() + done, static_cast<int> (p - done));
            done = p;
            e.handleMidi (midi[next].bytes, 3);
            ++next;
        }
        if (pos + n > done)
            e.process (voice.data() + done, nullptr, outL.data() + done, outR.data() + done, static_cast<int> (pos + n - done));
        pos += n;
    }
    if (right)
        *right = outR;
    return outL;
}

bool writeWav24 (const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int rate)
{
    std::ofstream f (path, std::ios::binary);
    if (! f)
        return false;
    auto u32 = [&f] (uint32_t v) { f.put (char (v)), f.put (char (v >> 8)), f.put (char (v >> 16)), f.put (char (v >> 24)); };
    auto u16 = [&f] (uint16_t v) { f.put (char (v)), f.put (char (v >> 8)); };
    const auto frames = static_cast<uint32_t> (l.size());
    const uint32_t dataBytes = frames * 2 * 3;
    f.write ("RIFF", 4);
    u32 (36 + dataBytes);
    f.write ("WAVEfmt ", 8);
    u32 (16);
    u16 (1); // PCM
    u16 (2);
    u32 (static_cast<uint32_t> (rate));
    u32 (static_cast<uint32_t> (rate) * 6);
    u16 (6);
    u16 (24);
    f.write ("data", 4);
    u32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
        for (float x : { l[i], r[i] })
        {
            const auto v = static_cast<int32_t> (std::lround (std::clamp (static_cast<double> (x), -1.0, 1.0 - 1.0 / 8388608.0) * 8388608.0));
            f.put (char (v)), f.put (char (v >> 8)), f.put (char (v >> 16));
        }
    return static_cast<bool> (f);
}

double dbfs (double x) { return x > 0 ? 20 * std::log10 (x) : -999.0; }

int renderAt44k (const std::string& dir)
{
    syd::test::Checker c;
    const int rate = 44100;
    const auto voiceD = speechLike (rate, 8.0, 2026, 0.5);
    std::vector<float> voice (voiceD.begin(), voiceD.end());
    const auto midi = chordSequence();

    syd::Engine e;
    c.expect (e.prepare (rate, 512), "44.1 kHz supported");
    e.loadPatch (syd::initPatch());
    std::vector<float> right;
    const auto t0 = std::chrono::steady_clock::now();
    const auto out = render (e, voice, midi, rate, 512, &right);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

    bool finite = true;
    double peak = 0, sum2 = 0, earlyPeak = 0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        finite = finite && std::isfinite (out[i]) && std::isfinite (right[i]);
        peak = std::max (peak, static_cast<double> (std::abs (out[i])));
        sum2 += static_cast<double> (out[i]) * out[i];
        if (i < static_cast<std::size_t> (0.15 * rate))
            earlyPeak = std::max (earlyPeak, static_cast<double> (std::abs (out[i])));
    }
    const double rmsAll = std::sqrt (sum2 / static_cast<double> (out.size()));
    c.expect (finite, "no NaN or inf in the output");
    c.expect (out == right, "left and right are identical");
    c.expect (earlyPeak == 0.0, "silence before the first note and the first syllable");
    c.expect (dbfs (peak) > -45.0 && dbfs (peak) < -0.5, "output peak between -45 and -0.5 dBFS");

    // Same output for random host block sizes (1..2048) with the same MIDI positions.
    syd::Engine e2;
    e2.prepare (rate, 2048);
    e2.loadPatch (syd::initPatch());
    c.expect (render (e2, voice, midi, rate, -1) == out, "output does not depend on the host block size");

    c.expect (writeWav24 (dir + "/syd_render_44k.wav", out, right, rate), "write syd_render_44k.wav");
    c.expect (writeWav24 (dir + "/syd_render_voice_44k.wav", voice, voice, rate), "write syd_render_voice_44k.wav");

    std::printf ("44.1 kHz, block 512: 8 s rendered in %.1f ms (%.2f %% of one core), latency %d samples (%.2f ms)\n",
                 1000 * secs, 100 * secs / 8.0, e.latencySamples(), 1000.0 * e.latencySamples() / rate);
    std::printf ("  input peak %.1f dBFS; output peak %.1f dBFS, rms %.1f dBFS\n", dbfs (0.5), dbfs (peak), dbfs (rmsAll));
    std::printf ("  wrote %s/syd_render_44k.wav and syd_render_voice_44k.wav\n", dir.c_str());
    return c.failures;
}

int compareAt96k()
{
    syd::test::Checker c;
    const int rate = 96000;
    // Voice as exact 24-bit words, so host float -> word is lossless.
    const auto voiceD = speechLike (rate, 3.0, 77, 0.6);
    std::vector<int32_t> words (voiceD.size());
    std::vector<float> voice (voiceD.size());
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        words[i] = syd::dsp24::toWord (voiceD[i]);
        voice[i] = static_cast<float> (words[i] / 8388608.0);
    }
    auto midi = chordSequence();
    midi.erase (std::remove_if (midi.begin(), midi.end(), [] (const Midi& m) { return m.time >= 3.0; }), midi.end());
    midi.push_back ({ 1.0, { 0x90, 70, 100 } }); // a fifth note: steals a voice
    midi.push_back ({ 1.3, { 0xe0, 0x00, 0x30 } });
    std::stable_sort (midi.begin(), midi.end(), [] (const Midi& a, const Midi& b) { return a.time < b.time; });

    syd::Engine e;
    c.expect (e.prepare (rate, 512) && e.latencySamples() == 0, "96 kHz: bypass, no latency");
    auto patch = syd::initPatch();
    patch.vocLevel = 64;
    patch.outLevel = 100;
    e.loadPatch (patch);
    const auto out = render (e, voice, midi, rate, 512);

    // The core path, wired by hand.
    syd::CarrierSynth synth;
    syd::Vocoder voc;
    voc.setLevel (64);
    voc.setEmphasis (true);
    synth.reset (syd::Chain::defaultSeed);
    const int32_t outLevel = syd::synth_tables::kOutLevel[100];
    std::size_t next = 0;
    long mismatches = 0;
    for (std::size_t n = 0; n < words.size(); ++n)
    {
        while (next < midi.size() && static_cast<std::size_t> (std::llround (midi[next].time * rate)) <= n)
        {
            const auto& m = midi[next++].bytes;
            if ((m[0] & 0xf0) == 0x90 && m[2] > 0) synth.noteOn (m[1]);
            else if ((m[0] & 0xf0) == 0x80 || (m[0] & 0xf0) == 0x90) synth.noteOff (m[1]);
            else if ((m[0] & 0xf0) == 0xe0) synth.pitchBend (m[1] | (m[2] << 7));
        }
        const int32_t carrier = synth.processSample();
        const int32_t y = syd::dsp24::accToWord (syd::dsp24::mpy (voc.processSample (words[n], carrier), outLevel));
        const auto got = static_cast<int32_t> (std::lround (static_cast<double> (out[n]) * 8388608.0));
        if (got != y && mismatches++ == 0)
            std::printf ("FAIL: 96 kHz engine differs from the core path at sample %zu: %d vs %d\n", n, got, y);
    }
    c.expect (mismatches == 0, "96 kHz engine output equals the hand-wired core path");
    std::printf ("96 kHz host: engine output equals the core path for all %zu samples: %s\n", words.size(),
                 mismatches == 0 ? "ok" : "MISMATCH");
    return c.failures;
}

void measureCpu()
{
    const int rate = 44100;
    const double seconds = 10.0;
    const auto voiceD = speechLike (rate, seconds, 5, 0.5);
    std::vector<float> voice (voiceD.begin(), voiceD.end());
    std::printf ("CPU at 44.1 kHz, block 512, %g s of audio, all voices held (one core):\n", seconds);
    for (int voices : { 1, 4, 8, 16, 32 })
    {
        std::vector<Midi> midi;
        for (int k = 0; k < voices; ++k)
            midi.push_back ({ 0.0, { 0x90, static_cast<uint8_t> (36 + 2 * k), 100 } });
        syd::Engine e;
        e.prepare (rate, 512);
        auto p = syd::initPatch();
        p.midiVoices = voices;
        e.loadPatch (p);
        double best = 1e9;
        for (int rep = 0; rep < 3; ++rep)
        {
            e.reset();
            const auto t0 = std::chrono::steady_clock::now();
            render (e, voice, midi, rate, 512);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        std::printf ("  %2d voices: %.1f ms per second of audio (%.2f %%)\n", voices, 1000 * best / seconds, 100 * best / seconds);
    }
    // The island alone (host rate 96 kHz: no resampling), 4 voices, per second of audio.
    const auto v96 = speechLike (96000, seconds, 5, 0.5);
    std::vector<float> voice96 (v96.begin(), v96.end());
    std::vector<Midi> midi;
    for (int k = 0; k < 4; ++k)
        midi.push_back ({ 0.0, { 0x90, static_cast<uint8_t> (48 + 3 * k), 100 } });
    syd::Engine e;
    e.prepare (96000, 512);
    e.loadPatch (syd::initPatch());
    double best = 1e9;
    for (int rep = 0; rep < 3; ++rep)
    {
        e.reset();
        const auto t0 = std::chrono::steady_clock::now();
        render (e, voice96, midi, 96000, 512);
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    std::printf ("  island only (96 kHz host), 4 voices: %.1f ms per second of audio\n", 1000 * best / seconds);
}
} // namespace

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    int failed = renderAt44k (dir);
    failed += compareAt96k();
    measureCpu();
    std::printf ("%d failed\n", failed);
    return failed == 0 ? 0 : 1;
}
