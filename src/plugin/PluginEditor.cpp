#include "plugin/PluginEditor.h"
#include "plugin/ui/Widgets.h"

#include <lloydstellar/UpdateCheck.h>

#include <array>
#include <utility>

namespace syd
{
namespace
{
constexpr int morphSlot = Preset::numKnobs;

// ---- Layout at the base size (900 x 672 logical px) --------------------------------------
// Measured on assets/ui/background@2x.jpg (divide by 2): top stripe y 22..88; red band
// y 88..205 between the stripe and the title band; title band y 205..341 on the left and
// 205..280 right of the notch; "lloyd stellar" x 722..835, y 302..373; left bar x 0..39
// down to y 432; bottom edge at y 668.
namespace layout
{
// Columns: eight label boxes, 101 px apart, centred in the window.
constexpr int gridLeft = 50, pitch = 101, boxWidth = 92;
constexpr int colLeft (int c) { return gridLeft + c * pitch; }
constexpr int colCentre (int c) { return colLeft (c) + boxWidth / 2; }

// Row 1: label boxes (two lines possible) and knobs. The boxes start 13 px below "stellar".
constexpr int row1BoxY = 386, row1BoxHeight = 30, row1KnobY = 458;
// Row 2: single-line label boxes and the fixed controls.
constexpr int row2BoxY = 522, row2BoxHeight = 22, row2KnobY = 586;
constexpr int knobBounds = 96; // the cap (64) plus room for the shadow and the Morph ring

// Top stripe (y 22..88): faces; components add a margin for the shadow.
constexpr int stripeY = 55; // centre line
const juce::Rectangle<int> lcdFace { gridLeft, 30, 488, 50 };
constexpr int bigButtonWidth = 40, bigButtonHeight = 34, buttonMargin = 6;
constexpr int menuX = 552, prevX = 604, nextX = 650;
const juce::Rectangle<int> ledFace { 718, 32, 66, 46 };
const juce::Rectangle<int> voicesCaption { 797, 31, 60, 12 };
constexpr int voicesButtonWidth = 24, voicesButtonHeight = 22, voicesUpX = 798, voicesDownX = 826, voicesButtonY = 47;

// Red band (y 88..205), right part: HARDWARE, ABOUT and DIAG on grid columns 5..7, below
// the menu, previous / next and VOICES; column 7 ends with the VOICES buttons (x 849).
// The block (label box, gap, button) is centred in the band.
constexpr int bandBoxY = 116, bandBoxHeight = 22, bandControlY = 164;
constexpr int hardwareColumn = 5, aboutColumn = 6, diagColumn = 7;
constexpr int smallButtonWidth = 34, smallButtonHeight = 24;
// The update notice, left in the band over columns 0..2, level with the band's label boxes
// and buttons. Only shown when lloydstellar.nl has a newer version.
const juce::Rectangle<int> updateNotice { gridLeft, bandBoxY, 2 * pitch + boxWidth, 60 };

// Row 2 details.
constexpr int clipLedDiameter = 11;
} // namespace layout

juce::Rectangle<int> centred (int w, int h, int cx, int cy) { return { cx - w / 2, cy - h / 2, w, h }; }

juce::String twoDigits (int n) { return n < 10 ? "0" + juce::String (n) : juce::String (n); }

juce::String signedDb (double v) { return (v > 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; }

// ---- Overlays -----------------------------------------------------------------------------

// A web link in an overlay: amber, always underlined, brighter under the mouse, hand cursor.
class LinkButton final : public juce::HyperlinkButton
{
public:
    LinkButton (const juce::String& text, const juce::URL& url) : juce::HyperlinkButton (text, url)
    {
        setFont (linkFont(), false, juce::Justification::centredLeft);
    }

    static juce::Font linkFont() { return ui::font (ui::FontRole::lcdLine, 14.0f); }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto colour = highlighted ? ui::colours::morphArc.brighter (0.35f) : ui::colours::morphArc;
        const auto f = linkFont();
        g.setColour (colour);
        g.setFont (f);
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centredLeft, false);
        const float w = juce::GlyphArrangement::getStringWidth (f, getButtonText());
        const float y = static_cast<float> (getHeight()) * 0.5f + f.getAscent() * 0.5f + 0.5f;
        g.fillRect (juce::Rectangle<float> (0.0f, y, w, 1.0f));
    }
};

class AboutOverlay final : public ui::Overlay
{
public:
    explicit AboutOverlay (const juce::URL& downloadPage) : download ({}, downloadPage)
    {
        panel = centred (580, 310, SydVocoderEditor::baseWidth / 2, SydVocoderEditor::baseHeight / 2);
        addAndMakeVisible (website);
        addChildComponent (download);
        checkUpdates.onClick = [this] {
            if (onCheckUpdates)
                onCheckUpdates (checkUpdates.getToggleState());
        };
        addAndMakeVisible (checkUpdates);
    }

    // The setting as it is now (shared by all Lloyd Stellar plugins, so read on opening).
    void showSetting (bool on) { checkUpdates.setToggleState (on, juce::dontSendNotification); }

    // A newer version on lloydstellar.nl, or empty.
    void setUpdate (const juce::String& version)
    {
        download.setButtonText ("Download version " + version);
        download.setVisible (version.isNotEmpty());
        resized();
    }

