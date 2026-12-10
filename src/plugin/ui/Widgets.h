#pragma once

#include "plugin/ui/Skin.h"

#include <functional>

namespace syd::ui
{
// A rotary knob: cap of knobDiameter centred in a larger component, so that the shadow
// (and a rendered filmstrip with its margin) fits inside the bounds. Only the cap and
// the Morph ring take the mouse.
class Knob final : public juce::Slider
{
public:
    explicit Knob (bool morph = false);
    bool hitTest (int x, int y) override;
};

// A panel button: a face inside a margin that holds its shadow. Only the face takes the mouse.
class PanelButton final : public juce::TextButton
{
public:
    PanelButton (const juce::String& text, const juce::String& icon, int margin);
    bool hitTest (int x, int y) override;
};

// The dark label box above a control (text set per preset; empty = control not used).
class LabelBox final : public juce::Component
{
public:
    LabelBox() { setInterceptsMouseClicks (false, false); }
    void set (const juce::String& t, bool enabled);
    void paint (juce::Graphics&) override;

private:
    juce::String text;
    bool active = true;
};

// A round LED, drawn centred in its bounds; the bounds leave room for the glow.
class Led final : public juce::Component
{
public:
    Led (const juce::String& skinName, juce::Colour on, float diameter);
    void setLit (bool);
    bool isLit() const noexcept { return lit; }
    void paint (juce::Graphics&) override;

private:
    juce::String name;
    juce::Colour colour;
    float diameter;
    bool lit = false;
};

// Small text printed on the panel (not in a box), for LED captions.
class PanelText final : public juce::Component
{
public:
    explicit PanelText (const juce::String& t) : text (t) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;

private:
    juce::String text;
};

// Turns a vertical drag and the mouse wheel into steps of +1 or -1 (up is +1), for the
// displays that step through values. The steps follow the distance from where the drag
// started, so dragging back undoes them.
class StepGesture
{
public:
    explicit StepGesture (int pixelsPerStep) : pixels (pixelsPerStep) {}
    void begin() noexcept { steps = 0; stepped = false; }
    void drag (const juce::MouseEvent&, const std::function<void (int)>& onStep);
    void wheel (const juce::MouseWheelDetails&, const std::function<void (int)>& onStep);
    bool hasStepped() const noexcept { return stepped; } // since begin()

private:
    int pixels;
    int steps = 0;         // steps taken in the current drag
    bool stepped = false;
    float wheelSum = 0.0f; // wheel movement not yet turned into a step
};

// The two-line preset display (LCD): line 1 number and name, line 2 the author or the
// value of the control under the mouse. A click opens the preset menu; dragging up or
// down, or the mouse wheel, steps through the presets. The owner does the stepping
// through the callbacks.
class PresetDisplay final : public juce::Component
{
public:
    PresetDisplay();
    void setLines (const juce::String& first, const juce::String& second);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    std::function<void()> onClick;
    std::function<void (int)> onStep; // +1 (next) or -1 (previous) per step

    static constexpr int margin = 8; // around the face, for the shadow
    static constexpr int pixelsPerStep = 12;

private:
    juce::String line1, line2;
    StepGesture gesture { pixelsPerStep };
};

// The two-digit display of VOICES. Dragging up or down, or the mouse wheel, steps the value;
// a double-click resets it. The owner does the stepping through the callbacks.
class LedDisplay final : public juce::Component
{
public:
    LedDisplay();
    void setValue (int v);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    std::function<void (int)> onStep;      // +1 or -1 per step
    std::function<void()> onDragStart, onDragEnd, onReset;

    static constexpr int margin = 8;
    static constexpr int pixelsPerStep = 6;

private:
    int value = -1;
    StepGesture gesture { pixelsPerStep };
};

// The notice that lloydstellar.nl has a newer version: a dark plate with an amber LED,
// "UPDATE AVAILABLE" and the version. Hidden while there is no newer version. A click
// calls onClick (the owner opens the download page).
class UpdateNotice final : public juce::Component
{
public:
    UpdateNotice();
    void setVersion (const juce::String& v); // empty: no newer version, hidden
    const juce::String& getVersion() const noexcept { return version; }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onClick;

private:
    juce::String version;
};

// A modal panel over the whole editor: a dark veil, a panel in the middle and a Close
// button. A click outside the panel closes it as well.
class Overlay : public juce::Component
{
public:
    Overlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose;

protected:
    juce::Rectangle<int> panel;       // set by the subclass in its constructor
    juce::Rectangle<int> content() const { return panel.reduced (24, 20).withTrimmedBottom (40); }
    virtual void layout() {}

private:
    PanelButton close { "CLOSE", {}, 4 };
};
} // namespace syd::ui
