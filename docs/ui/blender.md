# UI controls rendered in Blender

Status: second render of all controls (editor v2): a more lifelike knob, no Morph ring, an environment highlight and contact shadows. Made to the plan in [layout.md](layout.md), section "Final look: realistic controls rendered in Blender", at the sizes the editor expects (section "Rendered controls: how they replace the vector drawing"). Previews: `docs/ui/controls-preview.png` (assets composited onto the background with ImageMagick) and `docs/ui/screenshot-v2@1x.png` (the editor itself with the renders, from `build/syd_editor_tests --snapshot`).

## Install

Blender 5.2.3 LTS, portable Linux build, installed without root rights:

| | |
|---|---|
| URL | https://download.blender.org/release/Blender5.2/blender-5.2.3-linux-x64.tar.xz |
| Checksum file | https://download.blender.org/release/Blender5.2/blender-5.2.3.sha256 |
| SHA-256 | `78486c018b4443efe5e75ab54c290ed8c15abafd249b862c2c9ce2530a918eec` (verified with `sha256sum -c`) |
| Location | `~/.local/opt/blender-5.2.3/`, linked as `~/.local/bin/blender` |

```
cd <new empty dir>
curl -LO https://download.blender.org/release/Blender5.2/blender-5.2.3.sha256
curl -LO https://download.blender.org/release/Blender5.2/blender-5.2.3-linux-x64.tar.xz
grep linux-x64 blender-5.2.3.sha256 | sha256sum -c -
mkdir -p ~/.local/opt/blender-5.2.3
tar -xJf blender-5.2.3-linux-x64.tar.xz -C ~/.local/opt/blender-5.2.3 --strip-components=1
ln -sfn ~/.local/opt/blender-5.2.3/blender ~/.local/bin/blender
```

On Windows the same scripts work with the Blender 5.2 zip or installer; `scripts/render-controls.sh` needs a bash (Git Bash) and ImageMagick 7.

## Re-render

```
scripts/render-controls.sh                    # everything, 128 samples, 4 threads
scripts/render-controls.sh --jobs led-red-on,led-red-off --no-preview
scripts/render-controls.sh --samples 256 --threads 8
```

What it does:

