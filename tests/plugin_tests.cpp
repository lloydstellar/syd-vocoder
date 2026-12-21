// Plugin-level checks on syd::SydVocoderProcessor (no host): the 21 programs in their order,
// every program loads its preset at the next block, a preset change keeps VOICES, INPUT and
// OUTPUT and applies the preset's level trims, a saved state reloads to the same patch values
// (preset id, knobs, Morph and the fixed controls) and an old state keeps its level, Morph
// follows the patch's MIDI source, the carrier is always internal, and the hardware settings
// reach the engine and the latency.
#include "plugin/PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>

namespace
{
int failures = 0;

void expect (bool ok, const char* what)
{
    if (! ok)
    {
        std::printf ("FAIL: %s\n", what);
        ++failures;
    }
}

void setPlain (syd::SydVocoderProcessor& p, const char* id, float v)
{
    auto* param = p.parameters.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

float plain (syd::SydVocoderProcessor& p, const char* id)
{
    auto* param = p.parameters.getParameter (id);
    return param->convertFrom0to1 (param->getValue());
}

// The controls the plugin plays a preset with: its knobs and Morph, the VOICES setting.
syd::Controls playedControls (syd::SydVocoderProcessor& p, const syd::Preset& pr)
{
    auto c = syd::presetControls (pr);
    c.voices = juce::roundToInt (plain (p, "voices"));
    c.sidechainCarrier = false;
    return c;
}

bool near (float a, float b) { return std::abs (a - b) <= 1e-5f * std::max (1.0f, std::abs (b)); }

void block (syd::SydVocoderProcessor& p, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> buf (4, 256);
    buf.clear();
    for (int i = 0; i < 256; ++i)
        buf.setSample (0, i, 0.1f * std::sin (0.05f * static_cast<float> (i)));
    p.processBlock (buf, midi);
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    auto a = std::make_unique<syd::SydVocoderProcessor>();
    a->prepareToPlay (48000.0, 256);
    expect (a->presetLoadErrors().isEmpty(), "all shipped presets load");
    // 21 shipped presets, Deep Vocoder first, then by name
    // (case-insensitive); the chosen candidates lost their "Try: " prefix, their ids stay.
    expect (a->getNumPrograms() == 21 && a->numPresets() == 21, "21 programs = the shipped presets");
    // A fresh instance plays Deep Vocoder (program 0).
    expect (a->getCurrentProgram() == 0 && a->preset (0)->id == "wp-vocoder" && a->preset (0)->name == "Deep Vocoder"
                && a->preset (0)->credit == "Lloyd Stellar",
            "program 0 is Deep Vocoder");
    expect (juce::roundToInt (plain (*a, "voices")) == 4 && near (plain (*a, "output"), 0.0f) && near (plain (*a, "input"), 0.0f),
            "defaults: VOICES 4, OUTPUT 0 dB, INPUT 0 dB");
    {
        auto* out = a->parameters.getParameter ("output");
        expect (near (out->convertFrom0to1 (0.0f), -24.0f) && near (out->convertFrom0to1 (1.0f), 24.0f), "OUTPUT -24..+24 dB");
    }
    expect (a->loadedPatch() == syd::makePatch (*a->preset (0), playedControls (*a, *a->preset (0))),
            "a fresh instance plays Deep Vocoder with 4 voices");
    expect (a->loadedPatch().midiVoices == 4, "a fresh instance plays 4 voices");
    {
        const char* order[] = { "wp-vocoder", "2vocringmod", "basic-vocoder", "try-chordvoc", "cylon-vocoder",
                                "try-harmonysisters", "keyedvocoder", "try-manhattantrans", "try-multivoc", "noise-choir",
                                "try-noisevoc", "try-pulsevoc", "try-robotvoc", "try-sawvoc", "squares", "unvoiced",
                                "try-unvoicedvocoder02", "vc-wan-vocoder2", "try-vocalencoder03", "vocoder-2",
                                "try-wierdaccent" };
        const char* names[] = { "Deep Vocoder", "2vocringmod", "BasicVocoder", "ChordVoc", "cylon vocoder",
                                "HarmonySisters", "keyedvocoder", "ManhattanTrans", "MultiVoc", "Noise Choir", "NoiseVoc",
                                "PulseVoc", "RobotVoc", "SawVoc", "Squares", "unvoiced", "UnvoicedVocoder02",
                                "VC_WanVocoder2", "VocalEncoder03", "Vocoder 2", "WierdAccent" };
        bool same = a->numPresets() == 21, named = same, sorted = true, unique = true, calibrated = true;
        for (int i = 0; i < a->numPresets() && i < 21; ++i)
        {
            const auto* p = a->preset (i);
            same = same && p->id == order[i];
            named = named && p->name == names[i] && a->getProgramName (i) == names[i];
            if (i >= 2)
                sorted = sorted && juce::String (a->preset (i - 1)->name).compareIgnoreCase (juce::String (p->name)) < 0;
            for (int j = 0; j < i; ++j)
                unique = unique && ! juce::String (a->preset (j)->name).equalsIgnoreCase (juce::String (p->name));
            calibrated = calibrated && p->calibrated && p->name.rfind ("Try:", 0) != 0;
        }
        expect (same, "program order: Deep Vocoder, then the others by name");
        expect (named, "program names, without \"Try: \"");
        expect (sorted, "programs 2..21 sorted by name, case-insensitive");
        expect (unique, "no two shipped presets share a name");
        expect (calibrated, "every shipped preset has measured level trims");
    }

    // Hardware: Micro by default; the latency follows the mode (reported on the message thread).
    block (*a);
    expect (a->hardwareInUse().micro && a->hardwareInUse().adcNoise && a->hardwareInUse().dryDroop
                && a->hardwareInUse().masterVolume == 127,
            "hardware defaults: Micro, noise and droop on, volume 127");
    expect (a->getLatencySamples() == 147, "Micro latency at 48 kHz");
    setPlain (*a, "hardware", 0.0f);
    setPlain (*a, "masterVolume", 64.0f);
    setPlain (*a, "adcNoise", 0.0f);
    block (*a);
    a->updateLatency();
    expect (! a->hardwareInUse().micro && a->hardwareInUse().masterVolume == 64 && ! a->hardwareInUse().adcNoise,
            "hardware parameters reach the engine");
    expect (a->getLatencySamples() == 108, "Off latency at 48 kHz after the switch");
    setPlain (*a, "hardware", 1.0f);
    block (*a);
    a->updateLatency();
    expect (a->getLatencySamples() == 147, "Micro latency again");

    // Every program: the engine plays the preset's patch at its stored knobs and Morph, with
    // the VOICES setting and the internal carrier; a preset change keeps VOICES, INPUT, OUTPUT
    // and the hardware settings, and the gains become the controls plus the preset's trims.
    setPlain (*a, "voices", 6.0f);
    setPlain (*a, "input", -3.0f);
    setPlain (*a, "output", 2.5f);
    int internalized = 0;
    for (int i = 0; i < a->getNumPrograms(); ++i)
    {
        a->setCurrentProgram (i);
        block (*a);
        const auto* pr = a->preset (i);
        const auto c = playedControls (*a, *pr);
        expect (a->getCurrentProgram() == i, "current program");
        expect (a->getProgramName (i) == juce::String (pr->name), "program name");
        expect (a->loadedPatch() == syd::makePatch (*pr, c), "program plays its preset with the internal carrier");
        expect (c.voices == 6 && near (plain (*a, "input"), -3.0f) && near (plain (*a, "output"), 2.5f),
                "a preset change keeps VOICES, INPUT and OUTPUT");
        expect (near (a->inputGainTarget(), static_cast<float> (std::pow (10.0, (-3.0 + pr->inputTrimDb) / 20.0)))
                    && near (a->outputGainTarget(), static_cast<float> (std::pow (10.0, (2.5 + pr->outputTrimDb) / 20.0))),
                "INPUT and OUTPUT gains include the preset's trims");
        // AI Voc Phase's own carrier is the voice (host left), which the sidechain still carries.
        const auto& lp = a->loadedPatch();
        expect (! lp.carrierScR.on && (lp.carrierSynth.on || (pr->id == "ai-voc-phase" && lp.carrierMainL.on)),
                "carrier is the internal synth, never the sidechain's right channel");
        internalized += pr->sidechainCarrier ? 1 : 0;
    }
    expect (internalized == 1, "one shipped preset (2vocringmod) had the sidechain as carrier");
    expect (a->hardwareInUse().micro && a->hardwareInUse().masterVolume == 64, "a preset change keeps the hardware settings");

    // State: preset id, knobs, Morph and fixed controls reload to the same patch.
    int target = -1;
    for (int i = 0; i < a->numPresets(); ++i)
        if (a->preset (i)->id == "vc-wan-vocoder2")
            target = i;
    expect (target >= 0, "vc-wan-vocoder2 is shipped");
    a->setCurrentProgram (target);
    setPlain (*a, "knob2", 30.0f);
    setPlain (*a, "knob6", 5.0f);
    setPlain (*a, "morph", 110.0f);
    setPlain (*a, "voices", 3.0f);
    setPlain (*a, "input", -6.0f);
    setPlain (*a, "output", 12.0f);
    block (*a);
    const syd::Patch saved = a->loadedPatch();
    expect (saved.midiVoices == 3 && saved.carrierSynth.on && ! saved.carrierScR.on, "fixed controls reach the patch");
    juce::MemoryBlock state;
    a->getStateInformation (state);

    auto b = std::make_unique<syd::SydVocoderProcessor>();
    b->prepareToPlay (44100.0, 256);
    b->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    block (*b);
    expect (b->getCurrentProgram() == target, "state restores the preset");
    expect (b->loadedPatch() == saved, "state restores the same patch values");
    expect (std::abs (b->parameters.getParameter ("input")->convertFrom0to1 (b->parameters.getParameter ("input")->getValue()) + 6.0f) < 0.01f,
            "state restores the input gain");
    expect (b->hardwareInUse().micro && b->hardwareInUse().masterVolume == 64 && ! b->hardwareInUse().adcNoise,
            "state restores the hardware settings");

    // Morph follows CC 1 in VC_WanVocoder2; the Morph parameter wins again when it moves.
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 20), 10);
    block (*b, midi);
    auto ctl = syd::presetControls (*b->preset (target));
    ctl.knobs[1] = 30;
    ctl.knobs[5] = 5;
    ctl.voices = 3;
    ctl.sidechainCarrier = false;
    ctl.morph = 20;
    expect (b->loadedPatch() == syd::makePatch (*b->preset (target), ctl), "CC 1 moves Morph");
    setPlain (*b, "morph", 64.0f);
    block (*b);
    ctl.morph = 64;
    expect (b->loadedPatch() == syd::makePatch (*b->preset (target), ctl), "the Morph parameter wins after a CC");

