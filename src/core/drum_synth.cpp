// DrumSynth (type 58). The constants below are fixed coefficients of the module; the
// tables are the plugin's lookup tables.
#include "core/drum_synth.h"

#include "core/carrier_tables.h"
#include "core/synth_tables.h"
#include "core/voice_output_tables.h"

#include <algorithm>

namespace syd
{
namespace
{
using dsp24::Acc;
using dsp24::Word;
using dsp24::accToWord;
using dsp24::asl;
using dsp24::mpy;
using dsp24::wrap56;

// Fixed module constants.
constexpr uint32_t kLfsrMask = 0xD71D87; // the Noise (type 31) mask
constexpr uint32_t kLfsrSeed = 0x0015B3; // initial LFSR state (no random start)
constexpr Word kHpG = 0x7DEBED; // noise highpass input gain
constexpr Word kHpC = 0x7BD7DB; // noise highpass pole
constexpr Word kDampK = 0x733333; // 0.9
constexpr Word kResK = 0x7EB852; // resonance coefficient, set with Filt. Type
constexpr Word kClickK = 0x63F2ED; // click decay per sample
constexpr Word kPitchK = 0x7FFFFF; // pitch input scale
constexpr Acc kMaxAcc = Acc { 0x7FFFFF } << 24;

constexpr Acc hi (Word w) noexcept { return dsp24::accFromWord (w); }
constexpr Acc limit (Acc a) noexcept { return dsp24::accLimit (a); }

// Fixed-point multiply of the parameter laws: 2 floor(a b / 2^24) on 32-bit values.
constexpr Word fracMul (int64_t a, int64_t b) noexcept { return dsp24::sext24 (((a * b) >> 24) << 1); }

Word levelCurve (int v) noexcept { return vo_tables::kLevel[v]; } // level curve, entry 32 v
Word decayK (int v) noexcept { return synth_tables::kEnvDecayCoef[v]; }
Word svf (int k) noexcept { return vo_tables::kSvfFreq[k]; }
} // namespace

DrumSynth::DrumSynth() noexcept
{
    // nmedit defaults (modules.xml): 0, 0, 16 x 8, type 0, 16 x 4, mute 0.
    values = { 0, 0, 16, 16, 16, 16, 16, 16, 16, 16, 0, 16, 16, 16, 16, 0 };
    for (int p = 0; p < numParams; ++p)
        write (static_cast<Param> (p));
    reset();
}

void DrumSynth::setParam (Param p, int v) noexcept
{
    const int max = p == Param::filtType ? 2 : (p == Param::mute ? 1 : 127);
    values[static_cast<std::size_t> (p)] = std::clamp (v, 0, max);
    write (p);
}

void DrumSynth::write (Param p) noexcept
{
    if (p == Param::filtType)
    {
        ftype = values[static_cast<std::size_t> (p)];
        ya6 = kResK;
    }
    else if (p == Param::mute)
        mute = values[static_cast<std::size_t> (p)];
    else
        setWord (p, word (p));
}

// The parameter laws.
DrumSynth::Word DrumSynth::word (Param p) const noexcept
{
    const int v = values[static_cast<std::size_t> (p)];
    switch (p)
    {
        case Param::osc1Decay:
        case Param::osc2Decay:
        case Param::filtDcy:
        case Param::bendDecay: return decayK (v);
        case Param::osc1Level:
        case Param::osc2Level:
        case Param::bendAmt:
        case Param::click:
        case Param::noise: return levelCurve (v);
        case Param::filtFreq: return svf (v);
        case Param::filtRes: return v == 127 ? 0x200000 : v << 14;
        case Param::filtSwp: return v == 127 ? 0x7FFFFF : v << 16;
        default: return v; // Osc1 Pitch, Osc2 Dtune: the raw value; Filt. Type, Mute
    }
}

void DrumSynth::setWord (Param p, Word w) noexcept
{
    switch (p)
    {
        case Param::osc1Pitch:
        {
            const int v = std::clamp (w, 0, 127);
            xc8 = fracMul (svf (12 + v / 2), 2 * int64_t { synth_tables::kFineTune[64 * (v % 2)] });
            break;
        }
        case Param::osc2Dtune:
        {
            const int v = std::clamp (w, 0, 127);
            yc9 = fracMul (synth_tables::kFineTune[(32 * v + 64) % 128], carrier_tables::kDetune[64 + (v + 2) / 4]);
            break;
        }
        case Param::osc1Decay: xc9 = fracMul (w, w); break;
        case Param::osc2Decay: xc13 = fracMul (w, w); break;
        case Param::osc1Level: xc17 = w; break;
        case Param::osc2Level: xc15 = w; break;
        case Param::filtFreq: xa7 = w; break;
        case Param::filtRes: ya4 = w; break;
        case Param::filtSwp: ya3 = w; break;
        case Param::filtDcy: xc6 = w; break;
        case Param::bendAmt: yc0 = w; break;
        case Param::bendDecay: yc3 = w; break;
        case Param::click: yc1 = w; break;
        case Param::noise: xa6 = w; break;
        default: break;
    }
}

void DrumSynth::reset() noexcept
{
    trig1 = trig2 = bend = fenv = s1 = c1 = lp1 = s2 = c2 = lp2 = 0;
    xa3 = xac = yab = 0;
    lfsr = kLfsrSeed;
    hz = flp1 = fbp1 = flp2 = fbp2 = clk = 0;
}

void DrumSynth::controlTick (Word trig, Word vel, Word pitch) noexcept
{
    trig = dsp24::sext24 (trig);
    vel = dsp24::sext24 (vel);
    pitch = dsp24::sext24 (pitch);
    const Word t1 = trig1, t2 = trig2;
    trig1 = trig;
    trig2 = t1;
    // Trigger: the trig input of the previous tick high, the one before not.
    const bool fire = t1 > 0 && t2 <= 0;
    const Word imp = fire ? accToWord (asl (hi (vel))) : 0;
    yab = fire ? accToWord (asl (mpy (vel, yc1))) : 0;
    // Bend and filter envelopes.
    Acc a = hi (bend), b = hi (fenv);
    if (fire)
    {
        a = mpy (yc0, vel);
        b = hi (vel);
    }
    bend = accToWord (mpy (accToWord (a), yc3));
    fenv = accToWord (mpy (accToWord (b), xc6));
    xa3 = fenv;
    // Pitch: pitch input + bend, exponential lookup in the semitone and fine tables.
    a = limit (asl (wrap56 (mpy (kPitchK, pitch) + hi (bend)), 2));
    const Word pw = static_cast<Word> (a >> 24);
    const Word e = accToWord (mpy (synth_tables::kExpSemitone[0xBC + (pw >> 17)], synth_tables::kExpFine[(pw >> 10) & 127]));
    const Word f1 = accToWord (asl (mpy (e, xc8), 9));
    // Oscillator 1: coupled sine pair decaying by its decay word, one-pole lowpass.
    const Word ns1 = accToWord (wrap56 (hi (s1) + mpy (f1, c1)));
    a = wrap56 (mpy (c1, xc9) - mpy (f1, ns1));
    if (imp > 0)
        a = hi (imp);
    s1 = ns1;
    c1 = accToWord (a);
    const Word k1 = accToWord (asl (hi (f1), 3));
    lp1 = accToWord (wrap56 (hi (lp1) - mpy (lp1, k1) + mpy (s1, k1)));
    // Oscillator 2 at f1 times the detune word.
    const Word f2 = accToWord (asl (mpy (f1, yc9), 7));
    const Word ns2 = accToWord (wrap56 (hi (s2) + mpy (f2, c2)));
    a = wrap56 (mpy (c2, xc13) - mpy (f2, ns2));
    if (imp > 0)
        a = hi (imp);
    s2 = ns2;
    c2 = accToWord (a);
    const Word k2 = accToWord (asl (hi (f2), 3));
    lp2 = accToWord (wrap56 (hi (lp2) - mpy (k2, lp2) + mpy (k2, s2)));
    xac = accToWord (wrap56 (mpy (lp2, xc15) + mpy (lp1, xc17)));
}

DrumSynth::Word DrumSynth::processSample() noexcept
{
    // Noise: Galois LFSR, fixed one-pole highpass.
    uint32_t w = lfsr;
    w = ((w << 1) & 0xFFFFFF) ^ ((w & 0x800000) != 0 ? kLfsrMask : 0);
    lfsr = w;
    const Word ws = dsp24::sext24 (static_cast<int64_t> (w));
    const Word hp = accToWord (wrap56 (hi (hz) + mpy (ws, kHpG)));
    hz = accToWord (wrap56 (mpy (hp, kHpC) - mpy (ws, kHpG)));
    // Filter envelope: noise amplitude and frequency sweep.
    const Word fe = xa3;
    const Word ns = accToWord (mpy (hp, fe));
    Acc b = limit (asl (mpy (fe, ya3), 2));
    const Word noise = accToWord (mpy (ns, xa6));
    const Word bw = static_cast<Word> (b >> 24);
    // Filter coefficient and damping.
    const Word r4 = accToWord (asl (hi (ya4), 2));
    const Word fy = accToWord (mpy (xa7, synth_tables::kExpFine[(bw >> 9) & 127]));
    const Word damp = accToWord (wrap56 (kMaxAcc - mpy (ya6, r4)));
    Acc a = mpy (synth_tables::kExpSemitone[0x80 + (bw >> 16)], fy);
    const Acc r = wrap56 (a << 12);
    const bool n = r < 0;
    const Acc top = a >> 43;
    const bool v = top != 0 && top != -1;
    const bool e = dsp24::accOverflows (r);
    a = (n != v) || n || e ? kMaxAcc : r;
    const Acc a2 = a >> 1;
    const Word half = accToWord (a2);
    b = mpy (kDampK, damp);
    const Word F = accToWord (asl (a2));
    const Word q0 = accToWord (b);
    const Word q = accToWord (wrap56 (b - mpy (q0, half)));
    // Stage 1.
    const Word bp1 = fbp1;
    a = wrap56 (hi (flp1) + mpy (F, bp1));
    b = wrap56 (2 * (-mpy (bp1, q)) - a);
    b = wrap56 (b + hi (noise));
    flp1 = accToWord (a);
    const Word hp1 = accToWord (b);
    b = wrap56 (hi (bp1) + mpy (hp1, F));
    if (ftype == 1)
        a = b;
    else if (ftype == 2)
        a = hi (hp1);
    fbp1 = accToWord (b);
    // Stage 2.
    const Word xin = accToWord (a);
    const Word bp2 = fbp2;
    b = wrap56 (hi (flp2) + mpy (bp2, F));
    a = wrap56 (mpy (damp, xin) - mpy (q, bp2) - mpy (q, bp2));
    flp2 = accToWord (b);
    a = wrap56 (a - b);
    const Word hp2 = accToWord (a);
    a = wrap56 (hi (bp2) + mpy (hp2, F));
    if (ftype == 1)
        b = a;
    else if (ftype == 2)
        b = hi (hp2);
    fbp2 = accToWord (a);
    // Oscillator mix and click.
    b = wrap56 (b + hi (xac));
    a = hi (yab);
    if (a <= 0)
        a = mpy (kClickK, clk);
    clk = accToWord (a);
    b = mute != 0 ? 0 : wrap56 (b + a);
    return accToWord (b);
}
} // namespace syd
