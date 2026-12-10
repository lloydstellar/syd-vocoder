#include "plugin/ui/Widgets.h"

#include <cmath>

namespace syd::ui
{
// ---- Knob ------------------------------------------------------------------------------

Knob::Knob (bool morph) : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (knobStartAngle, knobEndAngle, true);
    setMouseDragSensitivity (200); // pixels for the full range
    setScrollWheelEnabled (true);
    getProperties().set ("morph", morph);
}

bool Knob::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float r = knobDiameter * 0.5f + 8.0f; // cap plus Morph's arc
    return c.getDistanceFrom ({ static_cast<float> (x), static_cast<float> (y) }) <= r;
}

// ---- PanelButton -----------------------------------------------------------------------

PanelButton::PanelButton (const juce::String& buttonText, const juce::String& icon, int margin) : juce::TextButton (buttonText)
{
    getProperties().set ("icon", icon);
    getProperties().set ("margin", margin);
}

bool PanelButton::hitTest (int x, int y)
{
    const int m = getProperties().getWithDefault ("margin", 0);
    return getLocalBounds().reduced (m).contains (x, y);
}

// ---- LabelBox, Led, PanelText ----------------------------------------------------------

void LabelBox::set (const juce::String& t, bool enabled)
{
    if (t == text && enabled == active)
        return;
    text = t;
    active = enabled;
    repaint();
}

void LabelBox::paint (juce::Graphics& g) { draw::labelBox (g, getLocalBounds().toFloat(), text, active); }

Led::Led (const juce::String& skinName, juce::Colour on, float d) : name (skinName), colour (on), diameter (d)
{
    setInterceptsMouseClicks (false, false);
}

void Led::setLit (bool l)
{
    if (l == lit)
        return;
    lit = l;
    repaint();
}

void Led::paint (juce::Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    if (! skin().draw (g, name + (lit ? "-on" : "-off"), c))
        draw::led (g, juce::Rectangle<float> (diameter, diameter).withCentre (c), colour, lit);
}

void PanelText::paint (juce::Graphics& g)
{
    // Printed on the red panel: light text with a faint dark edge below, like screen print.
    g.setFont (font (FontRole::label, 11.5f));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawText (text, getLocalBounds().translated (0, 1), juce::Justification::centredLeft, false);
    g.setColour (colours::labelText);
    g.drawText (text, getLocalBounds(), juce::Justification::centredLeft, false);
}

// ---- StepGesture -----------------------------------------------------------------------

void StepGesture::drag (const juce::MouseEvent& e, const std::function<void (int)>& onStep)
{
    const int target = -e.getDistanceFromDragStartY() / pixels;
    while (steps != target && onStep)
    {
        const int d = target > steps ? 1 : -1;
        onStep (d);
        steps += d;
        stepped = true;
    }
}

void StepGesture::wheel (const juce::MouseWheelDetails& w, const std::function<void (int)>& onStep)
{
    // One notch of a mouse wheel is about 0.23 in JUCE; trackpads send many small deltas.
    wheelSum += (w.isReversed ? -w.deltaY : w.deltaY) / 0.23f;
    while (std::abs (wheelSum) >= 1.0f && onStep)
    {
        const int d = wheelSum > 0.0f ? 1 : -1;
        onStep (d);
        wheelSum -= static_cast<float> (d);
    }
}

// ---- PresetDisplay ---------------------------------------------------------------------

PresetDisplay::PresetDisplay()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PresetDisplay::setLines (const juce::String& first, const juce::String& second)
{
    if (first == line1 && second == line2)
        return;
    line1 = first;
    line2 = second;
    repaint();
}

void PresetDisplay::paint (juce::Graphics& g)
{
    const auto face = getLocalBounds().toFloat().reduced (static_cast<float> (margin));
    if (! skin().draw (g, "display-preset", face.getCentre()))
        draw::lcdFrame (g, face);
    auto text = face.reduced (14.0f, 6.0f);
    const auto top = text.removeFromTop (text.getHeight() * 0.54f);
    g.setColour (colours::lcdText);
    g.setFont (font (FontRole::lcdName, 20.0f));
    g.drawFittedText (line1, top.toNearestInt(), juce::Justification::bottomLeft, 1, 0.85f);
    g.setColour (colours::lcdTextDim);
    g.setFont (font (FontRole::lcdLine, 15.0f));
    g.drawFittedText (line2, text.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
}

void PresetDisplay::mouseDown (const juce::MouseEvent&) { gesture.begin(); }

void PresetDisplay::mouseDrag (const juce::MouseEvent& e) { gesture.drag (e, onStep); }

// The menu opens on release, and only when the press did not step: a drag that comes
// back to where it started still counts as a drag.
void PresetDisplay::mouseUp (const juce::MouseEvent&)
{
    if (! gesture.hasStepped() && onClick)
        onClick();
}

void PresetDisplay::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    gesture.wheel (w, onStep);
}

