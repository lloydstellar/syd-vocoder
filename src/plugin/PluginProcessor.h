#pragma once

#include "core/engine.h"
#include "core/preset.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <memory>
#include <vector>

namespace syd
{
// Syd Vocoder is an instrument: MIDI plays the internal carrier synth and the voice
// comes in through the host's sidechain. Left = voice (the Nord's Input L), right = the
// Nord's Input R (the voice's right channel in stereo-voice patches). The carrier is
// always the internal synth: the plugin forces C1 to it,
// also for presets whose patch used the sidechain as carrier. Ableton Live routes a
// VST3 instrument's sidechain to the main input bus, so the voice is read from the aux
// "Sidechain" bus only when a host enables it, otherwise from the main input. The LV2
// version has no sidechain bus (busesFor).
// The DSP is syd::Engine (src/core/engine.h): rate conversion to the 96 kHz island
// and the fixed Nord chain (syd::Chain), stereo out.
//
// Presets (presets/*.json, embedded as BinaryData) are parsed once in the constructor
// into immutable syd::Preset objects; they are also the host programs. A preset change
// stores its index in an atomic; processBlock picks it up at the start of a block and
// loads the patch there (no locks, no allocation on the audio thread).
class SydVocoderProcessor final : public juce::AudioProcessor,
                                  private juce::Timer
{
public:
    SydVocoderProcessor();
    ~SydVocoderProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Programs = the shipped presets. Any thread.
    int getNumPrograms() override { return std::max (1, static_cast<int> (presets.size())); }
    int getCurrentProgram() override { return currentProgram.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // What the host tells about the track and the buses (shown in DIAG).
    void updateTrackProperties (const TrackProperties&) override;
    void processorLayoutsChanged() override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &vst3Extensions; }

    // Host-visible parameters:
    //   knob1..knob7, morph  per-preset knobs, raw Nord positions 0..127 (labels per preset)
    //   input                gain in dB before the converter model, -24..+24, default 0: the
    //                        ADC drive in Micro mode, a clean gain in Off mode; with the clip
    //                        indicator. The preset's input trim is added.
    //   voices               1..32, default 4 (per-voice presets play at most 16); a preset
    //                        change keeps it
    //   output               clean gain in dB after the Nord chain, -24..+24, default 0,
    //                        standing in for the analog output stage; the preset's output
    //                        trim is added, so 0 dB plays every preset at the calibrated level
    //   hardware             Off / Micro (default): the converter models B1 and O12
    //   adcNoise, dryDroop   on / off (default on); masterVolume 0..127 (127)
    // The hardware settings belong to the instance, not to a preset.
    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    const Preset* preset (int index) const noexcept
    {
        return index >= 0 && index < static_cast<int> (presets.size()) ? presets[static_cast<std::size_t> (index)].get()
                                                                        : nullptr;
    }
    int numPresets() const noexcept { return static_cast<int> (presets.size()); }
    const juce::String& presetLoadErrors() const noexcept { return loadErrors; }
    // The patch the engine plays (tests only: read it while no block is processed).
    const Patch& loadedPatch() noexcept { return engine.chain().patch(); }
    // The converter settings the engine uses (tests only, as loadedPatch()).
    const Engine::Hardware& hardwareInUse() const noexcept { return engine.hardware(); }
    // Target gains of INPUT and OUTPUT with the active preset's trims (tests only, as loadedPatch()).
    float inputGainTarget() const noexcept { return inputGain.getTargetValue(); }
    float outputGainTarget() const noexcept { return outputGain.getTargetValue(); }

    // Message thread: reports the latency of the converter mode the audio thread uses
    // (setLatencySamples locks and notifies the host, so processBlock does not call it).
    // Called by a 10 Hz timer; public for the tests.
    void updateLatency();

    // State shown by the editor (written by the audio thread).
    std::atomic<bool> inputClipped { false }; // set when an input word reached full scale; the editor clears it
    std::atomic<int> morphShown { 0 };        // Morph as played (knob, aftertouch or CC: the last one wins)

    // Editor window size as a factor of the base size (0.75..2), saved with the state.
    std::atomic<float> editorScale { 1.0f };

    // Development diagnostics, shown in the editor: what the host actually delivers.
    struct Diagnostics
    {
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<int> blockSize { 0 };
        std::atomic<int64_t> blocks { 0 };
        std::atomic<int64_t> midiEvents { 0 };
        std::array<std::atomic<bool>, 2> inputEnabled {};
        std::array<std::atomic<int>, 2> inputChannels {};
        std::array<std::atomic<float>, 2> inputPeak {}; // max |x| since last read by the editor
        std::atomic<int> outputChannels { 0 };
        std::atomic<int> voiceSource { -1 };            // input bus used for the voice, -1 = none
        std::atomic<int> latency { 0 };                 // latency of the mode in use, host samples
        std::atomic<bool> micro { false };              // hardware character in use
        std::atomic<bool> rateSupported { false };
        std::atomic<float> outputPeak { 0.0f };         // max |out| since last read by the editor
        std::atomic<int> midiBusState { -1 };           // VST3 MIDI input bus as the host last set it: -1 never set, 0 off, 1 on
        std::atomic<int> midiBusCalls { 0 };            // how often the host set it
        std::atomic<int> layoutChanges { 0 };           // bus layouts the host set
    };
    Diagnostics diagnostics;

    // The track as the host describes it (updateTrackProperties). Message thread only.
    juce::String trackName;
    std::optional<juce::uint32> trackColour;
    int trackUpdates = 0;

    static constexpr const char* knobIds[Preset::numKnobs] = { "knob1", "knob2", "knob3", "knob4",
                                                               "knob5", "knob6", "knob7" };

private:
    static BusesProperties busesFor (WrapperType);
    void loadPresets();
    void selectPreset (int index, bool resetControls);
    void selectPresetLocked (int index, bool resetControls); // writerLock and a ControlWrite held

    // Seqlock between the threads that write presets and controls together (preset
    // change, state restore) and the audio thread: odd while a write is in progress.
    struct ControlWrite
    {
        explicit ControlWrite (std::atomic<uint32_t>& s) noexcept : seq (s) { seq.fetch_add (1, std::memory_order_acq_rel); }
        ~ControlWrite() { seq.fetch_add (1, std::memory_order_acq_rel); }
        std::atomic<uint32_t>& seq;
    };
    // In the saved state, for migrations. 2: INPUT and OUTPUT are relative to
    // the preset's level trims; a version-1 state is converted on load.
    static constexpr int stateVersion = 2;
    Controls readControls() const noexcept;
    Engine::Hardware readHardware() const noexcept;
    void applyControls (const Controls& c) noexcept;
    void timerCallback() override { updateLatency(); }

    // VST3 only: the host switching the MIDI input bus on or off. Needs the JUCE patch in
    // cmake/juce_patch.cmake; any thread.
    struct Vst3Extensions final : juce::VST3ClientExtensions
    {
        explicit Vst3Extensions (Diagnostics& d) : diag (d) {}
        void midiInputBusActivated (bool on) override
        {
            diag.midiBusState = on ? 1 : 0;
            ++diag.midiBusCalls;
        }
        Diagnostics& diag;
    };
    Vst3Extensions vst3Extensions { diagnostics };

    Engine engine; // all buffers sized in prepareToPlay; processBlock does not allocate

    std::vector<std::unique_ptr<Preset>> presets; // immutable after the constructor
    juce::String loadErrors;
    std::atomic<int> currentProgram { 0 };
    std::atomic<uint64_t> request { 0 }; // (seed << 32) | (preset index + 1); 0 = none yet
    std::atomic<uint64_t> requestCounter { 0 };
    std::atomic<uint32_t> controlSeq { 0 };
    std::mutex writerLock; // message-side writers only, never the audio thread

    // Audio thread state
    int activePreset = -1;
    uint64_t activeRequest = 0;
    Controls applied;
    int lastMorphParam = -1;
    int morphNow = 0;

    std::array<std::atomic<float>*, Preset::numKnobs> knobValues {};
    std::atomic<float>* morphValue = nullptr;
    std::atomic<float>* inputDb = nullptr;
    std::atomic<float>* voicesValue = nullptr;
    std::atomic<float>* outputDb = nullptr;
    std::atomic<float>* hardwareValue = nullptr;
    std::atomic<float>* adcNoiseValue = nullptr;
    std::atomic<float>* dryDroopValue = nullptr;
    std::atomic<float>* masterVolumeValue = nullptr;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inputGain { 1.0f }, outputGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SydVocoderProcessor)
};
} // namespace syd
