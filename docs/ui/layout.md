# User interface: background and layout

Status: editor v2: the rendered controls from Blender on the background design, HARDWARE, ABOUT and DIAG moved to the red band at the top right, and Morph with the same knob as the others plus a thin amber "as played" arc. See "Editor v2" below; "Built: editor v1" describes the first version and still holds where v2 does not say otherwise.

## Assets

| File | Size | Use |
|---|---|---|
| `assets/ui/source/vst-background.png` | 4800 x 3584, RGBA, 15.5 MB | The source design. Not embedded in the plugin. |
| `assets/ui/background@2x.jpg` | 1800 x 1344, 0.34 MB | Background for scale factors up to 2 |
| `assets/ui/background@3x.jpg` | 2700 x 2016, 0.81 MB | Background above scale factor 2 (4K screens, enlarged window) |

The JPEGs are made from the source with ImageMagick: alpha flattened onto `#1a1418`, resized, quality 92, 4:4:4 chroma, metadata stripped:

```
magick source/vst-background.png -background '#1a1418' -alpha remove -alpha off -resize 2700x2016 -strip -quality 92 -sampling-factor 4:4:4 background@3x.jpg
```

## Requirements for a plugin background

- **Fixed aspect ratio, resizable window.** The design is 4800 x 3584, ratio 1.339 (close to 4:3). The editor's base size is 900 x 672 logical pixels (exactly 0.1875 of the source). The window may be resized from 75 % to 200 % with the aspect ratio locked; JUCE's `ComponentBoundsConstrainer` handles that.
- **Sharp on HiDPI screens.** Windows display scaling (125 %, 150 %, 200 %) multiplies the pixel size. Draw the background from the 2x or 3x image, whichever is at least as large as the physical size, so it is never upscaled.
- **Small enough to embed.** The background is compiled into the plugin (JUCE BinaryData). The 15.5 MB PNG would bloat the plugin and slow loading; the JPEGs together are 1.1 MB. JPEG is fine because the design is a photographic texture without hard flat-colour graphics. Keep PNG only for small elements that need transparency (knob caps, LEDs).
- **Opaque and rectangular.** A plugin window is a plain rectangle; transparent pixels show the host's window colour. The source has only tiny transparent rounded corners, flattened onto dark `#1a1418`.
- **No text baked in for controls.** Knob labels, the preset name and values are drawn by the plugin, so they stay sharp at every size and can change per preset. Only the fixed artwork (title, maker) is part of the image.
- **sRGB.** The source is sRGB; keep it.

## Reference: the Nord Micro Modular panel

From the Nord Modular v3.0 manual, page 61 ("Knobs and buttons of Micro Modular"): one row along the front, left to right: SHIFT button, VOLUME knob, knobs 1, 2 and 3 (assignable per patch), a two-digit red LED display, and two buttons on the right. Above the row is a dark label strip with one box per control. The larger Nord Modular has 18 assignable knobs; the G2 has 8 assignable knobs per page with a button under each. Syd Vocoder needs 7 assignable knobs plus Morph, which is the G2's row of 8 in spirit.

## Proposed layout (mockup v1)

See `docs/ui/layout-mockup-v1.jpg`. Coordinates below are in the 1600 x 1195 preview (one third of the source); divide by 1.778 for base logical pixels.

1. **Top dark stripe** (y 40 to 155): preset display (two lines: number and preset name, "by" author), previous/next buttons, and a two-digit voice count display with up/down buttons, in the spirit of the Micro's LED display and buttons.
2. **Title band** (y 365 to 605): artwork only. Nothing on top of "SYD VOCODER" or "lloyd stellar".
3. **Row 1** (knobs at y about 790): seven per-preset knobs plus Morph, 180 px apart, each with a dark label box above (text set per preset). Morph is marked with a ring.
4. **Row 2** (knobs at y about 1075): fixed controls: INPUT gain with CLIP LED, OUTPUT level. (The CARRIER button is gone: the carrier is always internal.)
5. **Left vertical bar**: artwork only.

Open points of mockup v1, resolved in editor v1 (below): the knob caps are 64 logical px; row 1 was moved down so the Morph box clears "stellar" by 13 px; row 2 holds HARDWARE, ABOUT and DIAG where the CARRIER button was; values show in the display's second line.

## Editor v2

![Editor v2 at 100 %](screenshot-v2@1x.png)

`screenshot-v2@1x.png` is the editor at 100 % (900 x 672) and `screenshot-v2@2x.png` the same at a display scale of 2 (1800 x 1344), both with the start preset, Deep Vocoder. It has no Morph, so Morph is dimmed. Changes after testing in Ableton Live:

