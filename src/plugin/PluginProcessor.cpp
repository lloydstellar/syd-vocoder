#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

#include <BinaryData.h>

namespace syd
{
namespace
{
uint32_t mixSeed (uint64_t x) noexcept
{
    // splitmix64 finaliser; lock-free and allocation-free, usable on any thread.
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return static_cast<uint32_t> (x ^ (x >> 31));
}

void setParam (juce::RangedAudioParameter* p, float plainValue)
{
    if (p != nullptr)
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

// A control in dB plus a preset trim in dB, as a linear gain. Real-time safe.
float gainOf (float controlDb, double trimDb) noexcept
{
    return static_cast<float> (std::pow (10.0, (static_cast<double> (controlDb) + trimDb) / 20.0));
}
} // namespace

// The main input and an optional sidechain; the voice comes in on either (processBlock).
// LV2 has no buses that a host enables: JUCE enables them all and gives every channel a
// fixed port, so the sidechain would always win over the main input. The LV2 version
// therefore has only the main input, and the host routes the voice to its two ports.
juce::AudioProcessor::BusesProperties SydVocoderProcessor::busesFor (WrapperType type)
{
    auto buses = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true);
    if (type != wrapperType_LV2)
        buses = buses.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
    return buses.withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

SydVocoderProcessor::SydVocoderProcessor()
    : AudioProcessor (busesFor (juce::PluginHostType::getPluginLoadedAs())),
      parameters (*this, nullptr, "SydVocoder", createParameterLayout()),
      sumInputs (juce::PluginHostType::getPluginLoadedAs() == wrapperType_AudioUnit)
{
    for (int k = 0; k < Preset::numKnobs; ++k)
        knobValues[static_cast<std::size_t> (k)] = parameters.getRawParameterValue (knobIds[k]);
    morphValue = parameters.getRawParameterValue ("morph");
    inputDb = parameters.getRawParameterValue ("input");
    voicesValue = parameters.getRawParameterValue ("voices");
    outputDb = parameters.getRawParameterValue ("output");
    hardwareValue = parameters.getRawParameterValue ("hardware");
    adcNoiseValue = parameters.getRawParameterValue ("adcNoise");
    dryDroopValue = parameters.getRawParameterValue ("dryDroop");
    masterVolumeValue = parameters.getRawParameterValue ("masterVolume");

    loadPresets();
    requestCounter = static_cast<uint64_t> (juce::Random::getSystemRandom().nextInt64());
    selectPreset (0, true);

    // Load the first preset now, so that the engine has a patch before prepareToPlay.
    activeRequest = request.load();
    const auto c = readControls();
    engine.setSeed (static_cast<uint32_t> (activeRequest >> 32));
    engine.setHardware (readHardware());
    engine.loadPatch (makePatch (*presets.front(), c));
    activePreset = 0;
    applied = c;
    lastMorphParam = morphNow = c.morph;
    startTimerHz (10);
}

SydVocoderProcessor::~SydVocoderProcessor()
{
    stopTimer();
}

void SydVocoderProcessor::updateLatency()
{
    const int l = diagnostics.latency.load();
    if (l != getLatencySamples())
        setLatencySamples (l);
}

juce::AudioProcessorValueTreeState::ParameterLayout SydVocoderProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int k = 0; k < Preset::numKnobs; ++k)
        layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { knobIds[k], 1 },
                                                               "Knob " + juce::String (k + 1), 0, 127, 64));
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "morph", 1 }, "Morph", 0, 127, 0));
    // Input: -24..+24 dB around the host level, 0 dB = host full scale at the Nord's ADC
    // full scale (block B1), plus the preset's input trim. Our choice; the Micro's absolute
    // input level is unknown. In Micro mode this is the drive into the ADC model.
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "input", 1 }, "Input", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    // Voices: a playing setting, not part of a preset: a preset change
    // keeps it; a new instance starts with 4.
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "voices", 1 }, "Voices", 1, 32, 4));
    // Output: -24..+24 dB, 0 dB = the preset's calibrated level (its output trim).
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    // Converter models B1 and O12 (hw.* settings).
    // Not automatable: a switch resets the converters and changes the latency.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "hardware", 1 }, "Hardware",
                                                              juce::StringArray { "Off", "Micro" }, 1,
                                                              juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "adcNoise", 1 }, "ADC noise", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "dryDroop", 1 }, "DAC droop", true));
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "masterVolume", 1 }, "Micro volume", 0, 127, 127));
    return layout;
}

