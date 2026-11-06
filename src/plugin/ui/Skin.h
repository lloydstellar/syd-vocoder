#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>

namespace syd::ui
{
// Colours of the designed interface (docs/ui/layout.md). The red and the dark band come
// from the background design; the rest is chosen to sit on it.
namespace colours
{
const juce::Colour labelBox { 0xe0201a20 };   // dark label boxes, a little lighter than the band
const juce::Colour labelText { 0xfff2ece8 };
const juce::Colour labelDim { 0x80f2ece8 };
const juce::Colour lcdGlass { 0xffb4cf86 };   // backlit green-yellow LCD
const juce::Colour lcdText { 0xff1b2312 };
const juce::Colour lcdTextDim { 0xff4c5c38 };
const juce::Colour ledOn { 0xffff3a24 };      // red seven-segment LED
const juce::Colour ledOff { 0xff3a0e0c };
const juce::Colour morphArc { 0xffffb02e };   // amber arc around Morph: Morph as played
const juce::Colour overlayPanel { 0xf0181316 };
} // namespace colours

// Embedded fonts (assets/fonts, SIL Open Font License 1.1): Noto Sans Bold for labels and
// buttons, Noto Sans Mono for the preset display.
enum class FontRole { label, lcdName, lcdLine };
juce::Font font (FontRole role, float height);

// Images of the controls. Rendered controls (Blender, docs/ui/layout.md) are embedded from
// assets/ui/controls/<name>@3x.png and @2x.png when those files exist at build time; when
// a control has no image, it is drawn as vectors. Each image is drawn at its natural size
// (pixels / 3 for @3x, pixels / 2 for @2x) centred on the control, so a render can be
// dropped in without changing the layout.
//
// Names: knob (filmstrip: 128 frames of equal height stacked vertically, frame i = value
// i), knob-shadow (one static frame), button-up, button-down, led-red-off, led-red-on,
// led-green-off, led-green-on, display-preset, display-led. Morph uses the knob images too.
class Skin
{
public:
    Skin();

    // The image for a control at this physical scale (@2x up to 2, else @3x; whichever
    // exists), or an invalid image. `density` receives the image's pixels per logical px.
    juce::Image image (const juce::String& name, float physicalScale, float& density) const;
    bool has (const juce::String& name) const { return images.count (name) > 0; }

    // Draws image `name` (frame `frame` of `frames`) at its natural size centred on `centre`.
    // Returns false if there is no such image.
    bool draw (juce::Graphics&, const juce::String& name, juce::Point<float> centre, int frame = 0, int frames = 1) const;
    // As draw(), for an image made for a face of size `reference`, scaled by face / reference
    // (buttons: one render, made for the 40 x 34 buttons, serves all button sizes).
    bool drawScaled (juce::Graphics&, const juce::String& name, juce::Rectangle<float> face, juce::Point<float> reference) const;

    // The background (2x or 3x JPEG, never upscaled) filling `area`.
    void drawBackground (juce::Graphics&, juce::Rectangle<float> area) const;

private:
    struct Pair
    {
        juce::Image x2, x3;
    };
    std::map<juce::String, Pair> images;
    Pair background;
};

// The shared skin (images decoded once per process).
const Skin& skin();

// Vector drawing of the controls, used when no image exists. All sizes in logical px.
namespace draw
{
void knobShadow (juce::Graphics&, juce::Rectangle<float> cap);
void knobCap (juce::Graphics&, juce::Rectangle<float> cap, float angle);
// Morph's marker: a thin track printed on the panel around the cap (under the shadow) and,
// drawn after the shadow, an amber arc from the minimum to Morph as played.
void morphTrack (juce::Graphics&, juce::Rectangle<float> cap, float start, float end, bool enabled);
void morphArc (juce::Graphics&, juce::Rectangle<float> cap, float start, float end, float played);
void button (juce::Graphics&, juce::Rectangle<float> face, bool down, bool highlighted);
void led (juce::Graphics&, juce::Rectangle<float> face, juce::Colour on, bool lit);
void labelBox (juce::Graphics&, juce::Rectangle<float> box, const juce::String& text, bool enabled);
void lcdFrame (juce::Graphics&, juce::Rectangle<float> face);
void ledDisplayFrame (juce::Graphics&, juce::Rectangle<float> face);
void sevenSegment (juce::Graphics&, juce::Rectangle<float> cell, int digit); // digit -1 = blank (ghost segments only)
} // namespace draw

// LookAndFeel of the editor: rotary knobs (filmstrip or vector), buttons, popup menus.
// Knobs read the slider properties "morph" (true for Morph) and "played" (0..1); buttons read "icon"
// ("left", "right", "menu", "up", "down", or none for text).
class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

// The cap of a knob inside its component: logical diameter 64 (docs/ui/layout.md).
constexpr float knobDiameter = 64.0f;
// Rotation: 300 degrees, pointer at 7 o'clock for the minimum and 5 o'clock for the maximum.
constexpr float knobStartAngle = juce::MathConstants<float>::pi * (7.0f / 6.0f);
constexpr float knobEndAngle = juce::MathConstants<float>::pi * (17.0f / 6.0f);
constexpr int knobFrames = 128;
// The face the button renders are made for (the preset and menu buttons).
const juce::Point<float> buttonReference { 40.0f, 34.0f };
} // namespace syd::ui