- **Morph** uses the same knob render as the other knobs. The brushed-aluminium ring is gone. Morph is marked by its label box (MORPH and what it moves) and by a thin track printed on the panel around the cap, 5 px outside it (radius 37). When Morph is played (knob, aftertouch or CC), an amber arc with a soft glow runs along the track from the minimum to the played value; at 0 nothing lights. The track lies under the knob's shadow, the arc above it. Tried and kept because it reads as part of the panel at 100 % and stays quiet when Morph is not played; an LED would have needed a place outside the grid.
- **HARDWARE, ABOUT and DIAG** are in the red band between the top stripe and the title band (y 88 to 205), on grid columns 5, 6 and 7 (x 555 to 849): label boxes y 116 to 138, buttons centred on y 164. That block spans the same width as the menu, previous / next and VOICES group above it (x 552 to 850): its right edge lines up with the VOICES buttons, its left edge with the menu button, and each column lines up with the row 1 knobs below. The title band starts 29 px below the buttons; nothing is drawn on "SYD VOCODER" or "lloyd stellar".
- **Row 2** keeps INPUT (column 0), CLIP (1) and OUTPUT (7) exactly where they were. Columns 2 to 6 are free.
- **Knobs** have a new render ([blender.md](blender.md)): a domed satin top that shows a soft reflection of the softbox, a polished bevel ring that catches a crisp highlight at the upper right, 36 knurled ridges, a skirt with a micro bevel, an engraved pointer filled with off-white paint, and a contact shadow where the knob meets the panel. Buttons, LEDs and displays were re-rendered under the same lighting.

- **About** shows the maker's website after "by Lloyd Stellar,": `lloydstellar.nl` in amber, underlined, with a hand cursor; a click opens https://lloydstellar.nl in the default browser (a `juce::HyperlinkButton`).

The snapshot tool now also writes `screenshot@200.png` (window at 200 %) and `morph-played.png` (the first preset with Morph, played at 89).

## Built: editor v1

![Editor v1 at 100 %](screenshot-v1@1x.png)

`screenshot-v1@1x.png` is the editor at 100 % (900 x 672), `screenshot-v1@2x.png` the same at a display scale of 2 (1800 x 1344, drawn from the 2x background, which is exactly 1800 px wide). Both show the start preset, Deep Vocoder, which has no Morph assignment, so Morph is dimmed.

### Code

- `src/plugin/PluginEditor.cpp`: the panel and all positions, in `namespace layout` at the top (base logical px). Change positions there.
- `src/plugin/ui/Skin.*`: colours, the embedded fonts, the images, the vector drawing of every control (`ui::draw`) and the LookAndFeel.
- `src/plugin/ui/Widgets.*`: knob, panel button, label box, LED, preset display (LCD), LED display, overlay.
- `tests/editor_tests.cpp` (ctest `editor_tests`): base size, resize limits and aspect ratio, the window size saved in the state, the preset menu. `build/syd_editor_tests --snapshot <dir>` writes screenshots: 100 %, 100 % at display scale 2, 75 %, the About, DIAG and "No voice input" overlays, the update notice, and every preset.

### Measured clearances (background@2x.jpg, divided by 2)

| Artwork | Logical px |
|---|---|
| Top dark stripe | y 22 to 88, full width |
| Title band | y 205 to 341 left of the notch, y 205 to 280 right of it |
| "SYD VOCODER" | x 45 to 585, y 218 to 252 |
| "lloyd stellar" | x 722 to 835, y 302 to 373 |
| Left vertical bar | x 0 to 39, down to y 432 |
| Red band between top stripe and title band | y 88 to 205 (editor v2 puts HARDWARE, ABOUT and DIAG on its right part) |
| Bottom edge of the case | y 668 |

In editor v1 nothing was drawn between y 88 and y 386; editor v2 uses the red band (y 88 to 205) on the right. The Morph label box (x 757 to 849, from y 386) is 13 px below "stellar".

### Layout (base logical px)

- Grid: eight columns, label boxes 92 wide, 101 apart, from x 50 to 849 (centred in the window).
- Top stripe, centre line y 55: preset display (LCD face x 50 to 538, y 30 to 80), menu button, previous, next (faces 40 x 34 at x 552, 604, 650), VOICES LED display (face x 718 to 784, y 32 to 78), VOICES caption and up/down buttons (24 x 22 at x 798 and 826).
- Row 1: label boxes y 386 to 416 (two lines possible), knob centres y 458.
- Red band (editor v2): label boxes y 116 to 138, controls centred on y 164: HARDWARE button with MICRO and OFF LEDs (column 5), ABOUT (6), DIAG (7). On the left, over columns 0 to 2 (x 50 to 344, y 116 to 176), the update notice: only there when lloydstellar.nl has a newer version.
- Row 2: label boxes y 522 to 544, controls centred on y 586: INPUT (column 0), CLIP LED (1), OUTPUT (7). Columns 2 to 6 are free (an input level meter could go there). In editor v1 HARDWARE, ABOUT and DIAG were in columns 2, 4 and 5 of this row.