    std::function<void (bool)> onCheckUpdates;

    void layout() override
    {
        // The website follows "by Lloyd Stellar," on the version line.
        auto line = content().withTrimmedTop (34).withHeight (22);
        const auto f = LinkButton::linkFont();
        const int x = juce::GlyphArrangement::getStringWidthInt (f, versionLine() + " ");
        const int w = juce::GlyphArrangement::getStringWidthInt (f, website.getButtonText()) + 2;
        website.setBounds (line.getX() + x, line.getY(), w, line.getHeight());

        // The setting left of CLOSE, the download link right of it.
        const int rowY = panel.getBottom() - 30;
        checkUpdates.setBounds (content().getX() - 4, rowY - 12, 190, 24);
        const int dw = juce::GlyphArrangement::getStringWidthInt (f, download.getButtonText()) + 2;
        download.setBounds (content().getRight() - dw, rowY - 11, dw, 22);
    }

    void paint (juce::Graphics& g) override
    {
        Overlay::paint (g);
        auto r = content();
        g.setColour (ui::colours::labelText);
        g.setFont (ui::font (ui::FontRole::label, 26.0f));
        g.drawText ("Syd Vocoder", r.removeFromTop (34), juce::Justification::centredLeft);
        g.setColour (ui::colours::labelDim);
        g.setFont (ui::font (ui::FontRole::lcdLine, 14.0f));
        g.drawText (versionLine(), r.removeFromTop (22), juce::Justification::centredLeft);
        r.removeFromTop (14);

        const char* paragraphs[] = {
            "Inspired by the classic vocoder of the Clavia Nord Modular. Syd Vocoder is not affiliated with "
            "Clavia DMI AB. Nord and Nord Modular are trademarks of Clavia DMI AB.",
            "The presets are based on Nord Modular vocoder patches shared by their authors. Each preset names its author.",
            "Syd Vocoder is free software: you can redistribute it and modify it under the terms of the GNU Affero "
            "General Public License, version 3 (AGPLv3). It comes with no warranty.",
            "Built with JUCE. Fonts: Noto Sans and Noto Sans Mono, SIL Open Font License 1.1.",
        };
        g.setFont (ui::font (ui::FontRole::lcdLine, 13.5f));
        g.setColour (ui::colours::labelText);
        for (const char* p : paragraphs)
        {
            juce::AttributedString s;
            s.append (p, ui::font (ui::FontRole::lcdLine, 13.5f), ui::colours::labelText);
            s.setLineSpacing (2.0f);
            juce::TextLayout tl;
            tl.createLayout (s, static_cast<float> (r.getWidth()));
            tl.draw (g, r.removeFromTop (static_cast<int> (std::ceil (tl.getHeight()))).toFloat());
            r.removeFromTop (12);
        }
    }

private:
    static juce::String versionLine() { return "Version " + juce::String (JucePlugin_VersionString) + ", by Lloyd Stellar,"; }

    LinkButton website { "lloydstellar.nl", juce::URL ("https://lloydstellar.nl") };
    LinkButton download;
    juce::ToggleButton checkUpdates { "Check for updates" };
};

class DiagOverlay final : public ui::Overlay
{
public:
    explicit DiagOverlay (SydVocoderProcessor& p)
        : microAttachment (p.parameters, "hardware", microToggle),
          noiseAttachment (p.parameters, "adcNoise", noiseToggle),
          droopAttachment (p.parameters, "dryDroop", droopToggle),
          volumeAttachment (p.parameters, "masterVolume", volumeSlider)
    {
        panel = centred (780, 420, SydVocoderEditor::baseWidth / 2, SydVocoderEditor::baseHeight / 2);
        view.setFont (ui::font (ui::FontRole::lcdLine, 13.0f));
        view.setColour (juce::Label::textColourId, juce::Colour (0xff9fe08a));
        view.setJustificationType (juce::Justification::topLeft);
        view.setBorderSize ({});
        addAndMakeVisible (view);
        for (auto* b : { &microToggle, &noiseToggle, &droopToggle })
            addAndMakeVisible (*b);
        volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
        // Set here: the text box takes its colours when it is created, before this overlay
        // has a parent with the editor's LookAndFeel.
        volumeSlider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff100c0e));
        volumeSlider.setColour (juce::Slider::textBoxTextColourId, ui::colours::labelText);
        volumeSlider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (volumeSlider);
        volumeLabel.setFont (ui::font (ui::FontRole::label, 12.0f));
        volumeLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (volumeLabel);
        note.setFont (ui::font (ui::FontRole::lcdLine, 12.0f));
        note.setColour (juce::Label::textColourId, ui::colours::labelDim);
        note.setText ("Micro hardware models the Micro Modular's converters and changes the latency. "
                      "Some hosts apply a new latency only after playback stops.",
                      juce::dontSendNotification);
        addAndMakeVisible (note);
    }

    void paint (juce::Graphics& g) override
    {
        Overlay::paint (g);
        auto r = content();
        g.setColour (ui::colours::labelText);
        g.setFont (ui::font (ui::FontRole::label, 16.0f));
        g.drawText ("Diagnostics", r.removeFromTop (24), juce::Justification::centredLeft);
        g.setFont (ui::font (ui::FontRole::label, 13.0f));
        g.drawText ("Hardware", hardwareTitle, juce::Justification::centredLeft);
    }

    void layout() override
    {
        auto r = content();
        r.removeFromTop (30);
        auto hw = r.removeFromBottom (86);
        view.setBounds (r);
        hardwareTitle = hw.removeFromTop (22);
        auto row = hw.removeFromTop (30);
        microToggle.setBounds (row.removeFromLeft (150));
        noiseToggle.setBounds (row.removeFromLeft (110));
        droopToggle.setBounds (row.removeFromLeft (110));
        volumeLabel.setBounds (row.removeFromLeft (100));
        volumeSlider.setBounds (row.removeFromLeft (240).reduced (6, 2));
        note.setBounds (hw);
    }

    void setText (const juce::String& t)
    {
        if (t != view.getText())
            view.setText (t, juce::dontSendNotification);
    }

