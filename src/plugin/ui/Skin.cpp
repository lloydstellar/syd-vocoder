#include "plugin/ui/Skin.h"

#include <UiData.h>

namespace syd::ui
{
namespace
{
// An embedded file by its original name (assets/...), or nullptr.
const char* resource (const juce::String& file, int& size)
{
    for (int i = 0; i < UiData::namedResourceListSize; ++i)
        if (file == UiData::getNamedResourceOriginalFilename (UiData::namedResourceList[i]))
            return UiData::getNamedResource (UiData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

juce::Image loadImage (const juce::String& file)
{
    int size = 0;
    if (const char* data = resource (file, size))
        return juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (size));
    return {};
}

juce::Typeface::Ptr loadTypeface (const char* file)
{
    int size = 0;
    if (const char* data = resource (file, size))
        return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
    return nullptr;
}

const char* const controlNames[] = { "knob",       "knob-shadow",   "button-up",    "button-down",    "led-red-off",
                                     "led-red-on", "led-green-off", "led-green-on", "display-preset", "display-led" };
} // namespace

// ---- Fonts -----------------------------------------------------------------------------

juce::Font font (FontRole role, float height)
{
    // Loaded once on first use (message thread).
    static const juce::Typeface::Ptr sans = loadTypeface ("NotoSans-Bold.ttf");
    static const juce::Typeface::Ptr monoBold = loadTypeface ("NotoSansMono-Bold.ttf");
    static const juce::Typeface::Ptr mono = loadTypeface ("NotoSansMono-Medium.ttf");
    const auto& tf = role == FontRole::label ? sans : role == FontRole::lcdName ? monoBold : mono;
    juce::FontOptions o = tf != nullptr ? juce::FontOptions (tf) : juce::FontOptions();
    return juce::Font (o.withHeight (height));
}

// ---- Images ----------------------------------------------------------------------------

Skin::Skin()
{
    background.x2 = loadImage ("background@2x.jpg");
    background.x3 = loadImage ("background@3x.jpg");
    for (const char* n : controlNames)
    {
        Pair p { loadImage (juce::String (n) + "@2x.png"), loadImage (juce::String (n) + "@3x.png") };
        if (p.x2.isValid() || p.x3.isValid())
            images[n] = p;
    }
}

const Skin& skin()
{
    static const Skin s; // message thread only
    return s;
}

juce::Image Skin::image (const juce::String& name, float physicalScale, float& density) const
{
    const auto it = images.find (name);
    if (it == images.end())
        return {};
    const auto& p = it->second;
    if ((physicalScale <= 2.0f && p.x2.isValid()) || ! p.x3.isValid())
    {
        density = 2.0f;
        return p.x2;
    }
    density = 3.0f;
    return p.x3;
}

bool Skin::draw (juce::Graphics& g, const juce::String& name, juce::Point<float> centre, int frame, int frames) const
{
    float density = 1.0f;
    auto img = image (name, g.getInternalContext().getPhysicalPixelScaleFactor(), density);
    if (! img.isValid())
        return false;
    frames = std::max (1, frames);
    const int fh = img.getHeight() / frames;
    frame = juce::jlimit (0, frames - 1, frame);
    const auto src = img.getClippedImage ({ 0, frame * fh, img.getWidth(), fh });
    const float w = static_cast<float> (img.getWidth()) / density, h = static_cast<float> (fh) / density;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f); // drawImage uses the opacity of the current colour
    g.drawImage (src, juce::Rectangle<float> (w, h).withCentre (centre));
    return true;
}

bool Skin::drawScaled (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> face, juce::Point<float> reference) const
{
    float density = 1.0f;
    auto img = image (name, g.getInternalContext().getPhysicalPixelScaleFactor(), density);
    if (! img.isValid())
        return false;
    const float w = static_cast<float> (img.getWidth()) / density * face.getWidth() / reference.x;
    const float h = static_cast<float> (img.getHeight()) / density * face.getHeight() / reference.y;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f); // drawImage uses the opacity of the current colour
    g.drawImage (img, juce::Rectangle<float> (w, h).withCentre (face.getCentre()));
    return true;
}

