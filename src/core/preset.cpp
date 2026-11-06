#include "core/preset.h"

#include "core/json.h"
#include "core/morph_tables.h"

#include <algorithm>
#include <cmath>

namespace syd
{
// The Nord's knob and Morph arithmetic. The preset render vectors (tests/vectors/presets)
// check it together with the chain.
int knobValue (int k, int lo, int hi) noexcept
{
    k = std::clamp (k, 0, 127);
    return lo + (((hi - lo + 1) * k) >> 7);
}

namespace
{
// Morph range clamped to the room above or below the base value; sign of the move.
void clampRange (int base, int range, int top, int& r, int& sign) noexcept
{
    if (range > 0)
    {
        r = std::min (range, top - base);
        sign = 1;
    }
    else
    {
        r = std::min (-range, base);
        sign = -1;
    }
    r = std::max (r, 0);
}

int32_t linValue (Preset::MorphLaw law, int v) noexcept
{
    v = std::clamp (v, 0, 127);
    if (law == Preset::MorphLaw::linPw)
        return v >= 127 ? 0x100000 : (v << 14) - 0x100000; // OscA/OscSlvB PW
    return v >= 127 ? 0x7fffff : v << 16;                   // amounts, KBT
}
} // namespace

int morphStep (int base, int range, int m, int hi) noexcept
{
    int r = 0, sign = 1;
    clampRange (base, range, hi, r, sign);
    return base + sign * ((std::clamp (m, 0, 127) * (2 * r + 2)) >> 8);
}

int32_t morphWord (Preset::MorphLaw law, int base, int range, int m) noexcept
{
    m = std::clamp (m, 0, 127);
    if (law == Preset::MorphLaw::tab32)
    {
        int r = 0, sign = 1;
        clampRange (base, range, 127, r, sign);
        const int step = ((r << 15) / 127) + 1;
        const int idx = std::clamp (32 * base + sign * ((m * step) >> 10), 0, 127 * 32);
        return morph_tables::kLevelCurve32[idx];
    }
    const int32_t v0 = linValue (law, base);
    const int32_t v1 = linValue (law, std::clamp (base + range, 0, 127));
    const int mp = m == 127 ? 128 : m;
    // arithmetic shift right by 7: floor
    const int64_t d = static_cast<int64_t> (mp) * (static_cast<int64_t> (v1) - v0);
    return v0 + static_cast<int32_t> (d >= 0 ? d >> 7 : -((-d + 127) >> 7));
}

void morphPitch (int c, int f, int rc, int rf, int m, int& coarse, int& fine) noexcept
{
    const int s = c * 128 + f;
    const int t = std::clamp (c + rc, 0, 127) * 128 + std::clamp (f + rf, 0, 127);
    const int mp = std::clamp (m, 0, 127) == 127 ? 128 : std::clamp (m, 0, 127);
    const int v = s + ((mp * (t - s)) >> 7); // multiply, arithmetic shift right by 7 (floor)
    coarse = v >> 7;
    fine = v & 127;
}

int morphDetuneIndex (int coarse, int fine, int rangeCoarse, int rangeFine, int m) noexcept
{
    // v0 = 128 c + f, v1 = 128 clamp(c + Rc) + clamp(f + Rf),
    // index = v0 + ((M' (v1 - v0)) >> 7) with M' = 128 at M = 127 (arithmetic shift: floor).
    const int v0 = 128 * coarse + fine;
    const int v1 = 128 * std::clamp (coarse + rangeCoarse, 0, 127) + std::clamp (fine + rangeFine, 0, 127);
    const int mp = std::clamp (m, 0, 127) == 127 ? 128 : std::clamp (m, 0, 127);
    return v0 + static_cast<int> ((static_cast<int64_t> (mp) * (v1 - v0)) >> 7);
}

bool morphFromMidi (const Preset& p, const uint8_t* data, int size, int& m) noexcept
{
    if (data == nullptr || size < 2)
        return false;
    const int status = data[0] & 0xf0;
    if (p.morphMidi == Preset::MorphMidi::aftertouch && status == 0xd0)
    {
        m = data[1] & 0x7f;
        return true;
    }
    if (p.morphMidi == Preset::MorphMidi::cc && status == 0xb0 && size >= 3 && (data[1] & 0x7f) == p.morphCc)
    {
        m = data[2] & 0x7f;
        return true;
    }
    // CC 121 (reset all controllers): the Nord sets every CC-assigned parameter that is not 0
    // to 0 (CCs 0..120); here the Morph of a preset that has it on a CC.
    if (p.morphMidi == Preset::MorphMidi::cc && status == 0xb0 && size >= 3 && (data[1] & 0x7f) == 121
        && p.morphCc <= 120)
    {
        m = 0;
        return true;
    }
    return false;
}

int maxVoices (int archSynthesis) noexcept
{
    return archSynthesis == pv::synthPerVoice ? 16 : 32;
}

Controls presetControls (const Preset& p) noexcept
{
    Controls c;
    for (int k = 0; k < Preset::numKnobs; ++k)
        c.knobs[static_cast<std::size_t> (k)] = p.knobs[static_cast<std::size_t> (k)].initial;
    c.morph = p.morph.initial;
    c.voices = p.defaultVoices;
    c.sidechainCarrier = p.sidechainCarrier;
    return c;
}

Patch makePatch (const Preset& p, const Controls& c) noexcept
{
    Patch out = p.base;
    for (int k = 0; k < Preset::numKnobs; ++k)
    {
        const auto& knob = p.knobs[static_cast<std::size_t> (k)];
        for (int t = 0; t < knob.count; ++t)
        {
            const auto& tg = knob.targets[static_cast<std::size_t> (t)];
            if (int* v = patchValue (out, tg.index))
                *v = knobValue (c.knobs[static_cast<std::size_t> (k)], tg.lo, tg.hi);
        }
    }
    int words = 0;
    const Patch knobbed = out; // DETUNE reads both bases before any morph write
    for (int t = 0; t < p.morph.count; ++t)
    {
        const auto& tg = p.morph.targets[static_cast<std::size_t> (t)];
        int* v = patchValue (out, tg.index);
        if (v == nullptr)
            continue;
        if (tg.law == Preset::MorphLaw::pitch)
        {
            if (int* fv = patchValue (out, tg.pair))
                morphPitch (*v, *fv, tg.range, tg.pairRange, c.morph, *v, *fv);
        }
        else if (tg.law == Preset::MorphLaw::detune)
        {
            const int* own = patchValue (knobbed, tg.index);
            const int* other = patchValue (knobbed, tg.partner);
            int* w = patchValue (out, tg.partner);
            if (own == nullptr || other == nullptr || w == nullptr)
                continue;
            const int idx = tg.coarse ? morphDetuneIndex (*own, *other, tg.range, tg.partnerRange, c.morph)
                                      : morphDetuneIndex (*other, *own, tg.partnerRange, tg.range, c.morph);
            *(tg.coarse ? v : w) = idx >> 7;
            *(tg.coarse ? w : v) = idx & 127;
        }
        else if (tg.law == Preset::MorphLaw::step || tg.law == Preset::MorphLaw::tab1)
            *v = morphStep (*v, tg.range, c.morph, tg.law == Preset::MorphLaw::step ? tg.hi : 127);
        else if (words < Patch::maxMorphWords)
            out.morphWords[static_cast<std::size_t> (words++)] = { tg.index, morphWord (tg.law, *v, tg.range, c.morph) };
    }

    // CARRIER switch (internal synth or sidechain), C1. When it matches the
    // patch's own carrier the patch is unchanged.
    if (c.sidechainCarrier != p.sidechainCarrier)
    {
        if (c.sidechainCarrier)
        {
            out.carrierSynth = GainStage::off();
            if (! out.carrierScR.on)
                out.carrierScR = GainStage::unity();
        }
        else
        {
            out.carrierScR = GainStage::off();
            if (! out.carrierSynth.on)
                out.carrierSynth = GainStage::unity();
        }
    }
    out.midiVoices = std::clamp (c.voices, 1, maxVoices (out.archSynthesis));
    return out;
}

namespace
{
bool fail (std::string& error, std::string what)
{
    error = std::move (what);
    return false;
}

bool getString (const json::Value& o, const char* key, std::string& out, std::string& error)
{
    const auto* v = o.get (key);
    if (v == nullptr || ! v->isString())
        return fail (error, std::string ("missing string \"") + key + "\"");
    out = v->str;
    return true;
}

bool getInt (const json::Value& o, const char* key, int& out, std::string& error)
{
    const auto* v = o.get (key);
    if (v == nullptr || ! v->isNumber() || ! v->isInt)
        return fail (error, std::string ("missing integer \"") + key + "\"");
    out = static_cast<int> (v->i);
    return true;
}

bool parseKnob (const json::Value& k, Preset::Knob& out, bool morph, const Patch& base, std::string& error)
{
    if (! getString (k, "label", out.label, error) || ! getInt (k, "value", out.initial, error))
        return false;
    if (const auto* n = k.get ("nord"); n != nullptr && n->isString())
        out.nord = n->str;
    if (out.initial < 0 || out.initial > 127)
        return fail (error, "knob value out of range");
    const auto* targets = k.get ("targets");
    if (targets == nullptr || ! targets->isArray() || targets->arr.size() > Preset::maxTargets)
        return fail (error, "bad targets of " + out.label);
    out.count = 0;
    for (const auto& t : targets->arr)
    {
        std::string field;
        Preset::Target tg;
        if (! getString (t, "field", field, error) || ! getInt (t, "min", tg.lo, error)
            || ! getInt (t, "max", tg.hi, error))
            return false;
        if (morph)
        {
            std::string law;
            if (! getInt (t, "range", tg.range, error) || ! getString (t, "law", law, error))
                return false;
            if (law == "step")
                tg.law = Preset::MorphLaw::step;
            else if (law == "tab1")
                tg.law = Preset::MorphLaw::tab1;
            else if (law == "lin16")
                tg.law = Preset::MorphLaw::lin16;
            else if (law == "linpw")
                tg.law = Preset::MorphLaw::linPw;
            else if (law == "tab32")
                tg.law = Preset::MorphLaw::tab32;
            else if (law == "pitch")
            {
                std::string pair;
                tg.law = Preset::MorphLaw::pitch;
                if (! getString (t, "pair", pair, error) || ! getInt (t, "pairRange", tg.pairRange, error))
                    return false;
                tg.pair = patchValueIndex (pair);
                if (tg.pair < 0 || patchValue (base, tg.pair) == nullptr || tg.pairRange < -127 || tg.pairRange > 127)
                    return fail (error, "bad pitch pair " + pair);
            }
            else if (law == "detune")
            {
                tg.law = Preset::MorphLaw::detune;
                std::string partner;
                int coarse = 0;
                if (! getString (t, "partner", partner, error) || ! getInt (t, "partnerRange", tg.partnerRange, error)
                    || ! getInt (t, "coarse", coarse, error))
                    return false;
                tg.partner = patchValueIndex (partner);
                tg.coarse = coarse != 0;
                if (tg.partner < 0 || patchValue (base, tg.partner) == nullptr || tg.partnerRange < -127
                    || tg.partnerRange > 127)
                    return fail (error, "bad detune partner " + partner);
            }
            else
                return fail (error, "unknown morph law " + law);
        }
        tg.index = patchValueIndex (field);
        if (tg.index < 0 || patchValue (base, tg.index) == nullptr)
            return fail (error, "unknown target field " + field);
        if (tg.lo > tg.hi || tg.range < -127 || tg.range > 127)
            return fail (error, "bad range of " + field);
        // The stored knob position must give the stored value.
        if (! morph && knobValue (out.initial, tg.lo, tg.hi) != *patchValue (base, tg.index))
            return fail (error, "knob " + out.label + " does not give the stored value of " + field);
        out.targets[static_cast<std::size_t> (out.count++)] = tg;
    }
    return true;
}
} // namespace

bool parsePreset (std::string_view text, Preset& out, std::string& error)
{
    json::Value doc;
    if (! json::parse (text, doc, error))
        return false;
    std::string format;
    if (! doc.isObject() || ! getString (doc, "format", format, error))
        return fail (error, "not a preset file");
    if (format != "syd-preset 1")
        return fail (error, "unsupported format " + format);
    out = Preset {};
    if (! getString (doc, "id", out.id, error) || ! getString (doc, "name", out.name, error)
        || ! getString (doc, "credit", out.credit, error) || ! getString (doc, "status", out.status, error))
        return false;

    const auto* blocks = doc.get ("blocks");
    if (blocks == nullptr || ! blocks->isArray())
        return fail (error, "missing blocks");
    for (const auto& b : blocks->arr)
    {
        const auto* fields = b.get ("fields");
        if (fields == nullptr || ! fields->isObject())
            return fail (error, "block without fields");
        for (const auto& [name, v] : fields->obj)
        {
            std::string text;
            if (v.isNumber() && v.isInt)
                text = std::to_string (v.i);
            else if (v.isString())
                text = v.str;
            else
                return fail (error, "bad value of " + name);
            if (! setPatchField (out.base, name, text))
                return fail (error, "unknown field or bad value: " + name + " = " + text);
        }
    }

    std::string synthesis, carrier;
    if (! getString (doc, "synthesis", synthesis, error) || ! getString (doc, "carrier", carrier, error))
        return false;
    if ((synthesis == "shared") != (out.base.archSynthesis == pv::synthShared))
        return fail (error, "synthesis does not match arch.synthesis");
    if (carrier != "internal" && carrier != "sidechain")
        return fail (error, "bad carrier " + carrier);
    out.sidechainCarrier = carrier == "sidechain";

    const auto* voices = doc.get ("voices");
    if (voices == nullptr || ! getInt (*voices, "default", out.defaultVoices, error))
        return false;
    if (out.defaultVoices < 1 || out.defaultVoices > maxVoices (out.base.archSynthesis)
        || out.defaultVoices != out.base.midiVoices)
        return fail (error, "bad default voice count");

    // Level calibration: both trims or neither (a preset that was not measured).
    const auto* inTrim = doc.get ("inputTrimDb");
    const auto* outTrim = doc.get ("outputTrimDb");
    if ((inTrim == nullptr) != (outTrim == nullptr))
        return fail (error, "inputTrimDb and outputTrimDb go together");
    if (inTrim != nullptr)
    {
        if (! inTrim->isNumber() || ! outTrim->isNumber() || ! (std::abs (inTrim->num) <= 24.0)
            || ! (std::abs (outTrim->num) <= 48.0))
            return fail (error, "bad level trim");
        out.inputTrimDb = inTrim->num;
        out.outputTrimDb = outTrim->num;
        out.calibrated = true;
    }

    const auto* knobs = doc.get ("knobs");
    if (knobs == nullptr || ! knobs->isArray() || knobs->arr.size() != Preset::numKnobs)
        return fail (error, "a preset needs seven knobs");
    for (std::size_t k = 0; k < Preset::numKnobs; ++k)
        if (! parseKnob (knobs->arr[k], out.knobs[k], false, out.base, error))
            return false;

    const auto* morph = doc.get ("morph");
    if (morph == nullptr || ! morph->isObject())
        return fail (error, "missing morph");
    if (! parseKnob (*morph, out.morph, true, out.base, error))
        return false;
    std::string midi;
    if (! getString (*morph, "midi", midi, error))
        return false;
    if (midi == "none")
        out.morphMidi = Preset::MorphMidi::none;
    else if (midi == "aftertouch")
        out.morphMidi = Preset::MorphMidi::aftertouch;
    else if (midi.rfind ("cc", 0) == 0 && midi.size() > 2 && midi.size() <= 5
             && std::all_of (midi.begin() + 2, midi.end(), [] (char c) { return c >= '0' && c <= '9'; }))
    {
        out.morphMidi = Preset::MorphMidi::cc;
        out.morphCc = std::stoi (midi.substr (2));
        if (out.morphCc > 119)
            return fail (error, "bad morph cc");
    }
    else
        return fail (error, "bad morph midi " + midi);
    return true;
}
} // namespace syd