private:
    juce::Label view, volumeLabel { {}, "Micro volume" }, note;
    juce::ToggleButton microToggle { "Micro hardware" }, noiseToggle { "ADC noise" }, droopToggle { "DAC droop" };
    juce::Slider volumeSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::AudioProcessorValueTreeState::ButtonAttachment microAttachment, noiseAttachment, droopAttachment;
    juce::AudioProcessorValueTreeState::SliderAttachment volumeAttachment;
    juce::Rectangle<int> hardwareTitle;
};

// Shown over the panel while no voice comes in (no input bus enabled, or in the Audio Unit
// no signal yet), which usually means the sidechain is not set up. It explains where the
// plugin belongs and how to route the voice, with the steps for Live or Logic Pro when the
// host is one of them.
class NoVoiceOverlay final : public ui::Overlay
{
public:
    using Help = SydVocoderEditor::VoiceHelp;

    NoVoiceOverlay() { setPanel(); }

    void setHelp (Help h)
    {
        if (std::exchange (help, h) == h)
            return;
        setPanel();
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        Overlay::paint (g);
        auto r = content();
        g.setColour (ui::colours::labelText);
        g.setFont (ui::font (ui::FontRole::label, 22.0f));
        g.drawText ("No voice input", r.removeFromTop (32), juce::Justification::centredLeft);
        r.removeFromTop (8);

        juce::StringArray paragraphs;
        if (help == Help::live)
            paragraphs = { "Syd Vocoder is an instrument. It belongs on a MIDI track, not on your vocal track. "
                           "The MIDI track plays the synth, and your voice reaches Syd Vocoder through its sidechain.",
                           "To connect your voice:",
                           "1.  In the title bar of the Syd Vocoder device, click the sidechain toggle and switch Sidechain on.",
                           "2.  Set Audio From to the audio track with your dry vocal.",
                           "3.  On that audio track, set Monitor to In.",
                           "This message closes by itself as soon as your voice comes in." };
        else if (help == Help::logic)
            paragraphs = { "Syd Vocoder is an instrument. It belongs on a software instrument track, not on your vocal track. "
                           "The instrument track plays the synth, and your voice reaches Syd Vocoder through its side chain.",
                           "To connect your voice:",
                           "1.  In the header of the Syd Vocoder plug-in window, open the Side Chain menu.",
                           "2.  Choose the audio track with your dry vocal, or the audio input of your microphone.",
                           "3.  Play the vocal and some notes on the instrument track.",
                           "This message closes by itself as soon as your voice comes in." };
        else
            paragraphs = { "Syd Vocoder is an instrument. Put it on an instrument (MIDI) track, not on your vocal track, "
                           "and send your dry vocal to its sidechain input.",
                           "The manual shows how to do this in your host (section 4, Other hosts).",
                           "This message closes by itself as soon as your voice comes in." };

        for (const auto& p : paragraphs)
        {
            juce::AttributedString s;
            s.append (p, ui::font (ui::FontRole::lcdLine, 14.0f), ui::colours::labelText);
            s.setLineSpacing (2.0f);
            juce::TextLayout tl;
            tl.createLayout (s, static_cast<float> (r.getWidth()));
            tl.draw (g, r.removeFromTop (static_cast<int> (std::ceil (tl.getHeight()))).toFloat());
            r.removeFromTop (p.startsWith ("To connect") || p.startsWith ("1.") || p.startsWith ("2.") ? 4 : 12);
        }
    }

private:
    // The Live and Logic texts have the routing steps and need a taller panel.
    void setPanel() { panel = centred (600, help != Help::generic ? 330 : 240, SydVocoderEditor::baseWidth / 2, SydVocoderEditor::baseHeight / 2); }

    Help help = Help::generic;
};
} // namespace

// ---- The panel ----------------------------------------------------------------------------