    // BasicVocoder (stored 3 voices) keeps the VOICES setting; per-voice presets cap it at 16.
    for (int i = 0; i < b->numPresets(); ++i)
        if (b->preset (i)->id == "basic-vocoder")
        {
            setPlain (*b, "voices", 20.0f);
            b->setCurrentProgram (i);
            block (*b);
            expect (b->loadedPatch().midiVoices == 16 && juce::roundToInt (plain (*b, "voices")) == 20,
                    "BasicVocoder keeps VOICES (20, played as 16)");
            setPlain (*b, "voices", 3.0f);
        }

    // A state saved before the calibration (version 1, OUTPUT the whole gain, up to +48 dB)
    // keeps its level: the stored value minus the preset's trim.
    {
        auto tree = b->parameters.copyState();
        tree.setProperty ("stateVersion", 1, nullptr);
        tree.setProperty ("preset", "vc-wan-vocoder2", nullptr);
        tree.getChildWithProperty ("id", "output").setProperty ("value", 30.0, nullptr);
        tree.getChildWithProperty ("id", "input").setProperty ("value", -6.0, nullptr);
        juce::MemoryBlock old;
        if (auto xml = tree.createXml())
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
        auto c = std::make_unique<syd::SydVocoderProcessor>();
        c->prepareToPlay (48000.0, 256);
        c->setStateInformation (old.getData(), static_cast<int> (old.getSize()));
        block (*c);
        const auto* pr = c->preset (c->getCurrentProgram());
        const float wantOut = juce::jlimit (-24.0f, 24.0f, static_cast<float> (30.0 - pr->outputTrimDb));
        const float wantIn = static_cast<float> (-6.0 - pr->inputTrimDb);
        expect (pr->id == "vc-wan-vocoder2" && std::abs (plain (*c, "output") - wantOut) < 0.06f
                    && std::abs (plain (*c, "input") - wantIn) < 0.06f,
                "a version-1 state: INPUT and OUTPUT minus the preset's trims");
        expect (near (c->outputGainTarget(), static_cast<float> (std::pow (10.0, (plain (*c, "output") + pr->outputTrimDb) / 20.0))),
                "a version-1 state plays at the gain it had (within the range)");
        juce::MemoryBlock now;
        c->getStateInformation (now);
        auto d = std::make_unique<syd::SydVocoderProcessor>();
        d->setStateInformation (now.getData(), static_cast<int> (now.getSize()));
        expect (near (plain (*d, "output"), plain (*c, "output")), "a version-2 state is not converted again");
    }

