#pragma once

#include "plugin/PluginProcessor.h"
#include "plugin/ui/Skin.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace syd
{
// The designed interface on the background design (docs/ui/layout.md):
//   top stripe  preset display (number and name; author or the value of the control under
//               the mouse), preset menu, previous / next, VOICES on a two-digit LED display
//   red band    below the stripe on the right: HARDWARE (Micro / Off), ABOUT, DIAG; on the
//               left the notice of a newer version on lloydstellar.nl, when there is one
//   row 1       seven per-preset knobs plus Morph, labelled per preset
//   row 2       INPUT with CLIP LED, OUTPUT
// Everything is laid out at the base size of 900 x 672 logical px on one panel component;
// the editor scales that panel (75 to 200 %, aspect ratio locked). The window size is kept
// in the processor's state.
class SydVocoderEditor final : public juce::AudioProcessorEditor
{
public:
    static constexpr int baseWidth = 900, baseHeight = 672;
    static constexpr float minScale = 0.75f, maxScale = 2.0f;

    explicit SydVocoderEditor (SydVocoderProcessor&);
    ~SydVocoderEditor() override;

    void resized() override;
    void paint (juce::Graphics&) override {}

    // The preset menu: the presets in program order, numbered; presets whose name starts
    // with "Try:" go into a submenu "Try". Item id = program index + 1.
    static juce::PopupMenu presetMenu (const juce::StringArray& names, int current);

    // Test hooks.
    juce::Component& panelComponent();
    void openOverlay (bool about);
    void closeOverlays();
    void refresh(); // one editor timer tick
    bool isNoVoiceShown() const;
    enum class VoiceHelp { generic, live, logic }; // the routing steps in "No voice input"
    void setNoVoiceHelp (VoiceHelp); // normally chosen by the host
    bool isUpdateShown() const;
    void showUpdate (const juce::String& version); // as if lloydstellar.nl had this version

    class Panel;

private:
    SydVocoderProcessor& processor;
    ui::LookAndFeel lookAndFeel;
    std::unique_ptr<Panel> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SydVocoderEditor)
};
} // namespace syd