// ---- Presets ---------------------------------------------------------------------------

void SydVocoderProcessor::loadPresets()
{
    auto resource = [] (const juce::String& file) -> juce::String {
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
            if (file == BinaryData::getNamedResourceOriginalFilename (BinaryData::namedResourceList[i]))
            {
                int size = 0;
                const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
                return juce::String::fromUTF8 (data, size);
            }
        return {};
    };

    juce::StringArray ids;
    ids.addLines (resource ("shipped.txt"));
    for (const auto& line : ids)
    {
        const auto id = line.trim();
        if (id.isEmpty() || id.startsWithChar ('#'))
            continue;
        const auto text = resource (id + ".json");
        auto p = std::make_unique<Preset>();
        std::string error;
        if (text.isEmpty())
            loadErrors << id << ": not embedded\n";
        else if (! parsePreset (text.toStdString(), *p, error))
            loadErrors << id << ": " << error << "\n";
        else
            presets.push_back (std::move (p));
    }
    if (presets.empty())
    {
        // Never without a sound: the init patch with no knobs.
        auto p = std::make_unique<Preset>();
        p->id = "init";
        p->name = "Init";
        p->credit = "Lloyd Stellar";
        p->base = initPatch();
        p->defaultVoices = p->base.midiVoices;
        presets.push_back (std::move (p));
    }
}

const juce::String SydVocoderProcessor::getProgramName (int index)
{
    const auto* p = preset (index);
    return p != nullptr ? juce::String (p->name) : juce::String();
}

void SydVocoderProcessor::setCurrentProgram (int index)
{
    if (preset (index) != nullptr)
        selectPreset (index, true);
}

// Any thread. With resetControls the knobs and Morph go to the preset's stored values
// first; VOICES, INPUT, OUTPUT and the hardware settings stay and the carrier
// stays internal. The request is published after the parameters, so the audio thread
// loads the preset with them.
void SydVocoderProcessor::selectPreset (int index, bool resetControls)
{
    const std::lock_guard<std::mutex> lock (writerLock);
    const ControlWrite write (controlSeq);
    selectPresetLocked (index, resetControls);
}

void SydVocoderProcessor::selectPresetLocked (int index, bool resetControls)
{
    const auto* p = preset (index);
    if (p == nullptr)
        return;
    if (resetControls)
    {
        const auto c = presetControls (*p);
        for (int k = 0; k < Preset::numKnobs; ++k)
            setParam (parameters.getParameter (knobIds[k]), static_cast<float> (c.knobs[static_cast<std::size_t> (k)]));
        setParam (parameters.getParameter ("morph"), static_cast<float> (c.morph));
    }
    currentProgram = index;
    // A new random seed at every preset change: random start phases.
    const uint64_t seed = mixSeed (requestCounter.fetch_add (1) ^ static_cast<uint64_t> (juce::Time::getHighResolutionTicks()));
    request.store ((seed << 32) | static_cast<uint64_t> (index + 1), std::memory_order_release);
}

Controls SydVocoderProcessor::readControls() const noexcept
{
    Controls c;
    for (int k = 0; k < Preset::numKnobs; ++k)
        c.knobs[static_cast<std::size_t> (k)] = juce::jlimit (0, 127, juce::roundToInt (knobValues[static_cast<std::size_t> (k)]->load()));
    c.morph = juce::jlimit (0, 127, juce::roundToInt (morphValue->load()));
    c.voices = juce::jlimit (1, 32, juce::roundToInt (voicesValue->load()));
    c.sidechainCarrier = false; // always the internal carrier
    return c;
}

Engine::Hardware SydVocoderProcessor::readHardware() const noexcept
{
    Engine::Hardware h;
    h.micro = hardwareValue->load() >= 0.5f;
    h.adcNoise = adcNoiseValue->load() >= 0.5f;
    h.dryDroop = dryDroopValue->load() >= 0.5f;
    h.masterVolume = juce::jlimit (0, 127, juce::roundToInt (masterVolumeValue->load()));
    return h;
}