    // A project that saved a preset that no longer ships loads Deep Vocoder.
    {
        auto tree = b->parameters.copyState();
        tree.setProperty ("preset", "indigo", nullptr);
        juce::MemoryBlock old;
        if (auto xml = tree.createXml())
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
        auto c = std::make_unique<syd::SydVocoderProcessor>();
        c->prepareToPlay (44100.0, 256);
        c->setCurrentProgram (3);
        block (*c);
        c->setStateInformation (old.getData(), static_cast<int> (old.getSize()));
        block (*c);
        expect (c->getCurrentProgram() == 0
                    && c->loadedPatch() == syd::makePatch (*c->preset (0), playedControls (*c, *c->preset (0))),
                "an unshipped preset id falls back to Deep Vocoder");
    }

    std::printf ("plugin tests: %d failures\n", failures);
    // Regression checks.
    {
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        expect (p->getBus (true, 1) != nullptr && ! p->getBus (true, 1)->isEnabled(),
                "the sidechain bus is off by default, so the voice on the main input is used");
        p->prepareToPlay (48000.0, 256);
        juce::MidiBuffer on;
        on.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        auto rmsOf = [&p] (float spike, juce::MidiBuffer m) {
            double sum = 0.0;
            for (int n = 0; n < 40; ++n)
            {
                juce::AudioBuffer<float> buf (4, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i)
                    buf.setSample (0, i, 0.3f * std::sin (0.05f * static_cast<float> (n * 256 + i)));
                if (n == 0 && spike != 0.0f)
                    buf.setSample (0, 10, spike);
                juce::MidiBuffer events;
                if (n == 0)
                    events = m;
                p->processBlock (buf, events);
                if (n >= 20)
                    for (int i = 0; i < 256; ++i)
                        sum += static_cast<double> (buf.getSample (0, i)) * buf.getSample (0, i);
            }
            return std::sqrt (sum / (20.0 * 256.0));
        };
        const double before = rmsOf (0.0f, on);
        const double after = rmsOf (std::numeric_limits<float>::infinity(), {});
        // The bug this guards against left about 0.05 % of the level; random start phases (a new seed
        // per instance) make the level vary by more than 2x between runs, so the bound is loose.
        expect (before > 1e-4 && after > 0.05 * before, "an infinite input sample does not silence the voice");

        juce::AudioBuffer<float> buf (4, 256);
        for (int ch = 0; ch < 4; ++ch)
            for (int i = 0; i < 256; ++i)
                buf.setSample (ch, i, 0.5f);
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        p->processBlockBypassed (buf, off);
        expect (buf.getMagnitude (0, 0, 256) == 0.0f && buf.getMagnitude (1, 0, 256) == 0.0f,
                "bypass gives silence, not the dry voice");
        const auto* hw = dynamic_cast<juce::AudioParameterChoice*> (p->parameters.getParameter ("hardware"));
        expect (hw != nullptr && ! hw->isAutomatable(), "the Hardware switch is not automatable");
    }

