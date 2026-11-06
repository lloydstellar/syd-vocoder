// Vocoder core: the Nord Modular G1 Vocoder (module type 108) in 24-bit fixed point,
// tested sample for sample against tests/vectors/vocoder (tests/vocoder_tests.cpp).
//
// Rates: one call of processSample() is one sample of the Nord's 96 kHz audio rate.
// Every fourth sample (block counter 4) the modulator and carrier are latched
// and one 24 kHz control tick runs: pre-emphasis, 16 analysis bands, 16 synthesis
// bands, 16 envelope followers, band routing and sum. The audio code picks up the
// result in the next block counter 4 sample and holds it for four samples.
//
// The module is split into its analysis part (modulator filter, pre-emphasis, analysis
// bands, envelope followers) and its synthesis part (carrier filter, synthesis bands,
// routing, output filter, Level). The analysis is deterministic, so several synthesis
// parts can share one analysis: that is the plugin's "per voice" synthesis. syd::Vocoder is one analysis plus one synthesis, the Nord module.
//
// Real-time safe: fixed-size state, no allocation, no locks, no I/O.
#pragma once

#include "core/dsp24.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace syd
{
namespace vocoder_detail
{
struct SectionState
{
    dsp24::Word w2 = 0; // w[n-2]
    dsp24::Word w1 = 0; // w[n-1]
};
} // namespace vocoder_detail

// Analysis part: modulator lowpass, latch, pre-emphasis, 16 analysis bands, 16 envelope
// followers. Owns the block counter.
class VocoderAnalysis
{
public:
    using Word = dsp24::Word;
    static constexpr int numBands = 16;

    VocoderAnalysis() noexcept { reset(); }
    void reset() noexcept;

    void setEmphasis (bool on) noexcept { emphasisOn = on; }
    bool emphasis() const noexcept { return emphasisOn; }

    // Audio part of one 96 kHz sample (input already a 24-bit word). Returns true when
    // this sample has block counter 4: then the caller runs the synthesis parts' audio with
    // latch = true and afterwards controlTick() of the analysis, then of every synthesis.
    bool processAudio (Word modulator) noexcept;
    void controlTick() noexcept;

    Word envelope (int band) const noexcept { return env2[static_cast<std::size_t> (band)]; }
    const std::array<Word, numBands>& envelopes() const noexcept { return env2; }
    int blockCounter() const noexcept { return phase + 1; }

private:
    bool emphasisOn = false;
    vocoder_detail::SectionState modulatorState[1];
    Word modulatorLatch = 0;
    int phase = 0; // block counter - 1 of the next sample
    Word preEmphasisState = 0;
    vocoder_detail::SectionState analysis[numBands][4];
    std::array<Word, numBands> env1 {}; // peak follower (stage 1)
    std::array<Word, numBands> env2 {}; // smoothed envelope (stage 2), the band's output
};

// Synthesis part: carrier lowpass, latch, 16 synthesis bands weighted by the analysis
// envelopes, output lowpass, Level.
class VocoderSynthesis
{
public:
    using Word = dsp24::Word;
    static constexpr int numBands = 16;
    static constexpr int numLevels = 128;

    VocoderSynthesis() noexcept;
    void reset() noexcept;

    void setBandSource (int band, int source) noexcept;
    void setLevel (int level) noexcept;
    // The Level parameter word (the ramp target) and its write (the parameter ramp,
    // core/param_ramp.h); a written word is kept until setLevel.
    Word levelWord() const noexcept;
    void setLevelWord (Word w) noexcept { lvlWord = w; }
    int bandSource (int band) const noexcept { return route[static_cast<std::size_t> (band)]; }
    int level() const noexcept { return levelIndex; }

    // Audio part of one 96 kHz sample; latch = the analysis' return value for this
    // sample. Returns the output word (without Monitor).
    Word processAudio (Word carrier, bool latch) noexcept;
    // After the analysis' controlTick() of the same sample.
    void controlTick (const VocoderAnalysis& a) noexcept;

private:
    std::array<int, numBands> route {};
    int levelIndex = 64;
    Word lvlWord = 0;
    vocoder_detail::SectionState carrierState[4];
    vocoder_detail::SectionState outputState[4];
    Word carrierLatch = 0;
    Word result = 0; // sum written by the control tick
    Word held = 0;   // result as seen by the output filter (zero-order hold)
    vocoder_detail::SectionState synthesis[numBands][4];
};

class Vocoder
{
public:
    using Word = dsp24::Word;

    static constexpr int numBands = 16;
    static constexpr int numLevels = 128;
    static constexpr int audioRate = 96000;
    static constexpr int controlRate = 24000;

    Vocoder() noexcept;

    // Clears all filter and envelope states and restarts the block counter at
    // 1 (as after loading a patch). Parameters are kept.
    void reset() noexcept;

    // Parameters take effect from the next processSample() call.
    // band: synthesis band 0..15. source: 0 = off, 1..16 = envelope of analysis band
    // source. Out-of-range values are clamped.
    void setBandSource (int band, int source) noexcept { syn.setBandSource (band, source); }
    void setBandMap (const std::array<int, numBands>& sources) noexcept;
    void setLevel (int level) noexcept { syn.setLevel (level); } // 0..127, default 64
    void setEmphasis (bool on) noexcept { ana.setEmphasis (on); } // Nord "Voice", default off
    void setMonitor (bool on) noexcept { monitorOn = on; }        // output = modulator input

    int bandSource (int band) const noexcept { return syn.bandSource (band); }
    int level() const noexcept { return syn.level(); }
    bool emphasis() const noexcept { return ana.emphasis(); }
    bool monitor() const noexcept { return monitorOn; }

    // One 96 kHz sample. Inputs are 24-bit words (Q23); values outside
    // -0x800000..0x7fffff are saturated first. Returns the 24-bit output word.
    Word processSample (Word modulator, Word carrier) noexcept;

    // Block version of processSample(); the arrays may not overlap with out except
    // when out == modulator or out == carrier.
    void process (const Word* modulator, const Word* carrier, Word* out, int numSamples) noexcept;

    // Envelope of analysis band 0..15 after the last control tick (the module's
    // internal output band + 1).
    Word envelope (int band) const noexcept { return ana.envelope (band); }

    // Block counter (1..4) of the next sample.
    int blockCounter() const noexcept { return ana.blockCounter(); }

    // Saturate an input to the 24-bit word range.
    static constexpr Word clampWord (Word w) noexcept
    {
        return w < dsp24::wordMin ? dsp24::wordMin : (w > dsp24::wordMax ? dsp24::wordMax : w);
    }

private:
    VocoderAnalysis ana;
    VocoderSynthesis syn;
    bool monitorOn = false;
};
} // namespace syd