void Skin::drawBackground (juce::Graphics& g, juce::Rectangle<float> area) const
{
    // The 2x image up to a physical scale of 2 (1800 px for 900 logical), else the 3x one.
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto& img = scale <= 2.0f || ! background.x3.isValid() ? background.x2 : background.x3;
    if (! img.isValid())
    {
        g.fillAll (juce::Colour (0xffa01822));
        return;
    }
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f); // drawImage uses the opacity of the current colour
    g.drawImage (img, area);
}

// ---- Vector controls -------------------------------------------------------------------

namespace draw
{
void knobShadow (juce::Graphics& g, juce::Rectangle<float> cap)
{
    // Light from the top right: the shadow falls down and a little to the left, soft.
    juce::Path p;
    p.addEllipse (cap.reduced (1.0f));
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 9, { -3, 5 }).drawForPath (g, p);
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f), 3, { -1, 2 }).drawForPath (g, p);
}

void knobCap (juce::Graphics& g, juce::Rectangle<float> cap, float angle)
{
    const auto c = cap.getCentre();
    const float r = cap.getWidth() * 0.5f;

    // Skirt: the outer ring, dark with a faint lit edge at the top right.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b3537), c.x + r * 0.7f, c.y - r * 0.7f,
                                             juce::Colour (0xff070607), c.x - r * 0.7f, c.y + r * 0.7f, false));
    g.fillEllipse (cap);

    // Top of the cap: slightly smaller, a soft highlight towards the light.
    const auto top = cap.reduced (r * 0.13f);
    juce::ColourGradient tg (juce::Colour (0xff2c2729), c.x + r * 0.45f, c.y - r * 0.55f, juce::Colour (0xff121012),
                             c.x - r * 0.5f, c.y + r * 0.6f, true);
    g.setGradientFill (tg);
    g.fillEllipse (top);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (top, 0.8f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (top.reduced (0.8f), 0.6f);

    // Pointer: a white line from near the centre to the edge of the top.
    const float r0 = r * 0.24f, r1 = r * 0.82f;
    const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
    juce::Path line;
    line.startNewSubPath (c + dir * r0);
    line.lineTo (c + dir * r1);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (line, juce::PathStrokeType (r * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::translation (-0.5f, 0.8f));
    g.setColour (juce::Colour (0xfff4f1ee));
    g.strokePath (line, juce::PathStrokeType (r * 0.10f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

namespace
{
// Radius of Morph's track and arc: just outside the cap's skirt, inside the knob's shadow.
float morphRadius (juce::Rectangle<float> cap) { return cap.getWidth() * 0.5f + 5.0f; }
} // namespace

void morphTrack (juce::Graphics& g, juce::Rectangle<float> cap, float start, float end, bool enabled)
{
    const auto c = cap.getCentre();
    const float rr = morphRadius (cap);
    juce::Path track;
    track.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, end, true);
    // Printed on the panel: a dark line with a faint light edge below it, like the screen
    // print of the captions.
    const juce::PathStrokeType stroke (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (juce::Colours::white.withAlpha (enabled ? 0.07f : 0.035f));
    g.strokePath (track, stroke, juce::AffineTransform::translation (0.0f, 0.7f));
    g.setColour (juce::Colours::black.withAlpha (enabled ? 0.42f : 0.2f));
    g.strokePath (track, stroke);
}

void morphArc (juce::Graphics& g, juce::Rectangle<float> cap, float start, float end, float played)
{
    if (played <= 0.0f)
        return;
    const auto c = cap.getCentre();
    const float rr = morphRadius (cap);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, start + (end - start) * juce::jlimit (0.0f, 1.0f, played), true);
    // A lit line with a soft glow, like light behind a slot in the panel.
    g.setColour (colours::morphArc.withAlpha (0.22f));
    g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (colours::morphArc);
    g.strokePath (arc, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void button (juce::Graphics& g, juce::Rectangle<float> face, bool down, bool highlighted)
{
    const float corner = 4.0f;
    if (! down)
    {
        juce::Path p;
        p.addRoundedRectangle (face, corner);
        juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 5, { -1, 3 }).drawForPath (g, p);
    }
    auto f = down ? face.translated (0.0f, 1.0f) : face;
    g.setColour (juce::Colour (0xff070506));
    g.fillRoundedRectangle (f, corner);
    const auto inner = f.reduced (1.5f);
    juce::ColourGradient grad (juce::Colour (down ? 0xff1c181a : 0xff383134), inner.getRight(), inner.getY(),
                               juce::Colour (down ? 0xff121011 : 0xff1a1618), inner.getX(), inner.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (inner, corner - 1.0f);
    if (highlighted && ! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (inner, corner - 1.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (down ? 0.04f : 0.12f));
    g.drawRoundedRectangle (inner.reduced (0.5f), corner - 1.0f, 0.8f);
}

void led (juce::Graphics& g, juce::Rectangle<float> face, juce::Colour on, bool lit)
{
    const auto c = face.getCentre();
    const float r = face.getWidth() * 0.5f;
    if (lit)
    {
        g.setGradientFill (juce::ColourGradient (on.withAlpha (0.45f), c, on.withAlpha (0.0f), c + juce::Point<float> (r * 2.6f, 0.0f), true));
        g.fillEllipse (face.expanded (r * 1.6f));
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillEllipse (face.expanded (1.4f));
    const auto base = lit ? on : on.withMultipliedBrightness (0.28f).withMultipliedSaturation (0.8f);
    g.setGradientFill (juce::ColourGradient (base.brighter (lit ? 0.8f : 0.3f), c.x + r * 0.3f, c.y - r * 0.35f,
                                             base.darker (0.4f), c.x - r * 0.6f, c.y + r * 0.7f, true));
    g.fillEllipse (face);
    g.setColour (juce::Colours::white.withAlpha (lit ? 0.7f : 0.25f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.6f, r * 0.45f).withCentre (c + juce::Point<float> (r * 0.25f, -r * 0.4f)));
}

void labelBox (juce::Graphics& g, juce::Rectangle<float> box, const juce::String& text, bool enabled)
{
    g.setColour (colours::labelBox.withMultipliedAlpha (enabled ? 1.0f : 0.55f));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 0.8f);
    if (text.isEmpty())
        return;
    g.setColour (enabled ? colours::labelText : colours::labelDim);
    g.setFont (font (FontRole::label, 12.5f));
    // One or two lines, left aligned; long words shrink a little rather than being cut.
    g.drawFittedText (text.toUpperCase(), box.reduced (7.0f, 2.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
}

void lcdFrame (juce::Graphics& g, juce::Rectangle<float> face)
{
    juce::Path outline;
    outline.addRoundedRectangle (face, 5.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 6, { -1, 3 }).drawForPath (g, outline);
    g.setColour (juce::Colour (0xff0b0909));
    g.fillPath (outline);
    const auto glass = face.reduced (3.5f);
    g.setGradientFill (juce::ColourGradient (colours::lcdGlass.brighter (0.12f), glass.getRight(), glass.getY(),
                                             colours::lcdGlass.darker (0.12f), glass.getX(), glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 2.5f);
    // Inner shadow along the top and left edge of the glass.
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.28f), glass.getX(), glass.getY(),
                                             juce::Colours::transparentBlack, glass.getX(), glass.getY() + 6.0f, false));
    g.fillRoundedRectangle (glass, 2.5f);
}

void ledDisplayFrame (juce::Graphics& g, juce::Rectangle<float> face)
{
    juce::Path outline;
    outline.addRoundedRectangle (face, 4.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 6, { -1, 3 }).drawForPath (g, outline);
    g.setColour (juce::Colour (0xff0b0909));
    g.fillPath (outline);
    const auto glass = face.reduced (3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a0a0a), glass.getRight(), glass.getY(),
                                             juce::Colour (0xff120404), glass.getX(), glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 2.0f);
}

void sevenSegment (juce::Graphics& g, juce::Rectangle<float> cell, int digit)
{
    // Segments a..g: top, top right, bottom right, bottom, bottom left, top left, middle.
    static const uint8_t masks[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    const uint8_t mask = digit >= 0 && digit <= 9 ? masks[digit] : 0;
    const float w = cell.getWidth(), h = cell.getHeight(), t = w * 0.2f, gap = t * 0.16f;
    const float x0 = cell.getX(), y0 = cell.getY(), ym = y0 + h * 0.5f;

    auto horizontal = [&] (float y) {
        juce::Path p;
        const float l = x0 + gap + t * 0.5f, r = x0 + w - gap - t * 0.5f;
        p.startNewSubPath (l, y);
        p.lineTo (l + t * 0.5f, y - t * 0.5f);
        p.lineTo (r - t * 0.5f, y - t * 0.5f);
        p.lineTo (r, y);
        p.lineTo (r - t * 0.5f, y + t * 0.5f);
        p.lineTo (l + t * 0.5f, y + t * 0.5f);
        p.closeSubPath();
        return p;
    };
    auto vertical = [&] (float x, float top, float bottom) {
        juce::Path p;
        const float a = top + gap, b = bottom - gap;
        p.startNewSubPath (x, a);
        p.lineTo (x + t * 0.5f, a + t * 0.5f);
        p.lineTo (x + t * 0.5f, b - t * 0.5f);
        p.lineTo (x, b);
        p.lineTo (x - t * 0.5f, b - t * 0.5f);
        p.lineTo (x - t * 0.5f, a + t * 0.5f);
        p.closeSubPath();
        return p;
    };
    const float yt = y0 + t * 0.5f, yb = y0 + h - t * 0.5f, xl = x0 + t * 0.5f, xr = x0 + w - t * 0.5f;
    const juce::Path seg[7] = { horizontal (yt),        vertical (xr, yt, ym), vertical (xr, ym, yb), horizontal (yb),
                                vertical (xl, ym, yb), vertical (xl, yt, ym), horizontal (ym) };
    // A slight forward slant, as on most LED displays.
    const auto slant = juce::AffineTransform::shear (-0.08f, 0.0f).translated (0.08f * ym, 0.0f);
    for (int i = 0; i < 7; ++i)
    {
        const bool on = (mask >> i) & 1;
        if (on)
        {
            g.setColour (colours::ledOn.withAlpha (0.22f));
            g.strokePath (seg[i], juce::PathStrokeType (t * 0.5f), slant);
        }
        g.setColour (on ? colours::ledOn : colours::ledOff);
        g.fillPath (seg[i], slant);
    }
}
} // namespace draw

// ---- LookAndFeel -----------------------------------------------------------------------

LookAndFeel::LookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1d181b));
    setColour (juce::PopupMenu::textColourId, colours::labelText);
    setColour (juce::PopupMenu::headerTextColourId, colours::labelDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffa01c26));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TextButton::textColourOffId, colours::labelText);
    setColour (juce::TextButton::textColourOnId, colours::labelText);
    setColour (juce::ToggleButton::textColourId, colours::labelText);
    setColour (juce::Label::textColourId, colours::labelText);
    setColour (juce::Slider::trackColourId, juce::Colour (0xffa01c26));
    setColour (juce::Slider::backgroundColourId, juce::Colour (0xff3a3236));
    setColour (juce::Slider::thumbColourId, colours::labelText);
    setColour (juce::Slider::textBoxTextColourId, colours::labelText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff100c0e));
    setColour (juce::Slider::textBoxHighlightColourId, juce::Colour (0xffa01c26));
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff100c0e));
    setColour (juce::TextEditor::textColourId, colours::labelText);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffa01c26));
    setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff1a1418));
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                    float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto cap = juce::Rectangle<float> (knobDiameter, knobDiameter).withCentre (bounds.getCentre());
    const bool morph = s.getProperties().getWithDefault ("morph", false);
    const auto& sk = skin();

    // Morph: the same knob, with a track printed around it and the amber "as played" arc.
    if (morph)
        draw::morphTrack (g, cap, startAngle, endAngle, s.isEnabled());
    if (! sk.draw (g, "knob-shadow", cap.getCentre()))
        draw::knobShadow (g, cap);
    if (morph && s.isEnabled())
        draw::morphArc (g, cap, startAngle, endAngle, static_cast<float> (s.getProperties().getWithDefault ("played", 0.0)));
    const int frame = juce::roundToInt (sliderPos * static_cast<float> (knobFrames - 1));
    if (! sk.draw (g, "knob", cap.getCentre(), frame, knobFrames))
        draw::knobCap (g, cap, startAngle + sliderPos * (endAngle - startAngle));
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    const auto face = b.getLocalBounds().toFloat().reduced (static_cast<float> (b.getProperties().getWithDefault ("margin", 0)));
    const auto& sk = skin();
    if (! sk.drawScaled (g, down ? "button-down" : "button-up", face, buttonReference))
        draw::button (g, face, down, highlighted);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    auto face = b.getLocalBounds().toFloat().reduced (static_cast<float> (b.getProperties().getWithDefault ("margin", 0)));
    if (down)
        face.translate (0.0f, 1.0f);
    const auto icon = b.getProperties().getWithDefault ("icon", {}).toString();
    const auto c = face.getCentre();
    g.setColour (colours::labelText.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    if (icon.isNotEmpty())
    {
        const float s = std::min (face.getWidth(), face.getHeight()) * 0.2f;
        juce::Path p;
        if (icon == "left")
            p.addTriangle (c.x - s, c.y, c.x + s * 0.7f, c.y - s, c.x + s * 0.7f, c.y + s);
        else if (icon == "right")
            p.addTriangle (c.x + s, c.y, c.x - s * 0.7f, c.y - s, c.x - s * 0.7f, c.y + s);
        else if (icon == "up")
            p.addTriangle (c.x, c.y - s, c.x - s, c.y + s * 0.7f, c.x + s, c.y + s * 0.7f);
        else if (icon == "down")
            p.addTriangle (c.x, c.y + s, c.x - s, c.y - s * 0.7f, c.x + s, c.y - s * 0.7f);
        else if (icon == "menu")
            for (int i = -1; i <= 1; ++i)
                p.addRoundedRectangle (c.x - s * 1.2f, c.y + static_cast<float> (i) * s * 0.75f - s * 0.13f, s * 2.4f, s * 0.26f, s * 0.1f);
        g.fillPath (p);
        return;
    }
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), face.toNearestInt(), juce::Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const auto ledArea = r.removeFromLeft (r.getHeight()).withSizeKeepingCentre (9.0f, 9.0f);
    if (! skin().draw (g, b.getToggleState() ? "led-green-on" : "led-green-off", ledArea.getCentre()))
        draw::led (g, ledArea, juce::Colour (0xff3cf06a), b.getToggleState());
    g.setColour (colours::labelText.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.setFont (font (FontRole::label, 12.0f));
    g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centredLeft, 1);
}

void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // Three short grooves in the bottom right corner, quiet on the red panel.
    const float a = isMouseOver || isMouseDragging ? 0.55f : 0.3f;
    for (int i = 1; i <= 3; ++i)
    {
        const float d = static_cast<float> (i) * static_cast<float> (std::min (w, h)) / 4.0f;
        g.setColour (juce::Colours::black.withAlpha (a));
        g.drawLine (static_cast<float> (w) - d, static_cast<float> (h), static_cast<float> (w), static_cast<float> (h) - d, 1.2f);
    }
}

juce::Font LookAndFeel::getPopupMenuFont() { return font (FontRole::label, 14.0f); }
juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int) { return font (FontRole::label, 11.0f); }
juce::Font LookAndFeel::getLabelFont (juce::Label& l) { return l.getFont(); }
} // namespace syd::ui