### Behaviour

- Line 1 of the display: program number and preset name. Line 2: "by" author; while the mouse is over a control or drags it, that control's value instead: the Nord parameter value of a per-preset knob ("Level: 96", the Nord's knob law), Morph with its label and MIDI source ("Morph Vibrato: 92 (CC 1)"), INPUT and OUTPUT in dB, HARDWARE, VOICES ("Voices: 20 (this preset plays 16)" for per-voice presets), and a short description of the buttons.
- A click on the display or the menu button opens the preset menu (the display opens it on release, and not after a drag). Presets whose name starts with "Try:" go into a submenu "Try" (shown without the prefix).
- Dragging up or down on the display (12 px per step) or the mouse wheel steps through the presets, up is the next one; each step loads the preset. Drag and wheel stop at the first and last preset; previous and next wrap around and repeat while held (after 400 ms, then every 150 ms).
- Knobs: vertical or horizontal drag (200 px for the full range), mouse wheel, double-click returns to the preset's stored value (INPUT and OUTPUT to 0 dB). Values stay integers 0..127. A knob the preset does not use is dimmed, disabled and has an empty label box.
- Morph has a thin track printed around it; an amber arc on the track shows Morph as played (knob, aftertouch or CC; the processor's `morphShown`), so aftertouch is visible although the knob does not move. (Editor v1 had a full amber ring with a brighter arc.)
- CLIP lights for half a second after the input reached full scale. HARDWARE toggles Micro/Off; the green LEDs show the state.
- ABOUT opens an overlay with the credits (Nord Modular inspiration, the Clavia trademark line, the AGPLv3 note, the version, JUCE and the fonts). DIAG opens the diagnostics with the hardware settings (Micro hardware, ADC noise, DAC droop, Micro volume). A click outside the panel or on CLOSE closes them.
- Update notice: a dark plate with an amber outline and LED, "UPDATE AVAILABLE" and "Version x.y.z: click to download". A click opens lloydstellar.nl/syd-vocoder.html; the display's second line says so under the mouse. ABOUT has the "Check for updates" switch left of CLOSE and, when there is a newer version, a "Download version x.y.z" link right of it. The check is the shared module github.com/lloydstellar/update-check; it starts when the window is first on screen.
- "No voice input": an overlay shown after 2 s in which the host runs the plugin with no input bus enabled (`voiceSource` -1, which is Ableton Live without a sidechain). In Live it gives the routing steps, elsewhere a short pointer to the manual. It closes as soon as an input carries the voice; closed by hand, it stays closed until a voice input has come and gone again. ABOUT and DIAG take precedence.
- Window: 75 to 200 % of 900 x 672, aspect ratio locked, with a quiet corner grip. The size is saved in the plugin state (`editorScale`). The whole panel is laid out once at the base size and scaled with a transform, so text and vectors stay sharp.
- The editor timer runs at 30 Hz and only reads the processor's atomics and parameters.

### Fonts

Noto Sans Bold (labels, buttons) and Noto Sans Mono Bold and Medium (display, About and DIAG text), under the SIL Open Font License 1.1 (`assets/fonts/OFL.txt`). They are subset to Latin (Basic Latin, Latin-1 and a few punctuation marks, about 30 KB each) with fontTools:

```
pyftsubset NotoSans-Bold.ttf --unicodes="U+0020-007E,U+00A0-00FF,U+0131,U+0152-0153,U+0160-0161,U+0178,U+017D-017E,U+2018-201E,U+2022,U+2026,U+2032-2033,U+20AC,U+2122,U+2212" --layout-features='kern,liga,tnum' --output-file=assets/fonts/NotoSans-Bold.ttf
```

Embedded fonts make the plugin look the same on Windows, macOS and Linux.

### Rendered controls: how they replace the vector drawing

CMake embeds every `assets/ui/controls/*.png` (re-run CMake after adding files; `-DSYD_UI_CONTROLS_DIR=<dir>` tries renders from another folder). For each name below, if `<name>@2x.png` or `<name>@3x.png` exists, the image is drawn instead of the vector version; the @2x file up to a physical scale of 2, else @3x (whichever exists). Each image is drawn at its natural size (pixels / 2 or / 3) centred on the control's centre. It must fit in the control's bounds, which leave a margin for shadows and glow:

| Name | Control centre | Visible face (vector) | Largest image (logical px) |
|---|---|---|---|
| `knob`, `knob-shadow` | knob centre (also Morph) | cap 64 | 96 x 96 (288 px at 3x) |
| `button-up`, `button-down` | button centre | 40 x 34 | 52 x 46; one render serves all buttons, scaled by face / (40 x 34) |
| `led-red-off`, `led-red-on` | CLIP LED | 11 | 40 x 40 |
| `led-green-off`, `led-green-on` | HARDWARE and DIAG LEDs | 8 to 9 | 24 x 24 |
| `display-preset` | LCD centre | 488 x 50 | 504 x 66 |
| `display-led` | LED display centre | 66 x 46 | 82 x 62 |

Knob filmstrips: 128 frames of equal height stacked vertically; frame i is value i (the knobs are integers 0..127; INPUT and OUTPUT use the frame nearest their position). Shadow layers are one static frame. Morph uses the `knob` and `knob-shadow` renders; its track and amber arc are drawn by the plugin (editor v2; the `knob-morph` renders of v1 are gone). The display texts and digits are always drawn by the plugin on top of the display renders. Tested with synthetic images (`-DSYD_UI_CONTROLS_DIR`): frames and sizes land as described.

### Deviations from mockup v1

- The CARRIER button and its INT/EXT LEDs are gone (the carrier is always internal). In their place: HARDWARE (Micro/Off) with two green LEDs, ABOUT and DIAG.
- Each row 2 control has its own label box on the same grid as row 1, instead of one long strip.
- The preset display is wider (x 50 to 538) and starts on the grid's left edge; a menu button sits between it and previous/next.
- The VOICES buttons carry up/down arrows.
- Row 1 is 13 px below "stellar"; label boxes in row 1 are two lines high, so long labels ("Unvoiced Highpass") wrap instead of being cut.
- Labels are shown in capitals, as on the Nord panel.

### Open points

- Check in Ableton on Windows: the look at 125 % and 150 % display scaling, the popup menu scale, host resizing.
- The hover value display was checked in code, not in the screenshots (the snapshot tool has no mouse).
- Columns 2 to 6 of row 2 are free.
- Morph's arc and the band layout are judged in screenshots; check them in Ableton on Windows.

## Final look: realistic controls rendered in Blender

The background stays as designed: a deliberate homage to the Nord Micro Modular. Once the knobs, buttons and displays are on it, the whole is clearly its own instrument. The final interface gets realistic 3D controls rendered in Blender with the same lighting as the background. The working "simple layout" with plain controls comes first; the rendered controls replace them once everything works.

### Lighting of the background (measured)

Mean brightness of the source on an 8 x 6 grid (0 to 255, grey):

```
  48  47  48  55  70  85  64  56
  48  51  53  60  74  74  57  59
  35  34  35  37  44  40  47  50   <- dark title band
  49  55  60  47  41  43  56  66
  59  59  53  49  53  58  50  55
  59  50  46  54  51  65  59  44
```

The brightest area is the top, just right of centre: one broad, soft key light from above and slightly to the right, in front of the panel, reflecting in a satin or semi-gloss red finish. The lower half shows soft, mottled reflections (an environment, not a point light). Shadows of raised controls therefore fall down and slightly to the left, and are soft. The background was made in an image editor, so there is no Blender scene to copy; match the renders to it by eye with the setup below and compare side by side on the background.

### Render setup

- Camera: orthographic, looking straight down at the panel (the background has no perspective). One Blender unit per known physical size, so all controls share one scale.
- Light: a large area light (softbox) above and slightly to the right, plus a low-strength environment (HDRI) for the soft reflections. Same setup for every control.
- Render engine: Cycles. Colour management: Standard view transform (not Filmic or AgX), sRGB output, so colours match the background as-is.
- Output: PNG, RGBA, transparent background ("Film > Transparent").

### Deliverables per control type

- Knobs: a filmstrip (sprite sheet) of the rotating cap, 128 frames, rotation range 300 degrees (from -150 to +150 degrees; pointer at 7 o'clock for minimum, 5 o'clock for maximum), frames stacked vertically in one PNG. Render the shadow and the static parts (skirt, base ring) as a separate, non-rotating layer, so the shadow does not turn with the knob. Size: render at 3x the logical size (logical knob diameter about 65 px, so about 196 px per frame at 3x), and also provide a 2x version or let the build downscale.
- Morph knob: the same render as the knobs (editor v2); the plugin draws its marker.
- Buttons: two frames (up, pressed), same lighting.
- LEDs: off and on frames for red (clip), green (carrier INT/EXT) and any others; the "on" frame may include a soft glow that spills onto the panel (render with transparent background so the glow blends).
- Displays: the frame and glass of the preset display (two-line LCD) and the two-digit LED display, without content. The plugin draws the text and digits on top so they stay live.
- Label boxes: either part of a separate overlay render or drawn by the plugin; decide once the knob renders exist.

### File naming

`assets/ui/controls/<name>@3x.png` (and `@2x`), for example `knob@3x.png`, `knob-shadow@3x.png`, `knob-morph@3x.png`, `button@3x.png`, `led-red@3x.png`. Keep the .blend file in `assets/ui/source/` so renders can be redone.