// ---- LedDisplay ------------------------------------------------------------------------

LedDisplay::LedDisplay() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

void LedDisplay::mouseDown (const juce::MouseEvent&)
{
    gesture.begin();
    if (onDragStart)
        onDragStart();
}

void LedDisplay::mouseDrag (const juce::MouseEvent& e) { gesture.drag (e, onStep); }

void LedDisplay::mouseUp (const juce::MouseEvent&)
{
    if (onDragEnd)
        onDragEnd();
}

void LedDisplay::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onReset)
        onReset();
}

void LedDisplay::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    gesture.wheel (w, onStep);
}

void LedDisplay::setValue (int v)
{
    if (v == value)
        return;
    value = v;
    repaint();
}

void LedDisplay::paint (juce::Graphics& g)
{
    const auto face = getLocalBounds().toFloat().reduced (static_cast<float> (margin));
    if (! skin().draw (g, "display-led", face.getCentre()))
        draw::ledDisplayFrame (g, face);
    auto digits = face.reduced (face.getWidth() * 0.14f, face.getHeight() * 0.2f);
    const float gap = digits.getWidth() * 0.12f;
    const float w = (digits.getWidth() - gap) * 0.5f;
    const int v = juce::jlimit (0, 99, value);
    draw::sevenSegment (g, digits.removeFromLeft (w), value < 0 ? -1 : v / 10);
    digits.removeFromLeft (gap);
    draw::sevenSegment (g, digits.removeFromLeft (w), value < 0 ? -1 : v % 10);
}

// ---- UpdateNotice ----------------------------------------------------------------------

UpdateNotice::UpdateNotice()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setVisible (false);
}

void UpdateNotice::setVersion (const juce::String& v)
{
    if (v == version)
        return;
    version = v;
    setVisible (version.isNotEmpty());
    repaint();
}

void UpdateNotice::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat().reduced (0.5f);
    const bool hot = isMouseOver();
    g.setColour (colours::labelBox);
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (colours::morphArc.withAlpha (hot ? 0.9f : 0.45f));
    g.drawRoundedRectangle (box, 3.0f, 1.0f);

    auto r = getLocalBounds().reduced (12, 7);
    draw::led (g, juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ r.getX() + 5.0f, r.getY() + 10.0f }), colours::morphArc, true);
    r.removeFromLeft (20);
    g.setColour (hot ? colours::morphArc.brighter (0.35f) : colours::morphArc);
    g.setFont (font (FontRole::label, 13.0f));
    g.drawText ("UPDATE AVAILABLE", r.removeFromTop (20), juce::Justification::centredLeft, false);
    g.setColour (colours::labelText);
    g.setFont (font (FontRole::lcdLine, 13.0f));
    g.drawFittedText ("Version " + version + ": click to download", r, juce::Justification::centredLeft, 1, 0.85f);
}

void UpdateNotice::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown() && onClick)
        onClick();
}

// ---- Overlay ---------------------------------------------------------------------------

Overlay::Overlay()
{
    close.onClick = [this] {
        if (onClose)
            onClose();
    };
    addAndMakeVisible (close);
}

void Overlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    const auto p = panel.toFloat();
    juce::Path outline;
    outline.addRoundedRectangle (p, 6.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 16, { -3, 6 }).drawForPath (g, outline);
    g.setColour (colours::overlayPanel);
    g.fillPath (outline);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (p.reduced (0.5f), 6.0f, 1.0f);
}

void Overlay::resized()
{
    close.setBounds (juce::Rectangle<int> (80, 34).withCentre ({ panel.getCentreX(), panel.getBottom() - 30 }));
    layout();
}

void Overlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()) && onClose)
        onClose();
}
} // namespace syd::ui