// Knob, Morph and fixed-control changes go to the chain at once; the chain ramps the
// changed DSP words as the Nord does (core/param_ramp.h). Audio thread.
void SydVocoderProcessor::applyControls (const Controls& c) noexcept
{
    if (c == applied)
        return;
    engine.setPatch (makePatch (*presets[static_cast<std::size_t> (activePreset)], c));
    applied = c;
}

// ---- State -----------------------------------------------------------------------------

void SydVocoderProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty ("stateVersion", stateVersion, nullptr);
    if (const auto* p = preset (currentProgram.load()))
        state.setProperty ("preset", juce::String (p->id), nullptr);
    state.setProperty ("editorScale", editorScale.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SydVocoderProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto id = tree.getProperty ("preset").toString();
    editorScale = juce::jlimit (0.75f, 2.0f, static_cast<float> (tree.getProperty ("editorScale", 1.0)));
    int index = -1;
    for (int i = 0; i < numPresets(); ++i)
        if (id == juce::String (presets[static_cast<std::size_t> (i)]->id))
            index = i;
    // The audio thread must not combine the restored knob values with the old preset
    // (or the reverse): the whole restore is one control write.
    const std::lock_guard<std::mutex> lock (writerLock);
    const ControlWrite write (controlSeq);
    // Before version 2 (the level calibration; states without a version too)
    // INPUT and OUTPUT were the whole gains, OUTPUT up to +48 dB. Keep the level the project
    // had: the stored value minus the preset's trim, clamped to the range. Read the stored
    // values before replaceState clamps them to the new range.
    const bool before2 = static_cast<int> (tree.getProperty ("stateVersion", 0)) < 2;
    auto stored = [&tree] (const char* pid, double fallback) {
        const auto child = tree.getChildWithProperty ("id", pid);
        return child.isValid() ? static_cast<double> (child.getProperty ("value", fallback)) : fallback;
    };
    const double oldInput = stored ("input", 0.0), oldOutput = stored ("output", 24.0);
    parameters.replaceState (tree);
    if (index >= 0)
        selectPresetLocked (index, false); // the saved knob and fixed-control values stay
    else if (id.isNotEmpty())
        selectPresetLocked (0, true);      // a preset this version does not have
    if (before2)
        if (const auto* p = preset (currentProgram.load()))
        {
            setParam (parameters.getParameter ("input"), static_cast<float> (oldInput - p->inputTrimDb));
            setParam (parameters.getParameter ("output"), static_cast<float> (oldOutput - p->outputTrimDb));
        }
}

// ---- Audio -----------------------------------------------------------------------------

void SydVocoderProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    diagnostics.sampleRate = sampleRate;
    diagnostics.blockSize = samplesPerBlock;
    engine.setHardware (readHardware());
    const bool ok = engine.prepare (sampleRate, std::max (samplesPerBlock, 1));
    diagnostics.rateSupported = ok;
    diagnostics.latency = engine.latencySamples();
    diagnostics.micro = engine.hardware().micro;
    setLatencySamples (engine.latencySamples());

    const Preset& active = *presets[static_cast<std::size_t> (activePreset)];
    inputGain.reset (sampleRate, 0.02);
    inputGain.setCurrentAndTargetValue (gainOf (inputDb->load(), active.inputTrimDb));
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (gainOf (outputDb->load(), active.outputTrimDb));
}

bool SydVocoderProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    for (const auto& in : layouts.inputBuses)
        if (! in.isDisabled() && in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
            return false;

    return true;
}

void SydVocoderProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    // A preset change or state restore that is being written on another thread: keep
    // playing the current patch with the current controls for this block, so a new
    // preset never meets old knob values or the reverse (seqlock, ControlWrite).
    const uint32_t seqBefore = controlSeq.load (std::memory_order_acquire);
    const bool writing = (seqBefore & 1u) != 0;

    // Preset change: load the patch at this block boundary (state after a patch load,
    // new random start values).
    const uint64_t req = request.load (std::memory_order_acquire);
    const auto readC = readControls();
    const bool stable = ! writing && controlSeq.load (std::memory_order_acquire) == seqBefore;
    if (stable && req != activeRequest)
    {
        activeRequest = req;
        activePreset = juce::jlimit (0, numPresets() - 1, static_cast<int> (req & 0xffffffffu) - 1);
        const auto c = readC;
        lastMorphParam = morphNow = c.morph;
        engine.setSeed (static_cast<uint32_t> (req >> 32));
        engine.loadPatch (makePatch (*presets[static_cast<std::size_t> (activePreset)], c));
        applied = c;
    }
    const Preset& active = *presets[static_cast<std::size_t> (activePreset)];

    // Converter settings. A change of Hardware resets the converters and changes the
    // latency; the timer reports it to the host from the message thread.
    const auto hw = readHardware();
    if (! (hw == engine.hardware()))
    {
        engine.setHardware (hw);
        diagnostics.latency = engine.latencySamples();
        diagnostics.micro = hw.micro;
    }

    // Knobs and fixed controls. Morph: the parameter and the patch's MIDI source
    // (aftertouch or a CC) share one value; the last one to change wins, as on the Nord.
    auto controls = applied;
    if (stable)
    {
        controls = readC;
        if (controls.morph != lastMorphParam)
            lastMorphParam = morphNow = controls.morph;
        controls.morph = morphNow;
        applyControls (controls);
    }

    // Read the inputs before anything is written: input and output buses share channels.
    std::array<float, 2> peak {};
    std::array<int, 2> channels {};
    for (int b = 0; b < 2 && b < getBusCount (true); ++b)
    {
        auto* bus = getBus (true, b);
        diagnostics.inputEnabled[(size_t) b] = bus != nullptr && bus->isEnabled();
        auto in = getBusBuffer (buffer, true, b);
        channels[(size_t) b] = in.getNumChannels();
        for (int ch = 0; ch < in.getNumChannels(); ++ch)
            peak[(size_t) b] = std::max (peak[(size_t) b], in.getMagnitude (ch, 0, numSamples));
        diagnostics.inputChannels[(size_t) b] = channels[(size_t) b];
        if (peak[(size_t) b] > diagnostics.inputPeak[(size_t) b])
            diagnostics.inputPeak[(size_t) b] = peak[(size_t) b];
    }
    diagnostics.blocks += 1;
    diagnostics.midiEvents += midi.getNumEvents();
    // Anything above -80 dBFS on an input counts as a routed voice (or a live microphone's
    // noise floor), for the "No voice input" message of the Audio Unit.
    if (std::max (peak[0], peak[1]) > 1.0e-4f && ! diagnostics.voiceSeen.load (std::memory_order_relaxed))
        diagnostics.voiceSeen = true;

    // Voice input. Ableton Live (12.4, VST3 instrument) delivers its sidechain on the main
    // input bus and leaves the aux bus disabled (checked with these diagnostics).
    // Rule: use the aux sidechain bus when the host has enabled it with
    // channels, otherwise the main input. Chosen by bus state, never by signal level,
    // so the source cannot switch in the middle of a phrase.
    // The Audio Unit has no disabled buses (JUCE's AU wrapper enables them all), so there
    // the bus state says nothing about where the host puts the voice; which bus Logic Pro
    // feeds from its Side Chain menu is not known. The AU therefore plays the sum of both
    // buses, adding the sidechain to the main input in place. A bus the host routes nothing
    // to carries silence.
    int source = -1;
    if (sumInputs && channels[0] > 0 && channels[1] > 0)
    {
        auto mainIn = getBusBuffer (buffer, true, 0);
        const auto side = getBusBuffer (buffer, true, 1);
        for (int ch = 0; ch < mainIn.getNumChannels() && ch < side.getNumChannels(); ++ch)
            mainIn.addFrom (ch, 0, side, ch, 0, numSamples);
        source = 0;
        diagnostics.voiceSource = 2;
    }
    else
    {
        if (channels[1] > 0)
            source = 1;
        else if (channels[0] > 0)
            source = 0;
        diagnostics.voiceSource = source;
    }

    // Left = voice (Nord Input L), right = the voice's right channel (Nord Input R). A
    // mono bus gives silence on the right. INPUT plus the preset's input trim (smoothed, not
    // part of the Nord, so a preset change glides to the new trim) is applied in place
    // before the engine: the ADC drive in Micro mode.
    const float* voice = nullptr;
    const float* right = nullptr;
    inputGain.setTargetValue (gainOf (inputDb->load(), active.inputTrimDb));
    if (source >= 0)
    {
        auto in = getBusBuffer (buffer, true, source);
        float* l = in.getWritePointer (0);
        float* r = in.getNumChannels() > 1 ? in.getWritePointer (1) : nullptr;
        if (inputGain.isSmoothing())
            for (int i = 0; i < numSamples; ++i)
            {
                const float g = inputGain.getNextValue();
                l[i] *= g;
                if (r != nullptr)
                    r[i] *= g;
            }
        else
        {
            juce::FloatVectorOperations::multiply (l, inputGain.getCurrentValue(), numSamples);
            if (r != nullptr)
                juce::FloatVectorOperations::multiply (r, inputGain.getCurrentValue(), numSamples);
        }
        // Non-finite input (a host or upstream plugin fault) would stay in the filter
        // and converter states for good: replace it with silence.
        for (int i = 0; i < numSamples; ++i)
        {
            if (! std::isfinite (l[i]))
                l[i] = 0.0f;
            if (r != nullptr && ! std::isfinite (r[i]))
                r[i] = 0.0f;
        }
        voice = l;
        right = r;
    }
    else
        inputGain.skip (numSamples);

    auto output = getBusBuffer (buffer, false, 0);
    diagnostics.outputChannels = output.getNumChannels();
    float* outL = output.getWritePointer (0);
    float* outR = output.getNumChannels() > 1 ? output.getWritePointer (1) : outL;

    // Split the block at every MIDI event so that notes start at their sample position.
    // The engine reads each segment's input before it writes its output, so the voice
    // may share channels with the output.
    int done = 0;
    for (const auto meta : midi)
    {
        const int pos = std::clamp (meta.samplePosition, done, numSamples);
        if (pos > done)
            engine.process (voice != nullptr ? voice + done : nullptr, right != nullptr ? right + done : nullptr,
                            outL + done, outR + done, pos - done);
        done = pos;
        int m = 0;
        if (morphFromMidi (active, meta.data, meta.numBytes, m))
        {
            morphNow = m;
            controls.morph = m;
            applyControls (controls);
        }
        engine.handleMidi (meta.data, meta.numBytes);
    }
    if (numSamples > done)
        engine.process (voice != nullptr ? voice + done : nullptr, right != nullptr ? right + done : nullptr,
                        outL + done, outR + done, numSamples - done);
    morphShown = morphNow;
    if (engine.takeInputClips() > 0)
        inputClipped = true;

    // OUTPUT plus the preset's output trim after the Nord chain (clean, smoothed: this stage
    // is not part of the Nord; a preset change glides to the new trim, no click).
    outputGain.setTargetValue (gainOf (outputDb->load(), active.outputTrimDb));
    if (outputGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = outputGain.getNextValue();
            outL[i] *= g;
            if (outR != outL)
                outR[i] *= g;
        }
    }
    else
    {
        const float g = outputGain.getCurrentValue();
        juce::FloatVectorOperations::multiply (outL, g, numSamples);
        if (outR != outL)
            juce::FloatVectorOperations::multiply (outR, g, numSamples);
    }

    const float outPeak = output.getMagnitude (0, numSamples);
    if (outPeak > diagnostics.outputPeak)
        diagnostics.outputPeak = outPeak;

    for (int ch = output.getNumChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
}

// Host bypass: silence out (an instrument has no dry signal to pass), but keep the
// note state, so that no gate or drone hangs after un-bypass. The default JUCE bypass
// would pass the voice through undelayed and drop the note-offs.
void SydVocoderProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
        engine.handleMidi (meta.data, meta.numBytes);
    buffer.clear();
}

juce::AudioProcessorEditor* SydVocoderProcessor::createEditor()
{
    return new SydVocoderEditor (*this);
}
} // namespace syd

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new syd::SydVocoderProcessor();
}