class SydVocoderEditor::Panel final : public juce::Component,
                                      private juce::Timer
{
public:
    explicit Panel (SydVocoderProcessor& p)
        : processor (p),
          inputAttachment (p.parameters, "input", inputKnob),
          outputAttachment (p.parameters, "output", outputKnob),
          hardwareAttachment (p.parameters, "hardware", hardwareButton)
    {
        using namespace layout;
        setOpaque (true);

        // ---- top stripe ----
        presetDisplay.onClick = [this] { showMenu(); };
        // Drag or wheel on the display: up is the next preset, stopping at the first and last.
        presetDisplay.onStep = [this] (int d) {
            const int now = processor.getCurrentProgram();
            const int next = juce::jlimit (0, processor.numPresets() - 1, now + d);
            if (next != now)
                selectPreset (next);
        };
        addAndMakeVisible (presetDisplay);
        menuButton.onClick = [this] { showMenu(); };
        prevButton.onClick = [this] { stepPreset (-1); };
        nextButton.onClick = [this] { stepPreset (1); };
        // Held down, previous and next repeat: after 400 ms, then every 150 ms.
        prevButton.setRepeatSpeed (400, 150);
        nextButton.setRepeatSpeed (400, 150);
        voicesUp.onClick = [this] { stepVoices (1); };
        voicesDown.onClick = [this] { stepVoices (-1); };
        // Held down, the buttons repeat: after 400 ms, then every 80 ms.
        voicesUp.setRepeatSpeed (400, 80);
        voicesDown.setRepeatSpeed (400, 80);
        // Drag or wheel on the display; a drag is one gesture for the host.
        voicesDisplay.onDragStart = [this] { voicesDragging = true; };
        voicesDisplay.onDragEnd = [this] {
            voicesDragging = false;
            if (std::exchange (voicesGesture, false))
                voicesParameter().endChangeGesture();
        };
        voicesDisplay.onStep = [this] (int d) { stepVoices (d); };
        voicesDisplay.onReset = [this] { setVoices (voicesParameter().getNormalisableRange().convertFrom0to1 (voicesParameter().getDefaultValue())); };
        for (auto* b : { &menuButton, &prevButton, &nextButton, &voicesUp, &voicesDown })
            addAndMakeVisible (*b);
        addAndMakeVisible (voicesDisplay);
        addAndMakeVisible (voicesCaption);

        // ---- row 1: seven knobs and Morph ----
        for (int k = 0; k <= Preset::numKnobs; ++k)
        {
            auto& s = *knobs[static_cast<std::size_t> (k)];
            addAndMakeVisible (s);
            addAndMakeVisible (knobLabels[static_cast<std::size_t> (k)]);
            knobAttachments[static_cast<std::size_t> (k)] = std::make_unique<SliderAttachment> (
                processor.parameters, k == morphSlot ? juce::String ("morph") : juce::String (SydVocoderProcessor::knobIds[k]), s);
        }

        // ---- row 2 and the red band: fixed controls ----
        inputKnob.setDoubleClickReturnValue (true, 0.0);
        outputKnob.setDoubleClickReturnValue (true, 0.0);
        for (auto* c : std::initializer_list<juce::Component*> { &inputKnob, &outputKnob, &inputLabel, &clipLabel, &clipLed,
                                                                 &hardwareLabel, &hardwareButton, &microLed, &offLed,
                                                                 &microText, &offText, &aboutLabel, &aboutButton,
                                                                 &diagLabel, &diagButton, &outputLabel })
            addAndMakeVisible (*c);
        inputLabel.set ("Input", true);
        clipLabel.set ("Clip", true);
        hardwareLabel.set ("Hardware", true);
        aboutLabel.set ("About", true);
        diagLabel.set ("Diag", true);
        outputLabel.set ("Output", true);
        hardwareButton.setClickingTogglesState (true);
        aboutButton.onClick = [this] { openOverlay (true); };
        diagButton.onClick = [this] { openOverlay (false); };

        updateNotice.onClick = [] { downloadPage().launchInDefaultBrowser(); };
        addChildComponent (updateNotice);
        about.onCheckUpdates = [this] (bool on) {
            lloydstellar::UpdateCheck::setEnabled (on);
            startUpdateCheck();
        };

        about.onClose = [this] { about.setVisible (false); };
        diag.onClose = [this] { diag.setVisible (false); };
        noVoice.onClose = [this] {
            noVoice.setVisible (false);
            noVoiceClosed = true;
        };
        const juce::PluginHostType host;
        noVoice.setHelp (host.isAbletonLive() ? SydVocoderEditor::VoiceHelp::live
                         : host.isLogic()     ? SydVocoderEditor::VoiceHelp::logic
                                              : SydVocoderEditor::VoiceHelp::generic);
        addChildComponent (about);
        addChildComponent (diag);
        addChildComponent (noVoice);

        setSize (SydVocoderEditor::baseWidth, SydVocoderEditor::baseHeight);
        showPreset (processor.getCurrentProgram());
        timerCallback();
        startTimerHz (30);
    }

    ~Panel() override { stopTimer(); }

    void paint (juce::Graphics& g) override { ui::skin().drawBackground (g, getLocalBounds().toFloat()); }

    void resized() override
    {
        using namespace layout;
        const int m = PresetDisplay::margin;
        presetDisplay.setBounds (lcdFace.expanded (m));
        auto bigButton = [] (int x) {
            return juce::Rectangle<int> (x, stripeY - bigButtonHeight / 2, bigButtonWidth, bigButtonHeight).expanded (buttonMargin);
        };
        menuButton.setBounds (bigButton (menuX));
        prevButton.setBounds (bigButton (prevX));
        nextButton.setBounds (bigButton (nextX));
        voicesDisplay.setBounds (ledFace.expanded (ui::LedDisplay::margin));
        voicesCaption.setBounds (layout::voicesCaption);
        voicesUp.setBounds (juce::Rectangle<int> (voicesUpX, voicesButtonY, voicesButtonWidth, voicesButtonHeight).expanded (buttonMargin));
        voicesDown.setBounds (juce::Rectangle<int> (voicesDownX, voicesButtonY, voicesButtonWidth, voicesButtonHeight).expanded (buttonMargin));

        for (int k = 0; k <= Preset::numKnobs; ++k)
        {
            knobLabels[static_cast<std::size_t> (k)].setBounds (colLeft (k), row1BoxY, boxWidth, row1BoxHeight);
            knobs[static_cast<std::size_t> (k)]->setBounds (centred (knobBounds, knobBounds, colCentre (k), row1KnobY));
        }

        auto box2 = [] (int c) { return juce::Rectangle<int> (colLeft (c), row2BoxY, boxWidth, row2BoxHeight); };
        inputLabel.setBounds (box2 (0));
        inputKnob.setBounds (centred (knobBounds, knobBounds, colCentre (0), row2KnobY));
        clipLabel.setBounds (box2 (1));
        clipLed.setBounds (centred (40, 40, colCentre (1), row2KnobY));

        auto bandBox = [] (int c) { return juce::Rectangle<int> (colLeft (c), bandBoxY, boxWidth, bandBoxHeight); };
        hardwareLabel.setBounds (bandBox (hardwareColumn));
        const int hx = colLeft (hardwareColumn);
        hardwareButton.setBounds (juce::Rectangle<int> (hx + 4, bandControlY - smallButtonHeight / 2, smallButtonWidth, smallButtonHeight)
                                      .expanded (buttonMargin));
        microLed.setBounds (centred (24, 24, hx + 52, bandControlY - 9));
        offLed.setBounds (centred (24, 24, hx + 52, bandControlY + 9));
        microText.setBounds (hx + 60, bandControlY - 16, 40, 14);
        offText.setBounds (hx + 60, bandControlY + 2, 40, 14);

        aboutLabel.setBounds (bandBox (aboutColumn));
        aboutButton.setBounds (centred (smallButtonWidth, smallButtonHeight, colCentre (aboutColumn), bandControlY).expanded (buttonMargin));
        diagLabel.setBounds (bandBox (diagColumn));
        diagButton.setBounds (centred (smallButtonWidth, smallButtonHeight, colCentre (diagColumn), bandControlY).expanded (buttonMargin));
        updateNotice.setBounds (layout::updateNotice);

        outputLabel.setBounds (box2 (7));
        outputKnob.setBounds (centred (knobBounds, knobBounds, colCentre (7), row2KnobY));

        about.setBounds (getLocalBounds());
        diag.setBounds (getLocalBounds());
        noVoice.setBounds (getLocalBounds());
    }

    void refresh() { timerCallback(); }

    void closeOverlays()
    {
        about.setVisible (false);
        diag.setVisible (false);
    }

    bool isNoVoiceShown() const { return noVoice.isVisible(); }
    bool isUpdateShown() const { return updateNotice.isVisible(); }

    // Shows (or with an empty version, hides) the notice and the link in ABOUT.
    void showUpdate (const juce::String& version)
    {
        updateNotice.setVersion (version);
        about.setUpdate (version);
    }
    void setNoVoiceHelp (SydVocoderEditor::VoiceHelp h) { noVoice.setHelp (h); }

    void openOverlay (bool showAbout)
    {
        if (showAbout)
            about.showSetting (lloydstellar::UpdateCheck::isEnabled());
        (showAbout ? static_cast<juce::Component&> (about) : diag).setVisible (true);
        (showAbout ? static_cast<juce::Component&> (diag) : about).setVisible (false);
        updateDiagnostics();
    }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    // The update check (github.com/lloydstellar/update-check): at most one request a day
    // for all Lloyd Stellar plugins together, nothing sent but the request. Started when the
    // window is first on screen (JUCE's LV2 build step creates an editor that never is),
    // and again when the setting changes. Never without a host, as in the tests.
    void startUpdateCheck()
    {
        showUpdate ({});
        updates = std::make_unique<lloydstellar::UpdateCheck> (updateId, JucePlugin_VersionString);
        if (processor.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
            updates->start ([this] (const juce::String& v) { showUpdate (v); });
    }
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using PresetDisplay = ui::PresetDisplay;

    // ---- presets ----

    void showMenu()
    {
        juce::StringArray names;
        for (int i = 0; i < processor.numPresets(); ++i)
            names.add (processor.preset (i)->name);
        auto menu = SydVocoderEditor::presetMenu (names, processor.getCurrentProgram());
        menu.setLookAndFeel (&getLookAndFeel());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetDisplay),
                            [safe = juce::Component::SafePointer<Panel> (this)] (int id) {
                                if (safe != nullptr && id > 0)
                                    safe->selectPreset (id - 1);
                            });
    }

    void selectPreset (int i)
    {
        if (processor.preset (i) == nullptr)
            return;
        processor.setCurrentProgram (i);
        processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
        showPreset (i);
    }

    void stepPreset (int delta)
    {
        const int n = processor.numPresets();
        selectPreset (((processor.getCurrentProgram() + delta) % n + n) % n);
    }

    juce::RangedAudioParameter& voicesParameter() { return *processor.parameters.getParameter ("voices"); }

    void stepVoices (int delta)
    {
        const auto& p = voicesParameter();
        setVoices (p.getNormalisableRange().convertFrom0to1 (p.getValue()) + static_cast<float> (delta));
    }

    // Outside a drag every change is its own gesture; in a drag the first change opens one.
    void setVoices (float v)
    {
        auto& p = voicesParameter();
        const auto& range = p.getNormalisableRange();
        const float now = range.convertFrom0to1 (p.getValue());
        const float next = juce::jlimit (range.start, range.end, v);
        if (juce::approximatelyEqual (next, now))
            return;
        if (! voicesGesture)
            p.beginChangeGesture();
        p.setValueNotifyingHost (range.convertTo0to1 (next));
        if (voicesDragging)
            voicesGesture = true;
        else
            p.endChangeGesture();
    }

    void showPreset (int index)
    {
        const auto* p = processor.preset (index);
        if (p == nullptr)
            return;
        shownPreset = index;
        presetName = twoDigits (index + 1) + "  " + juce::String (p->name);
        presetCredit = "by " + juce::String (p->credit);
        for (int k = 0; k <= Preset::numKnobs; ++k)
        {
            const auto& kn = k == morphSlot ? p->morph : p->knobs[static_cast<std::size_t> (k)];
            const bool used = kn.count > 0;
            auto& knob = *knobs[static_cast<std::size_t> (k)];
            juce::String label = used ? juce::String (kn.label) : juce::String();
            if (k == morphSlot)
                label = used ? "Morph\n" + label : juce::String ("Morph");
            knobLabels[static_cast<std::size_t> (k)].set (label, used);
            knob.setEnabled (used);
            knob.setAlpha (used ? 1.0f : 0.4f);
            // Double-click returns to the preset's stored value.
            knob.setDoubleClickReturnValue (true, static_cast<double> (kn.initial));
        }
        presetDisplay.setLines (presetName, presetCredit);
    }

    // ---- values in the display ----

    juce::String knobText (int knob) const
    {
        const auto* p = processor.preset (processor.getCurrentProgram());
        if (p == nullptr)
            return {};
        const auto& k = knob == morphSlot ? p->morph : p->knobs[static_cast<std::size_t> (knob)];
        const int pos = juce::roundToInt (knobs[static_cast<std::size_t> (knob)]->getValue());
        if (knob == morphSlot)
        {
            juce::String t = "Morph";
            if (k.count > 0)
                t << " " << juce::String (k.label);
            t << ": " << pos;
            if (p->morphMidi == Preset::MorphMidi::aftertouch)
                t << " (aftertouch)";
            else if (p->morphMidi == Preset::MorphMidi::cc)
                t << " (CC " << p->morphCc << ")";
            return t;
        }
        if (k.count == 0)
            return "Not used in this preset";
        // The Nord parameter value this knob position gives (the Nord's knob law).
        const auto& tg = k.targets[0];
        return juce::String (k.label) + ": " + juce::String (knobValue (pos, tg.lo, tg.hi));
    }

    juce::String voicesText() const
    {
        const int v = juce::roundToInt (processor.parameters.getRawParameterValue ("voices")->load());
        juce::String t = "Voices: " + juce::String (v);
        const auto* p = processor.preset (processor.getCurrentProgram());
        if (p != nullptr && p->base.archSynthesis == pv::synthPerVoice && v > 16)
            t << " (this preset plays 16)";
        return t;
    }

    // The control under the mouse (or being dragged) and the text it shows in line 2.
    juce::String hoverText (const juce::Component*& source) const
    {
        for (int k = 0; k <= Preset::numKnobs; ++k)
            if (knobs[static_cast<std::size_t> (k)]->isMouseOverOrDragging())
                return source = knobs[static_cast<std::size_t> (k)].get(), knobText (k);
        if (inputKnob.isMouseOverOrDragging())
            return source = &inputKnob, "Input: " + signedDb (inputKnob.getValue());
        if (outputKnob.isMouseOverOrDragging())
            return source = &outputKnob, "Output: " + signedDb (outputKnob.getValue());
        if (hardwareButton.isMouseOver())
            return source = &hardwareButton, juce::String ("Hardware: ") + (hardwareButton.getToggleState() ? "Micro" : "Off");
        if (voicesUp.isMouseOver() || voicesDown.isMouseOver() || voicesDisplay.isMouseOverOrDragging())
            return source = &voicesUp, voicesText();
        if (prevButton.isMouseOver())
            return source = &prevButton, juce::String ("Previous preset");
        if (nextButton.isMouseOver())
            return source = &nextButton, juce::String ("Next preset");
        if (menuButton.isMouseOver())
            return source = &menuButton, juce::String ("Preset list");
        if (aboutButton.isMouseOver())
            return source = &aboutButton, juce::String ("About Syd Vocoder");
        if (diagButton.isMouseOver())
            return source = &diagButton, juce::String ("Diagnostics and hardware settings");
        if (updateNotice.isMouseOver())
            return source = &updateNotice, "Download version " + updateNotice.getVersion() + " from lloydstellar.nl";
        source = nullptr;
        return {};
    }

    // ---- timer: 30 Hz ----

    void timerCallback() override
    {
        if (processor.getCurrentProgram() != shownPreset)
            showPreset (processor.getCurrentProgram());

        if (updates == nullptr && isShowing())
            startUpdateCheck();

        // Line 2: the author, or the value of the control under the mouse.
        const juce::Component* src = nullptr;
        const auto hover = hoverText (src);
        presetDisplay.setLines (presetName, src != nullptr ? hover : presetCredit);

        voicesDisplay.setValue (juce::roundToInt (processor.parameters.getRawParameterValue ("voices")->load()));

        if (processor.inputClipped.exchange (false))
            clipHold = 15; // half a second
        clipLed.setLit (clipHold > 0);
        clipHold = std::max (0, clipHold - 1);

        const bool micro = hardwareButton.getToggleState();
        microLed.setLit (micro);
        offLed.setLit (! micro);

        // Morph as played (knob, aftertouch or CC) on the amber arc around Morph.
        const int played = processor.morphShown.load();
        if (played != morphPlayed)
        {
            morphPlayed = played;
            knobs[morphSlot]->getProperties().set ("played", played / 127.0);
            knobs[morphSlot]->repaint();
        }

        if (diag.isVisible() && (++diagTick & 1) == 0)
            updateDiagnostics();

        updateNoVoice();
    }

    // The "No voice input" message: shown after two seconds in which the host runs the
    // plugin without any input bus enabled, closed as soon as an input carries the voice.
    // Closed by hand, it stays closed until a voice input has come and gone again. ABOUT
    // and DIAG take precedence, so DIAG can be used to check the routing.
    // The Audio Unit always has both buses enabled, so there the test is the signal: the
    // host has sent MIDI but no input has carried anything since the plugin was created.
    // Once a voice has come in it never shows again, so pauses in the vocal do not bring
    // it back.
    void updateNoVoice()
    {
        const auto& d = processor.diagnostics;
        const bool missing = d.blocks.load() > 0
                          && (processor.sumsInputs() ? d.midiEvents.load() > 0 && ! d.voiceSeen.load()
                                                     : d.voiceSource.load() < 0);
        noVoiceTicks = missing ? noVoiceTicks + 1 : 0;
        if (! missing)
            noVoiceClosed = false;
        const bool show = noVoiceTicks >= noVoiceDelayTicks && ! noVoiceClosed && ! about.isVisible() && ! diag.isVisible();
        if (show != noVoice.isVisible())
            noVoice.setVisible (show);
    }

    void updateDiagnostics()
    {
        if (! diag.isVisible())
            return;
        auto& d = processor.diagnostics;
        auto db = [] (float peak) {
            return peak > 0.0f ? juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dBFS" : juce::String ("silent");
        };
        juce::String t;
        t << "Host: " << juce::PluginHostType().getHostDescription() << "   Sample rate: "
          << juce::String (d.sampleRate.load(), 0) << " Hz   Block: " << d.blockSize.load() << "\n";
        t << "Audio blocks processed: " << juce::String (d.blocks.load())
          << "   MIDI events: " << juce::String (d.midiEvents.load()) << "\n";
        const char* names[] = { "Main input", "Sidechain" };
        for (size_t b = 0; b < 2; ++b)
        {
            // Peak since the last read, read and reset atomically by the editor.
            peakHold[b] = d.inputPeak[b].exchange (0.0f);
            t << names[b] << " (bus " << (int) b << "): " << (d.inputEnabled[b].load() ? "enabled" : "DISABLED") << ", "
              << d.inputChannels[b].load() << " ch, " << db (peakHold[b]) << "\n";
        }
        t << "Output: " << d.outputChannels.load() << " ch\n";
        const int src = d.voiceSource.load();
        t << "Voice read from: "
          << (src == 2 ? "Main input + Sidechain (Audio Unit)" : src == 1 ? "Sidechain" : src == 0 ? "Main input" : "nothing (no input bus enabled)")
          << "\n";
        t << "Vocoder output: " << db (d.outputPeak.exchange (0.0f)) << "   Hardware: " << (d.micro.load() ? "Micro" : "Off")
          << "   Latency: " << d.latency.load() << " samples"
          << (d.rateSupported.load() ? "" : "   SAMPLE RATE NOT SUPPORTED") << "\n";
        t << "Morph as played: " << processor.morphShown.load();
        if (const auto* p = processor.preset (processor.getCurrentProgram()))
        {
            t << "   Preset: " << p->id << " (" << p->status << ")";
            auto trim = [] (double v) { return (v >= 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; };
            t << "\nLevel trims: input " << trim (p->inputTrimDb) << ", output " << trim (p->outputTrimDb)
              << (p->calibrated ? "" : " (not calibrated)");
        }
        if (processor.presetLoadErrors().isNotEmpty())
            t << "\nPreset errors: " << processor.presetLoadErrors();
        diag.setText (t);
    }

    SydVocoderProcessor& processor;
    int shownPreset = -1, clipHold = 0, morphPlayed = -1, diagTick = 0;
    juce::String presetName, presetCredit;
    std::array<float, 2> peakHold {};

    PresetDisplay presetDisplay;
    ui::PanelButton menuButton { {}, "menu", layout::buttonMargin }, prevButton { {}, "left", layout::buttonMargin },
        nextButton { {}, "right", layout::buttonMargin }, voicesUp { {}, "up", layout::buttonMargin },
        voicesDown { {}, "down", layout::buttonMargin };
    ui::LedDisplay voicesDisplay;
    bool voicesDragging = false, voicesGesture = false;
    ui::PanelText voicesCaption { "VOICES" };

    std::array<std::unique_ptr<ui::Knob>, Preset::numKnobs + 1> knobs { std::make_unique<ui::Knob>(), std::make_unique<ui::Knob>(),
                                                                        std::make_unique<ui::Knob>(), std::make_unique<ui::Knob>(),
                                                                        std::make_unique<ui::Knob>(), std::make_unique<ui::Knob>(),
                                                                        std::make_unique<ui::Knob>(), std::make_unique<ui::Knob> (true) };
    std::array<ui::LabelBox, Preset::numKnobs + 1> knobLabels;
    std::array<std::unique_ptr<SliderAttachment>, Preset::numKnobs + 1> knobAttachments;

    ui::Knob inputKnob, outputKnob;
    ui::LabelBox inputLabel, clipLabel, hardwareLabel, aboutLabel, diagLabel, outputLabel;
    ui::Led clipLed { "led-red", juce::Colour (0xffff3020), layout::clipLedDiameter };
    ui::PanelButton hardwareButton { {}, {}, layout::buttonMargin }, aboutButton { {}, {}, layout::buttonMargin },
        diagButton { {}, {}, layout::buttonMargin };
    ui::Led microLed { "led-green", juce::Colour (0xff3cf06a), 8.0f }, offLed { "led-green", juce::Colour (0xff3cf06a), 8.0f };
    ui::PanelText microText { "MICRO" }, offText { "OFF" };
    SliderAttachment inputAttachment, outputAttachment;
    ButtonAttachment hardwareAttachment;

    ui::UpdateNotice updateNotice;

    // The key in lloydstellar.nl/updates.json and the page name, lloydstellar.nl/syd-vocoder.html.
    static constexpr const char* updateId = "syd-vocoder";
    static juce::URL downloadPage() { return lloydstellar::UpdateCheck (updateId, {}).downloadPage(); }
    AboutOverlay about { downloadPage() };
    DiagOverlay diag { processor };
    NoVoiceOverlay noVoice;
    static constexpr int noVoiceDelayTicks = 60; // 2 s of the 30 Hz timer
    int noVoiceTicks = 0;
    bool noVoiceClosed = false;

    // Last, so it is destroyed first: its callback uses the notice and ABOUT.
    std::unique_ptr<lloydstellar::UpdateCheck> updates;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Panel)
};