1. `scripts/blender/controls.py` builds the scene from scratch in a factory-default Blender (no external models, textures or HDRIs), saves it to `assets/ui/source/controls.blend` and renders every control at 3x into a temporary folder.
2. `scripts/blender/postprocess.py` (Blender's own Python, which has numpy and OpenImageIO) stacks the knob frames into filmstrips, removes the faint alpha floor the shadow catcher leaves, adds the LED glow and writes `<name>@3x.png` plus a Lanczos-downscaled `<name>@2x.png` to `assets/ui/controls/`.
3. The knob filmstrips are reduced to 256-colour palette PNGs with alpha (libimagequant, dithered): with `pngquant` if it is installed, otherwise with `scripts/blender/quantize.py` run by the Python in `$QUANT_PYTHON` (a venv with `imagequant` and `Pillow`). Without either the filmstrips stay full-colour, about three times larger. Side by side at 300 % the quantised frames are indistinguishable from the originals.
4. `scripts/blender/preview.sh` composites the @2x assets onto `background@2x.jpg` at the editor v2 positions and writes `docs/ui/controls-preview.png`.

A full run takes about 40 minutes with 4 threads on an 8-core laptop CPU (no GPU); almost all of it is the 128 knob frames (about 17 s each, the engraved pointer and the finer knurl cost more than in the first render). Renders are deterministic (fixed seed), so a re-render without changes gives the same images apart from denoiser rounding.

The .blend is for looking at the scene and trying things by hand. The script is the source of truth: change `controls.py` and re-run rather than editing the .blend.

## Scene

- Units: 1 Blender unit = 1 mm. `PX_PER_MM = 3.2` logical px per mm, so the 20 mm knob is 64 logical px, the editor's cap size. Every control is modelled at origin, one at a time visible; all share the same camera, light and world.
- Camera: orthographic, straight down, `ortho_scale` = frame width in mm. Render size = frame size x 3.
- Light: one rectangular area light (softbox) of 260 x 180 mm at (+35, +160, +400) mm relative to the control: above the panel's top edge, slightly right, in front. That puts the brightest panel area at the top just right of centre, as in the background, and casts soft shadows down and a little to the left. Power 2.0 MW in mm units: a plain red panel with the background's colour (#991422) renders as about (149, 31, 40), close to the background at the knob row (153, 20, 34), so the controls are exposed like the background.
- World: a procedural grey environment, brighter above and towards the panel top, with a broad noise variation for soft mottled reflections. Low strength; it only shows in reflections. Plus a small bright "window" up and to the upper right (direction (0.35, 0.55, 0.76), 14 degrees across, strength 12, constants `WINDOW_*`). It lights almost nothing, but bevels tilted about 21 degrees towards it show a crisp highlight on their upper right side, as under a studio light. The mix node's factor must not be clamped, or the strength stops at 1.
- Panel: a plane with the sampled panel colour (red #991422 for knobs and LEDs, dark band #2F2130 for buttons and displays), set as shadow catcher. It is seen in reflections (the knob flanks pick up a red tint from it) and catches the shadows; it is never in the image itself. Its colour is multiplied by ambient occlusion (8 mm), so the panel at the foot of a knob, which the knurled flank mirrors, is darker.
- Cycles on CPU, 128 samples, adaptive sampling, OpenImageDenoise. Colour management: Standard view transform, look None, sRGB display. Film transparent. PNG, RGBA, 8 bit.

How the layers are separated:

- Knob filmstrip: the cap is visible; the panel is hidden from the camera but still reflected and still receives light. The frames hold only the cap, no shadow.
- Knob shadow layer: the cap is hidden from the camera but casts its shadow onto the shadow catcher. `postprocess.py` adds a contact shadow (constants `CONTACT`): a tight dark line at the foot (0.55, gaussian 2.5 px at 3x) and a faint occlusion halo (0.30, 11 px), shifted 1 px left and 1.5 px down. Cycles shows the soft softbox shadow, but hardly any occlusion where the cap stands on the panel, because the environment is weak; without it the knob seemed to float.
- Buttons, LEDs, displays: one image per state with the shadow included (they do not rotate).

## Design choices

Everything is our own design; nothing is copied from Clavia or another maker.

- Knob (editor v2): 20 mm across, 10.6 mm high. From the bottom: a skirt 0.7 mm high with a 0.25 mm micro bevel and a top that slopes up towards the body at 21 degrees; a body tapered from 8.7 to 7.4 mm radius with 36 rounded knurled ridges (0.38 mm deep); a small fillet; a polished bevel ring 0.9 mm wide at 21 degrees; and a domed top (radius 6.3 mm, 0.67 mm high, 12 degrees at its edge). The dome is steep enough to show a soft reflection of the softbox on its upper half; the bevel ring catches the window highlight as a crisp crescent at about 1 o'clock. The pointer is a groove 0.62 mm wide (2 logical px) and 0.22 mm deep, cut with a boolean along the dome from 1.9 to 5.9 mm radius, filled with off-white paint 0.07 mm below the surface, so the groove walls show as a thin dark edge.
- Knob materials: satin black plastic (`plastic()`), roughness 0.26 on the top, 0.16 on the bevel ring, 0.26 on the skirt and 0.6 on the knurl (with less specular, so the flank shows only a dark red tint of the panel). The roughness varies slowly over the part (+-0.035, noise at 0.12 per mm) and a fine grain in the normal (noise at 9 per mm, bump strength 0.035) breaks up the reflections. The paint is matte (0.55).
- What changed from the first render, and why: the first knob had a nearly flat top (0.35 mm dome), so it reflected only the grey sky and looked uniform; its fillets were too small to catch a highlight at 64 px; its flank mirrored the red panel as a bright red ring; and it had no contact shadow. Compared side by side as single frames on a crop of the background (2x and 1x) before re-rendering the filmstrip.
- Morph knob: the same render as the other knobs. The brushed-aluminium collar of the first render is gone: the dark knob fits the panel better. The editor draws Morph's track and amber "as played" arc.
- Buttons (re-rendered under the v2 environment, same model): rounded rectangle 40 x 34 logical px, satin black, 2.6 mm high, in a dark gap. Pressed: the cap sits at 0.9 mm, so the shadow almost disappears. The editor draws its icons and texts on top and scales the one render to the smaller VOICES buttons (24 x 22).
- LEDs: black bezel with a domed lens, 11 logical px across for the red CLIP LED and 9 px for the green HARDWARE LEDs. Off: dark red or green glossy lens. On: emissive lens with a warmer core, plus a soft halo added in post-processing on a transparent background, so it blends with any panel colour.
- Preset display: black bezel with rounded corners, recessed window with a yellow-green backlit STN LCD (colour from mockup v1, #B0D688) that dims slightly towards the edges, under a thin cover glass. No text.
- LED display: the same bezel with a dark red smoked filter window. No digits.
- Label boxes: not rendered. The plugin draws them (the preview draws simple ones with ImageMagick to show the look).

## Assets

All in `assets/ui/controls/`. Sizes are logical px; @3x and @2x are those times 3 and 2. Every layer of one control is drawn centred on the same point.

| Name | Logical frame | @3x px | @2x px | Content |
|---|---|---|---|---|
| `knob` | 66 x 66, 128 frames | 198 x 25344 | 132 x 16896 | Cap filmstrip, frames stacked vertically. Frame i (0..127) is value i: -150 degrees (pointer at 7 o'clock) to +150 degrees (5 o'clock). Cap 64 px across. |
| `knob-shadow` | 96 x 96 | 288 x 288 | 192 x 192 | Shadow of the cap with the contact shadow, drawn under the cap, same centre. Also used for Morph. |
| `button-up`, `button-down` | 52 x 46 | 156 x 138 | 104 x 92 | Button with shadow; face 40 x 34, centred. |
| `led-red-off`, `led-red-on` | 40 x 40 | 120 x 120 | 80 x 80 | LED (11 px) in its bezel, "on" with halo. |
| `led-green-off`, `led-green-on` | 24 x 24 | 72 x 72 | 48 x 48 | LED (9 px), "on" with halo. |
| `display-preset` | 504 x 66 | 1512 x 198 | 1008 x 132 | Bezel 488 x 50 at (8, 8). Window (text area): x 12.6 to 491.4, y 12.6 to 53.4. |
| `display-led` | 82 x 62 | 246 x 186 | 164 x 124 | Bezel 66 x 46 at (8, 8). Window (digit area): x 12.6 to 69.4, y 12.6 to 49.4. |

File sizes (this render):

| File | @3x | @2x |
|---|---|---|
| `knob` | 2.37 MB | 753 KB |
| `knob-shadow` | 13 KB | 7 KB |
| `button-up` | 15 KB | 7 KB |
| `button-down` | 13 KB | 6 KB |
| `led-red-off` | 3 KB | 2 KB |
| `led-red-on` | 9 KB | 5 KB |
| `led-green-off` | 2 KB | 1 KB |
| `led-green-on` | 5 KB | 3 KB |
| `display-preset` | 177 KB | 75 KB |
| `display-led` | 27 KB | 12 KB |
| Total | | 3.51 MB |

The knob filmstrip is larger than in the first render (finer knurl, grain and the engraved pointer give the quantiser more to do), but without the Morph filmstrip the total is about half.

Draw order for a knob: `knob-shadow`, then the frame of `knob` for the current value. Both are centred on the knob axis. For Morph the editor draws its track before the shadow and its amber arc after it.

## How the knob was developed (v2)

Iterate on single still frames, not on the filmstrip: `controls.py --jobs knob,knob-shadow --frames 1 --still-frame 40` renders frame 40 and the shadow in under a minute; run `postprocess.py` on that raw folder (move `knob.png` to `knob/000.png` first, so it is treated as a one-frame strip) and composite the @3x result scaled to 2x and 1x onto a crop of the background next to the current asset. Re-render the 128 frames only once a still is clearly better.

## Open points

- Knob filmstrips are the largest files (see table); the plugin binary is 13.7 MB on Linux with all renders embedded (17 MB with the Morph filmstrip of the first render). If the plugin binary should be smaller: the cap is round and the light does not move, so only the pointer (and the flutes, which hardly show) change with rotation. A static cap plus a small pointer-only filmstrip would be a fraction of the size. Not done, because layout.md asks for a full cap filmstrip.
- The VOICES buttons (24 x 22) use the 40 x 34 render scaled down, which squeezes the bevel slightly. A separate small render is cheap if it shows.
- LCD colour and the red filter of the LED display are taken from mockup v1 and judged by eye; adjust in `build_materials()` if the text colours in the editor need more contrast.
- Lighting was matched by eye against the background, as layout.md says; there is no reference scene. Light position, size and power are constants at the top of `controls.py`.
