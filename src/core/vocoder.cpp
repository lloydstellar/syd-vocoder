// Vocoder core (vocoder.h). The numeric tables (band coefficients, envelope coefficients,
// Level table) are in vocoder_tables.inc.
#include "core/vocoder.h"

#include <algorithm>
#include <iterator>

namespace syd
{
namespace vocoder_tables
{
using Word = dsp24::Word;
#include "core/vocoder_tables.inc"
} // namespace vocoder_tables

namespace
{
using dsp24::Acc;
using dsp24::Word;
namespace t = vocoder_tables;

// Right shifts between the second-order sections of a cascade. The carrier and output filters use {5, 5, 4}. The band filters use the
// same shifts in the analysis and the synthesis bank; band 1 has two sections,
// bands 2..16 have four.
constexpr int audioShifts[3] = { 5, 5, 4 };
constexpr int bandShifts[16][3] = {
    { 10, 0, 0 }, { 1, 3, 10 }, { 4, 1, 10 }, { 1, 3, 9 }, { 4, 2, 8 }, { 1, 4, 8 },
    { 1, 4, 8 }, { 5, 2, 7 }, { 1, 4, 7 }, { 4, 3, 6 }, { 2, 4, 5 }, { 5, 2, 5 },
    { 3, 3, 4 }, { 3, 3, 3 }, { 3, 3, 2 }, { 4, 2, 1 },
};

constexpr int bandSections (int band) noexcept { return band == 0 ? 2 : 4; }

// Start of band k in kBandFilters: a gain word followed by 4 words per section.
constexpr std::array<int, 16> bandOffsets = [] {
    std::array<int, 16> o {};
    int p = 0;
    for (int k = 0; k < 16; ++k)
    {
        o[static_cast<std::size_t> (k)] = p;
        p += 1 + 4 * bandSections (k);
    }
    return o;
}();
static_assert (bandOffsets[15] + 17 == static_cast<int> (std::size (t::kBandFilters)));

// Cascade of direct form II second-order sections, as the Nord computes it.
// acc: the input, already multiplied by the cascade gain. coefs: per section
// c1 c2 c3 c4 (feedback on w[n-2], w[n-1], feedforward on w[n-2], w[n-1]). The
// unrounded feedback sum doubles as the b0 path: it stays in the accumulator while
// its doubled, saturated and truncated value becomes the new state word. Between
// sections the accumulator is shifted right. Returns the accumulator after the last
// section, before any final scaling.
//
// The sums are kept in plain 64-bit arithmetic without the 56-bit wrap of `mac`: they
// stay far below 2^55 (below 2^52), so no wrap can occur, the result is the same and
// the loop is faster.
template <int numSections, typename State>
inline Acc cascade (Acc acc, const Word* coefs, State* st, const int* shifts) noexcept
{
    for (int s = 0; s < numSections; ++s)
    {
        if (s > 0)
            acc = dsp24::asr (acc, shifts[s - 1]);
        const Word* c = coefs + 4 * s;
        const Word w2 = st[s].w2;
        const Word w1 = st[s].w1;
        acc = acc - dsp24::mpy (c[0], w2) - dsp24::mpy (c[1], w1);
        const Word w = dsp24::accToWord (acc * 2);
        acc = acc + dsp24::mpy (c[2], w2) + dsp24::mpy (c[3], w1);
        st[s].w2 = w1;
        st[s].w1 = w;
    }
    return acc;
}

// One band filter at 24 kHz, analysis or synthesis bank.
template <typename State>
inline Acc bandFilter (int k, Word x, State* st) noexcept
{
    const Word* b = t::kBandFilters + bandOffsets[static_cast<std::size_t> (k)];
    const Acc in = dsp24::mpy (b[0], x);
    return k == 0 ? cascade<2> (in, b + 1, st, bandShifts[0])
                  : cascade<4> (in, b + 1, st, bandShifts[k]);
}
} // namespace

// ---- Analysis --------------------------------------------------------------------------

void VocoderAnalysis::reset() noexcept
{
    // After a patch load all states are zero.
    std::fill (std::begin (modulatorState), std::end (modulatorState), vocoder_detail::SectionState {});
    modulatorLatch = 0;
    phase = 0;
    preEmphasisState = 0;
    for (auto& b : analysis)
        std::fill (std::begin (b), std::end (b), vocoder_detail::SectionState {});
    env1.fill (0);
    env2.fill (0);
}

bool VocoderAnalysis::processAudio (Word modulator) noexcept
{
    using namespace dsp24;
    const bool latch = phase == 3; // block counter 4
    // Modulator anti-alias lowpass, one section; latched for the control tick.
    const Acc m = cascade<1> (mpy (t::kModulatorFilter[0], modulator), t::kModulatorFilter + 1,
                              modulatorState, nullptr);
    if (latch)
        modulatorLatch = accToWord (asl (m, 1));
    phase = (phase + 1) & 3;
    return latch;
}

void VocoderAnalysis::controlTick() noexcept
{
    using namespace dsp24;

    // Pre-emphasis 8 g (m[k] - c m[k-1]), with m[k-1] kept as the truncated g * m.
    const Acc gm = mpy (t::kPreEmphasis[0], modulatorLatch);
    const Acc emph = asl (mac (gm, t::kPreEmphasis[1], preEmphasisState, true), 3);
    const Word analysisIn = emphasisOn ? accToWord (emph) : modulatorLatch;
    preEmphasisState = accToWord (gm);

    for (int k = 0; k < numBands; ++k)
    {
        const auto i = static_cast<std::size_t> (k);
        const Word rectified = accToWord (accAbs (bandFilter (k, analysisIn, analysis[k])));

        // Envelope follower. Stage 1: instant attack, one-pole release (kA).
        // Stage 2: two one-poles toward stage 1 from a shared state, slow (kA) and
        // fast (kC); the one with the larger magnitude wins.
        const Word* ky = t::kEnvelopeK + 3 * k;          // kA, kA, kC
        const Word* kx = t::kEnvelopeOneMinusK + 3 * k;  // 1-kA, 1-kA, 1-kC
        const Acc decay = mac (mpy (ky[0], rectified), kx[0], env1[i]);
        env1[i] = accToWord (maxm (decay, accFromWord (rectified)));
        const Acc slow = mac (mpy (ky[1], env1[i]), kx[1], env2[i]);
        const Acc fast = mac (mpy (ky[2], env1[i]), kx[2], env2[i]);
        env2[i] = accToWord (maxm (slow, fast));
    }
}

// ---- Synthesis -------------------------------------------------------------------------

VocoderSynthesis::VocoderSynthesis() noexcept
{
    for (int i = 0; i < numBands; ++i)
        route[static_cast<std::size_t> (i)] = i + 1;
    setLevel (levelIndex);
    reset();
}

void VocoderSynthesis::reset() noexcept
{
    std::fill (std::begin (carrierState), std::end (carrierState), vocoder_detail::SectionState {});
    std::fill (std::begin (outputState), std::end (outputState), vocoder_detail::SectionState {});
    carrierLatch = result = held = 0;
    for (auto& b : synthesis)
        std::fill (std::begin (b), std::end (b), vocoder_detail::SectionState {});
}

void VocoderSynthesis::setBandSource (int band, int source) noexcept
{
    if (band >= 0 && band < numBands)
        route[static_cast<std::size_t> (band)] = std::clamp (source, 0, numBands);
}

void VocoderSynthesis::setLevel (int level) noexcept
{
    levelIndex = std::clamp (level, 0, numLevels - 1);
    lvlWord = t::kLevelTable[levelIndex];
}

Word VocoderSynthesis::levelWord() const noexcept { return t::kLevelTable[levelIndex]; }

VocoderSynthesis::Word VocoderSynthesis::processAudio (Word carrier, bool latch) noexcept
{
    using namespace dsp24;
    // Carrier anti-alias lowpass, four sections; latched for the control tick.
    const Acc c = cascade<4> (mpy (t::kCarrierFilter[0], carrier), t::kCarrierFilter + 1,
                              carrierState, audioShifts);
    if (latch)
    {
        carrierLatch = accToWord (asl (c, 1));
        held = result; // result of the previous control tick
    }

    // Output lowpass on the held result, then Level and x8.
    const Acc o = cascade<4> (mpy (t::kOutputFilter[0], held), t::kOutputFilter + 1,
                              outputState, audioShifts);
    const Acc scaled = mpy (accToWord (o), lvlWord);
    return accToWord (asl (scaled, 3));
}

void VocoderSynthesis::controlTick (const VocoderAnalysis& a) noexcept
{
    using namespace dsp24;
    std::array<Word, numBands> synthesisOut {};
    for (int k = 0; k < numBands; ++k)
        synthesisOut[static_cast<std::size_t> (k)] = accToWord (bandFilter (k, carrierLatch, synthesis[k]));

    // Routing: synthesis band i is weighted by the envelope of analysis band route[i].
    const auto& env = a.envelopes();
    Acc sum = 0;
    for (int i = 0; i < numBands; ++i)
    {
        const int src = route[static_cast<std::size_t> (i)];
        if (src > 0)
            sum = mac (sum, env[static_cast<std::size_t> (src - 1)], synthesisOut[static_cast<std::size_t> (i)]);
    }
    result = accToWord (asl (sum, 4));
}

// ---- The module ------------------------------------------------------------------------

Vocoder::Vocoder() noexcept { reset(); }

void Vocoder::reset() noexcept
{
    ana.reset();
    syn.reset();
}

void Vocoder::setBandMap (const std::array<int, numBands>& sources) noexcept
{
    for (int i = 0; i < numBands; ++i)
        setBandSource (i, sources[static_cast<std::size_t> (i)]);
}

Vocoder::Word Vocoder::processSample (Word modulator, Word carrier) noexcept
{
    modulator = clampWord (modulator);
    carrier = clampWord (carrier);
    const bool latch = ana.processAudio (modulator);
    const Word y = syn.processAudio (carrier, latch);
    const Word out = monitorOn ? modulator : y;
    if (latch)
    {
        ana.controlTick();
        syn.controlTick (ana);
    }
    return out;
}

void Vocoder::process (const Word* modulator, const Word* carrier, Word* out, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        out[i] = processSample (modulator[i], carrier[i]);
}
} // namespace syd