// ---- Editor -------------------------------------------------------------------------------

SydVocoderEditor::SydVocoderEditor (SydVocoderProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    // Read the saved size first: setting the limits resizes the window and calls resized().
    const float s = juce::jlimit (minScale, maxScale, processor.editorScale.load());
    setLookAndFeel (&lookAndFeel);
    panel = std::make_unique<Panel> (p);
    addAndMakeVisible (*panel);

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (baseWidth * minScale), juce::roundToInt (baseHeight * minScale),
                     juce::roundToInt (baseWidth * maxScale), juce::roundToInt (baseHeight * maxScale));
    getConstrainer()->setFixedAspectRatio (static_cast<double> (baseWidth) / baseHeight);
    setSize (juce::roundToInt (baseWidth * s), juce::roundToInt (baseHeight * s));
}

SydVocoderEditor::~SydVocoderEditor()
{
    panel.reset();
    setLookAndFeel (nullptr);
}

void SydVocoderEditor::resized()
{
    const float s = static_cast<float> (getWidth()) / baseWidth;
    panel->setBounds (0, 0, baseWidth, baseHeight);
    panel->setTransform (juce::AffineTransform::scale (s));
    processor.editorScale = juce::jlimit (minScale, maxScale, s);
}

juce::PopupMenu SydVocoderEditor::presetMenu (const juce::StringArray& names, int current)
{
    juce::PopupMenu menu, tries;
    for (int i = 0; i < names.size(); ++i)
    {
        const auto& n = names[i];
        if (n.startsWithIgnoreCase ("Try:"))
            tries.addItem (i + 1, twoDigits (i + 1) + "  " + n.substring (4).trim(), true, i == current);
        else
            menu.addItem (i + 1, twoDigits (i + 1) + "  " + n, true, i == current);
    }
    if (tries.getNumItems() > 0)
    {
        menu.addSeparator();
        menu.addSubMenu ("Try", tries, true, nullptr, current >= 0 && current < names.size() && names[current].startsWithIgnoreCase ("Try:"));
    }
    return menu;
}

juce::Component& SydVocoderEditor::panelComponent() { return *panel; }

void SydVocoderEditor::openOverlay (bool about) { panel->openOverlay (about); }

void SydVocoderEditor::refresh() { panel->refresh(); }

void SydVocoderEditor::closeOverlays() { panel->closeOverlays(); }

bool SydVocoderEditor::isNoVoiceShown() const { return panel->isNoVoiceShown(); }

void SydVocoderEditor::setNoVoiceHelp (VoiceHelp h) { panel->setNoVoiceHelp (h); }

bool SydVocoderEditor::isUpdateShown() const { return panel->isUpdateShown(); }

void SydVocoderEditor::showUpdate (const juce::String& version) { panel->showUpdate (version); }
} // namespace syd
