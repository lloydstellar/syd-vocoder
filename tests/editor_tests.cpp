// Editor checks without a host: base size, resizing with a locked aspect ratio, the window
// size saved in the state, the preset menu with its "Try" submenu, the overlays.
//
// With --snapshot <dir> it also writes screenshots of the editor:
//   screenshot@1x.png (100 %), screenshot@2x.png (100 % at a display scale of 2),
//   screenshot@075.png (75 %), screenshot@200.png (200 %), about.png, diag.png,
//   no-voice.png and no-voice-live.png (the "No voice input" message, other hosts and Live,
//   at a display scale of 2), update.png and update-about.png (the notice of a newer version
//   and ABOUT with its download link, at a display scale of 2),
//   preset-NN.png for every preset and morph-played.png (a preset with Morph, played at 70 %),
//   and in manual/ the screenshots of the user manual (writeManualSnapshots below).
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "plugin/ui/Widgets.h"

#include <cmath>
#include <cstdio>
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

void writePng (const juce::Image& img, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk() || ! juce::PNGImageFormat().writeImageToStream (img, out))
    {
        std::printf ("FAIL: cannot write %s\n", file.getFullPathName().toRawUTF8());
        ++failures;
    }
}

juce::Image snapshot (juce::Component& c, float scale)
{
    return c.createComponentSnapshot (c.getLocalBounds(), true, scale);
}

int itemCount (const juce::PopupMenu& m, int& separators, const juce::PopupMenu*& sub, juce::String& subName)
{
    int n = 0;
    for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
    {
        const auto& item = it.getItem();
        if (item.isSeparator)
            ++separators;
        else if (item.subMenu != nullptr)
        {
            sub = item.subMenu.get();
            subName = item.text;
        }
        else
            ++n;
    }
    return n;
}

int presetIndex (const syd::SydVocoderProcessor& proc, const char* name)
{
    for (int i = 0; i < proc.numPresets(); ++i)
        if (proc.preset (i)->name == name)
            return i;
    return 0;
}

juce::String twoDigits (int n) { return juce::String (n).paddedLeft ('0', 2); }

// Feed the processor a held chord and a voice-like test tone on the main input, so that
// the diagnostics show levels and MIDI events.
void playTone (syd::SydVocoderProcessor& proc, int blocks, float amplitude)
{
    constexpr int blockSize = 256;
    juce::AudioBuffer<float> buffer (2, blockSize);
    double phase = 0.0;
    const double step = juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            // A buzzy tone with a few harmonics, roughly like a sung vowel.
            const float s = static_cast<float> (std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.3 * std::sin (3.0 * phase)
                                                + 0.2 * std::sin (5.0 * phase));
            buffer.setSample (0, i, amplitude * 0.5f * s);
            buffer.setSample (1, i, amplitude * 0.5f * s);
            phase += step;
        }
        juce::MidiBuffer midi;
        if (b == 0)
            for (int note : { 48, 55, 60, 63 })
                midi.addEvent (juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (100)), 0);
        proc.processBlock (buffer, midi);
    }
}

void releaseAll (syd::SydVocoderProcessor& proc)
{
    juce::AudioBuffer<float> buffer (2, 256);
    buffer.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    proc.processBlock (buffer, midi);
}

syd::ui::PresetDisplay* findLcd (juce::Component& panel)
{
    for (auto* c : panel.getChildren())
        if (auto* d = dynamic_cast<syd::ui::PresetDisplay*> (c))
            return d;
    return nullptr;
}