    // Audio Unit: JUCE's AU wrapper enables every bus, so the voice is the sum of both
    // inputs and plays on whichever bus the host uses.
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_AudioUnit;
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
        expect (p->sumsInputs() && p->getBusCount (true) == 2, "the Audio Unit has two input buses and sums them");
        p->enableAllBuses();
        p->prepareToPlay (48000.0, 256);
        auto rmsWithVoiceOn = [&p] (int channel) {
            double sum = 0.0;
            for (int n = 0; n < 40; ++n)
            {
                juce::AudioBuffer<float> buf (4, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i)
                    buf.setSample (channel, i, 0.3f * std::sin (0.05f * static_cast<float> (n * 256 + i)));
                juce::MidiBuffer events;
                if (n == 0)
                    events.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
                p->processBlock (buf, events);
                if (n >= 20)
                    for (int i = 0; i < 256; ++i)
                        sum += static_cast<double> (buf.getSample (0, i)) * buf.getSample (0, i);
            }
            juce::MidiBuffer off;
            off.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            juce::AudioBuffer<float> silent (4, 256);
            silent.clear();
            p->processBlock (silent, off);
            return std::sqrt (sum / (20.0 * 256.0));
        };
        expect (rmsWithVoiceOn (2) > 1e-4, "AU: the voice on the sidechain bus is played");
        expect (p->diagnostics.voiceSource.load() == 2, "AU: DIAG reports both buses summed");
        expect (rmsWithVoiceOn (0) > 1e-4, "AU: the voice on the main input is played");
    }

    // LV2: one stereo input and no sidechain bus, because the LV2 wrapper enables every bus.
    // With all buses on, the voice on the first two ports must still be played.
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_LV2;
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
        expect (p->getBusCount (true) == 1 && p->getBus (true, 0)->isEnabled()
                    && p->getTotalNumInputChannels() == 2 && p->getTotalNumOutputChannels() == 2,
                "the LV2 version has one stereo input and one stereo output");
        p->enableAllBuses();
        p->prepareToPlay (48000.0, 256);
        double sum = 0.0;
        for (int n = 0; n < 40; ++n)
        {
            juce::AudioBuffer<float> buf (2, 256);
            buf.clear();
            for (int i = 0; i < 256; ++i)
                buf.setSample (0, i, 0.3f * std::sin (0.05f * static_cast<float> (n * 256 + i)));
            juce::MidiBuffer events;
            if (n == 0)
                events.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            p->processBlock (buf, events);
            if (n >= 20)
                for (int i = 0; i < 256; ++i)
                    sum += static_cast<double> (buf.getSample (0, i)) * buf.getSample (0, i);
        }
        expect (std::sqrt (sum / (20.0 * 256.0)) > 1e-4, "the LV2 version plays the voice on its input");
    }

    return failures == 0 ? 0 : 1;
}