// Screenshots for the user manual (docs/manual/), all at a display scale of 2:
//   panel.png        the start preset, the whole window
//   panel-morph.png  Vocoder 2: every knob used, Morph on aftertouch, played at 89
//   menu.png         the preset menu open
//   lcd-knob.png     Vocoder 2 with a knob value on the display, as under the mouse
//   lcd-morph.png    Vocoder 2 with the Morph value and its MIDI source on the display
//   lcd-voices.png   VOICES at 20 in a preset that plays at most 16
//   clip.png         the CLIP LED lit
//   hardware-off.png HARDWARE switched to Off
//   about.png, diag.png (after a short test tone and a chord, so it shows levels)
//   panel@200.png    the window at 200 %
void writeManualSnapshots (syd::SydVocoderProcessor& proc, syd::SydVocoderEditor& e, const juce::File& dir)
{
    dir.createDirectory();
    auto& panel = e.panelComponent();
    auto* lcd = findLcd (panel);
    expect (lcd != nullptr, "the preset display is a child of the panel");
    auto shot = [&] (const char* file) { writePng (snapshot (e, 2.0f), dir.getChildFile (file)); };
    auto setLcd = [&] (int index, const juce::String& line2) {
        if (lcd != nullptr)
            lcd->setLines (twoDigits (index + 1) + "  " + juce::String (proc.preset (index)->name), line2);
    };

    proc.setCurrentProgram (0);
    e.refresh();
    shot ("panel.png");

    // The preset menu as a child of the editor, so that the snapshot contains it.
    {
        juce::StringArray names;
        for (int i = 0; i < proc.numPresets(); ++i)
            names.add (proc.preset (i)->name);
        auto menu = syd::SydVocoderEditor::presetMenu (names, proc.getCurrentProgram());
        menu.setLookAndFeel (&e.getLookAndFeel());
        menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (&e).withTargetComponent (lcd));
        shot ("menu.png");
        juce::PopupMenu::dismissAllActiveMenus();
    }

    const int v2 = presetIndex (proc, "Vocoder 2");
    proc.setCurrentProgram (v2);
    proc.morphShown = 89;
    e.refresh();
    shot ("panel-morph.png");

    // Knob 7 (Release) as the display shows it under the mouse: the Nord value of the
    // knob position, with the knob law the editor uses.
    {
        const auto* p = proc.preset (v2);
        const auto& k = p->knobs[6];
        const int pos = juce::roundToInt (proc.parameters.getRawParameterValue (syd::SydVocoderProcessor::knobIds[6])->load());
        setLcd (v2, juce::String (k.label) + ": " + juce::String (syd::knobValue (pos, k.targets[0].lo, k.targets[0].hi)));
        shot ("lcd-knob.png");
        setLcd (v2, "Morph " + juce::String (p->morph.label) + ": 89 (aftertouch)");
        shot ("lcd-morph.png");
    }
    proc.morphShown = 0;

    {
        auto* voices = proc.parameters.getParameter ("voices");
        const float before = voices->getValue();
        voices->setValueNotifyingHost (voices->convertTo0to1 (20.0f));
        e.refresh();
        setLcd (v2, "Voices: 20 (this preset plays 16)");
        shot ("lcd-voices.png");
        voices->setValueNotifyingHost (before);
    }

    proc.setCurrentProgram (0);
    proc.inputClipped = true;
    e.refresh();
    shot ("clip.png");
    e.refresh(); // the LED stays lit for half a second; let it go out in the next shots
    for (int i = 0; i < 16; ++i)
        e.refresh();

    {
        auto* hw = proc.parameters.getParameter ("hardware");
        const float before = hw->getValue();
        hw->setValueNotifyingHost (0.0f);
        e.refresh();
        shot ("hardware-off.png");
        hw->setValueNotifyingHost (before);
        e.refresh();
    }

    e.openOverlay (true);
    shot ("about.png");
    e.closeOverlays();

    playTone (proc, 120, 0.5f);
    e.openOverlay (false);
    shot ("diag.png");
    e.closeOverlays();
    releaseAll (proc);

    const auto oldBounds = e.getBounds();
    e.setSize (1800, 1344);
    writePng (snapshot (e, 1.0f), dir.getChildFile ("panel@200.png"));
    e.setBounds (oldBounds);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::File snapshotDir;
    if (argc == 3 && juce::String (argv[1]) == "--snapshot")
        snapshotDir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);

    auto proc = std::make_unique<syd::SydVocoderProcessor>();
    proc->prepareToPlay (48000.0, 256);
    {
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (proc->createEditor());
        expect (ed->getWidth() == 900 && ed->getHeight() == 672, "base size 900 x 672");
        expect (ed->isResizable(), "resizable");

        // The constrainer keeps the aspect ratio and the 75..200 % limits.
        auto* c = ed->getConstrainer();
        auto r = juce::Rectangle<int> (0, 0, 1350, 700);
        c->checkBounds (r, ed->getBounds(), { 0, 0, 10000, 10000 }, false, false, true, true);
        expect (std::abs (r.getWidth() * 672 - r.getHeight() * 900) <= 900, "aspect ratio locked");
        auto big = juce::Rectangle<int> (0, 0, 5000, 4000);
        c->checkBounds (big, ed->getBounds(), { 0, 0, 10000, 10000 }, false, false, true, true);
        expect (big.getWidth() <= 1800, "at most 200 %");

        if (snapshotDir != juce::File())
        {
            snapshotDir.createDirectory();
            writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("screenshot@1x.png"));
            writePng (snapshot (*ed, 2.0f), snapshotDir.getChildFile ("screenshot@2x.png"));
            auto* e = dynamic_cast<syd::SydVocoderEditor*> (ed.get());
            for (int i = 0; i < proc->numPresets(); ++i)
            {
                proc->setCurrentProgram (i);
                e->refresh(); // what the editor timer does
                writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("preset-" + juce::String (i + 1).paddedLeft ('0', 2) + ".png"));
            }
            // Morph as played (aftertouch or CC) on a preset that has Morph.
            for (int i = 0; i < proc->numPresets(); ++i)
                if (proc->preset (i)->morph.count > 0)
                {
                    proc->setCurrentProgram (i);
                    proc->morphShown = 89;
                    e->refresh();
                    writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("morph-played.png"));
                    proc->morphShown = 0;
                    break;
                }
            proc->setCurrentProgram (0);
            e->refresh();
            e->openOverlay (true);
            writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("about.png"));
            e->openOverlay (false);
            e->refresh();
            writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("diag.png"));
            e->closeOverlays();

            writeManualSnapshots (*proc, *e, snapshotDir.getChildFile ("manual"));
            proc->setCurrentProgram (0);
            e->refresh();
        }

        // A new size is kept in the state and restored by the next editor.
        ed->setSize (1350, 1008);
        expect (std::abs (proc->editorScale.load() - 1.5f) < 1.0e-4f, "editor scale follows the window");
        if (snapshotDir != juce::File())
        {
            ed->setSize (675, 504);
            writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("screenshot@075.png"));
            ed->setSize (1800, 1344);
            writePng (snapshot (*ed, 1.0f), snapshotDir.getChildFile ("screenshot@200.png"));
            ed->setSize (1350, 1008);
        }
    }
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<syd::SydVocoderProcessor>();
    proc2->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    {
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (proc2->createEditor());
        expect (ed->getWidth() == 1350 && ed->getHeight() == 1008, "window size restored from the state");
    }

    // The preset menu: "Try:" presets in a submenu, numbers kept, current one ticked.
    {
        const auto m = syd::SydVocoderEditor::presetMenu ({ "Deep Vocoder", "Try: Glass", "Squares" }, 1);
        int separators = 0;
        const juce::PopupMenu* sub = nullptr;
        juce::String subName;
        expect (itemCount (m, separators, sub, subName) == 2, "two normal presets in the main menu");
        expect (sub != nullptr && subName == "Try" && separators == 1, "a Try submenu after a separator");
        if (sub != nullptr)
        {
            juce::PopupMenu::MenuItemIterator it (*sub);
            expect (it.next() && it.getItem().text == "02  Glass" && it.getItem().itemID == 2 && it.getItem().isTicked,
                    "Try item: number, name without the prefix, ticked when current");
        }
        int s2 = 0;
        const juce::PopupMenu* sub2 = nullptr;
        juce::String n2;
        expect (itemCount (syd::SydVocoderEditor::presetMenu ({ "A", "B" }, 0), s2, sub2, n2) == 2 && sub2 == nullptr && s2 == 0,
                "no Try submenu without Try presets");
    }

    // VOICES: drag on the display, the mouse wheel and a double-click.
    {
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (proc->createEditor());
        auto& panel = static_cast<syd::SydVocoderEditor&> (*ed).panelComponent();
        syd::ui::LedDisplay* led = nullptr;
        for (auto* c : panel.getChildren())
            if (auto* l = dynamic_cast<syd::ui::LedDisplay*> (c))
                led = l;
        expect (led != nullptr, "the VOICES display is a child of the panel");
        auto* voices = proc->parameters.getParameter ("voices");
        auto count = [&] { return juce::roundToInt (voices->convertFrom0to1 (voices->getValue())); };
        if (led != nullptr)
        {
            voices->setValueNotifyingHost (voices->convertTo0to1 (4.0f));
            const auto src = juce::Desktop::getInstance().getMainMouseSource();
            const juce::Point<float> start (30.0f, 30.0f);
            auto event = [&] (float dy, int clicks) {
                return juce::MouseEvent (src, start.translated (0.0f, dy), {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, led, led,
                                         juce::Time::getCurrentTime(), start, juce::Time::getCurrentTime(), clicks, dy != 0.0f);
            };
            led->mouseDown (event (0.0f, 1));
            led->mouseDrag (event (-10.0f * syd::ui::LedDisplay::pixelsPerStep, 1));
            expect (count() == 14, "dragging up 10 steps adds 10 voices");
            led->mouseDrag (event (-100.0f * syd::ui::LedDisplay::pixelsPerStep, 1));
            expect (count() == 32, "dragging stops at 32");
            led->mouseDrag (event (2.0f * syd::ui::LedDisplay::pixelsPerStep, 1));
            expect (count() == 1, "dragging back down stops at 1");
            led->mouseUp (event (2.0f * syd::ui::LedDisplay::pixelsPerStep, 1));

            juce::MouseWheelDetails w {};
            w.deltaY = 0.23f * 3.0f;
            led->mouseWheelMove (event (0.0f, 0), w);
            expect (count() == 4, "three wheel notches up add three voices");

            led->mouseDown (event (0.0f, 1));
            led->mouseUp (event (0.0f, 1));
            voices->setValueNotifyingHost (voices->convertTo0to1 (9.0f));
            led->mouseDown (event (0.0f, 2));
            led->mouseDoubleClick (event (0.0f, 2));
            led->mouseUp (event (0.0f, 2));
            expect (count() == 4, "a double-click resets VOICES to 4");
        }
    }

    // Preset display: drag and the mouse wheel step through the presets, a click opens the menu.
    {
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (proc->createEditor());
        auto* lcd = findLcd (static_cast<syd::SydVocoderEditor&> (*ed).panelComponent());
        expect (lcd != nullptr, "the preset display is a child of the panel");
        const int last = proc->numPresets() - 1;
        if (lcd != nullptr && last >= 5)
        {
            int clicks = 0;
            lcd->onClick = [&] { ++clicks; }; // instead of the real menu
            proc->setCurrentProgram (0);
            const auto src = juce::Desktop::getInstance().getMainMouseSource();
            const juce::Point<float> start (100.0f, 30.0f);
            auto event = [&] (float dy) {
                return juce::MouseEvent (src, start.translated (0.0f, dy), {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, lcd, lcd,
                                         juce::Time::getCurrentTime(), start, juce::Time::getCurrentTime(), 1, dy != 0.0f);
            };
            const float step = syd::ui::PresetDisplay::pixelsPerStep;
            lcd->mouseDown (event (0.0f));
            lcd->mouseDrag (event (-5.0f * step));
            expect (proc->getCurrentProgram() == 5, "dragging up 5 steps goes 5 presets on");
            lcd->mouseDrag (event (-1000.0f * step));
            expect (proc->getCurrentProgram() == last, "dragging stops at the last preset");
            lcd->mouseDrag (event (2.0f * step));
            expect (proc->getCurrentProgram() == 0, "dragging back down stops at the first preset");
            lcd->mouseUp (event (2.0f * step));
            expect (clicks == 0, "a drag does not open the menu");
            lcd->mouseDown (event (0.0f));
            lcd->mouseDrag (event (-step));
            lcd->mouseDrag (event (0.0f));
            lcd->mouseUp (event (0.0f));
            expect (clicks == 0 && proc->getCurrentProgram() == 0, "a drag that ends where it started steps back and opens no menu");

            juce::MouseWheelDetails w {};
            w.deltaY = 0.23f * 3.0f;
            lcd->mouseWheelMove (event (0.0f), w);
            expect (proc->getCurrentProgram() == 3, "three wheel notches up go three presets on");

            lcd->mouseDown (event (0.0f));
            lcd->mouseUp (event (0.0f));
            expect (clicks == 1 && proc->getCurrentProgram() == 3, "a click opens the menu and keeps the preset");
            proc->setCurrentProgram (0);
        }
    }

    // "No voice input": shown after 2 s without an enabled input bus, gone once one carries the voice.
    {
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        p->prepareToPlay (48000.0, 256);
        auto run = [&p] {
            juce::AudioBuffer<float> buf (std::max (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 256);
            buf.clear();
            juce::MidiBuffer midi;
            p->processBlock (buf, midi);
        };
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditor());
        auto& editor = static_cast<syd::SydVocoderEditor&> (*ed);
        auto ticks = [&editor] (int n) {
            for (int i = 0; i < n; ++i)
                editor.refresh();
        };
        ticks (90);
        expect (! editor.isNoVoiceShown(), "no message before the host has run the plugin");
        run();
        ticks (90);
        expect (! editor.isNoVoiceShown(), "no message while the main input is enabled");

        p->getBus (true, 0)->enable (false); // as Ableton Live without a sidechain
        run();
        ticks (30);
        expect (! editor.isNoVoiceShown(), "no message within the first 2 s");
        ticks (31);
        expect (editor.isNoVoiceShown(), "the message shows after 2 s without a voice input");
        if (snapshotDir != juce::File())
        {
            writePng (snapshot (editor, 2.0f), snapshotDir.getChildFile ("no-voice.png"));
            editor.setNoVoiceHelp (syd::SydVocoderEditor::VoiceHelp::live);
            writePng (snapshot (editor, 2.0f), snapshotDir.getChildFile ("no-voice-live.png"));
            editor.setNoVoiceHelp (syd::SydVocoderEditor::VoiceHelp::logic);
            writePng (snapshot (editor, 2.0f), snapshotDir.getChildFile ("no-voice-logic.png"));
            editor.setNoVoiceHelp (syd::SydVocoderEditor::VoiceHelp::generic);
        }
        editor.openOverlay (false);
        ticks (1);
        expect (! editor.isNoVoiceShown(), "DIAG takes precedence over the message");
        editor.closeOverlays();
        ticks (1);
        expect (editor.isNoVoiceShown(), "the message returns when DIAG closes");

        p->getBus (true, 0)->enable (true); // the sidechain is set up
        run();
        ticks (1);
        expect (! editor.isNoVoiceShown(), "the message closes as soon as an input carries the voice");
    }

    // "No voice input" in the Audio Unit, where both buses are always enabled: shown after 2 s
    // of MIDI without any input signal, gone for good once a voice has come in.
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_AudioUnit;
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
        p->enableAllBuses(); // as JUCE's AU wrapper does
        p->prepareToPlay (48000.0, 256);
        auto run = [&p] (bool note, float level) {
            juce::AudioBuffer<float> buf (4, 256);
            buf.clear();
            for (int i = 0; i < 256; ++i)
                buf.setSample (2, i, level * std::sin (0.05f * static_cast<float> (i)));
            juce::MidiBuffer midi;
            if (note)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            p->processBlock (buf, midi);
        };
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditor());
        auto& editor = static_cast<syd::SydVocoderEditor&> (*ed);
        auto ticks = [&editor] (int n) {
            for (int i = 0; i < n; ++i)
                editor.refresh();
        };
        run (false, 0.0f);
        ticks (90);
        expect (! editor.isNoVoiceShown(), "AU: no message before any MIDI has come in");
        run (true, 0.0f);
        ticks (30);
        expect (! editor.isNoVoiceShown(), "AU: no message within the first 2 s");
        ticks (31);
        expect (editor.isNoVoiceShown(), "AU: the message shows after 2 s of MIDI without any input signal");
        run (true, 0.3f);
        ticks (1);
        expect (! editor.isNoVoiceShown(), "AU: the message closes as soon as an input carries the voice");
        run (true, 0.0f);
        ticks (90);
        expect (! editor.isNoVoiceShown(), "AU: a pause in the vocal does not bring the message back");
    }

    // The update notice: never started without a host, shown for a version from lloydstellar.nl.
    {
        auto p = std::make_unique<syd::SydVocoderProcessor>();
        auto ed = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditor());
        auto& editor = static_cast<syd::SydVocoderEditor&> (*ed);
        expect (! editor.isUpdateShown(), "no update notice without a host");
        editor.showUpdate ("1.2.0");
        expect (editor.isUpdateShown(), "the notice shows a newer version");
        if (snapshotDir != juce::File())
        {
            writePng (snapshot (editor, 2.0f), snapshotDir.getChildFile ("update.png"));
            editor.openOverlay (true);
            writePng (snapshot (editor, 2.0f), snapshotDir.getChildFile ("update-about.png"));
            editor.closeOverlays();
        }
        editor.showUpdate ({});
        expect (! editor.isUpdateShown(), "the notice goes when there is no newer version");
    }

    if (failures == 0)
        std::printf ("editor tests passed\n");
    return failures == 0 ? 0 : 1;
}
