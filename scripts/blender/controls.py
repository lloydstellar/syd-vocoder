# Syd Vocoder: realistic controls rendered with Blender (Cycles, CPU).
#
# Builds the whole scene from scratch (no external models, textures or HDRIs),
# renders every control at 3x the logical size and writes the raw renders to
# an output directory. scripts/blender/postprocess.py turns those into the
# final assets (filmstrips, glow, 2x versions). scripts/render-controls.sh
# runs both.
#
# Usage:
#   blender -b --factory-startup -P scripts/blender/controls.py -- \
#       --out <raw dir> [--jobs knob,button-up,...] [--samples N] [--frames N]
#       [--save-blend assets/ui/source/controls.blend]
#
# Units: 1 Blender unit = 1 mm. PX_PER_MM logical pixels per mm, so a knob of
# 20 mm is 64 logical px across. All controls share one scale and one light.
#
# Copyright (C) 2026 Lloyd Stellar. AGPLv3, see LICENSE.

import argparse
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

PX_PER_MM = 3.2       # logical px per mm (knob 20 mm -> 64 px)
SCALE = 3             # render scale (3x); 2x is made by downscaling
KNOB_FRAMES = 128
KNOB_RANGE_DEG = 300.0  # -150 .. +150 degrees, 0 = pointer at 12 o'clock


def srgb_to_linear(c):
    c = c / 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def rgb(r, g, b):
    """sRGB 0..255 -> linear RGBA tuple for material inputs."""
    return (srgb_to_linear(r), srgb_to_linear(g), srgb_to_linear(b), 1.0)


# ---------------------------------------------------------------------------
# Colours sampled from assets/ui/background@2x.jpg (20 x 20 px means).
# Red panel at the knob row: #991422 .. #9B1D28. Dark band: #2E212F .. #302231.
PANEL_RED = rgb(153, 20, 34)
PANEL_DARK = rgb(47, 33, 48)


# ---------------------------------------------------------------------------
# Scene setup

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def setup_render(samples, threads):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = 0.005
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = 'OPENIMAGEDENOISE'
    except TypeError:
        pass
    sc.cycles.max_bounces = 8
    sc.cycles.glossy_bounces = 4
    sc.cycles.transparent_max_bounces = 8
    sc.cycles.caustics_reflective = False
    sc.cycles.caustics_refractive = False
    sc.cycles.seed = 7
    sc.render.film_transparent = True
    sc.render.use_persistent_data = True
    # the machine is shared: a fixed, small number of render threads
    sc.render.threads_mode = 'FIXED'
    sc.render.threads = threads
    sc.render.resolution_percentage = 100
    sc.render.pixel_aspect_x = 1.0
    sc.render.pixel_aspect_y = 1.0
    sc.render.filter_size = 1.2
    sc.view_settings.view_transform = 'Standard'
    sc.view_settings.look = 'None'
    sc.view_settings.exposure = 0.0
    sc.view_settings.gamma = 1.0
    sc.display_settings.display_device = 'sRGB'
    sc.sequencer_colorspace_settings.name = 'sRGB'
    im = sc.render.image_settings
    im.file_format = 'PNG'
    im.color_mode = 'RGBA'
    im.color_depth = '8'
    im.compression = 15


def node_tree(idblock):
    try:
        idblock.use_nodes = True
    except (AttributeError, TypeError):
        pass
    return idblock.node_tree


def setup_world():
    """Low, soft environment for reflections: a grey sky that is brighter
    above and towards the top of the panel, with a broad mottled variation
    like the soft reflections in the lower half of the background."""
    w = bpy.data.worlds.new("SoftEnvironment")
    bpy.context.scene.world = w
    nt = node_tree(w)
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputWorld')
    bg = nt.nodes.new('ShaderNodeBackground')
    tc = nt.nodes.new('ShaderNodeTexCoord')
    # brightness from the direction: up (z) and towards the panel top (y)
    mix = nt.nodes.new('ShaderNodeVectorMath')
    mix.operation = 'DOT_PRODUCT'
    mix.inputs[1].default_value = (0.15, 0.45, 0.88)
    ramp = nt.nodes.new('ShaderNodeValToRGB')
    cr = ramp.color_ramp
    cr.elements[0].position = 0.0
    cr.elements[0].color = (0.010, 0.009, 0.010, 1)
    cr.elements[1].position = 1.0
    cr.elements[1].color = (0.30, 0.29, 0.29, 1)
    e = cr.elements.new(0.55)
    e.color = (0.07, 0.065, 0.066, 1)
    noise = nt.nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 1.6
    noise.inputs['Detail'].default_value = 1.0
    mul = nt.nodes.new('ShaderNodeMix')
    mul.data_type = 'RGBA'
    mul.blend_type = 'MULTIPLY'
    mul.inputs['Factor'].default_value = 0.5
    nt.links.new(tc.outputs['Generated'], mix.inputs[0])
    nt.links.new(mix.outputs['Value'], ramp.inputs['Fac'])
    nt.links.new(tc.outputs['Generated'], noise.inputs['Vector'])
    nt.links.new(ramp.outputs['Color'], mul.inputs['A'])
    nt.links.new(noise.outputs['Color'], mul.inputs['B'])
    # A small bright "window" up and to the right, at a lower elevation than
    # the softbox. It lights nothing much, but rounded edges and bevels that
    # face it show a crisp highlight on their upper right side, as on a real
    # control under a studio light.
    wdot = nt.nodes.new('ShaderNodeVectorMath')
    wdot.operation = 'DOT_PRODUCT'
    wdot.inputs[1].default_value = WINDOW_DIR
    wmr = nt.nodes.new('ShaderNodeMapRange')
    wmr.interpolation_type = 'SMOOTHSTEP'
    wmr.inputs['From Min'].default_value = math.cos(math.radians(WINDOW_RADIUS_DEG))
    wmr.inputs['From Max'].default_value = math.cos(math.radians(WINDOW_RADIUS_DEG * 0.4))
    wmr.inputs['To Min'].default_value = 0.0
    wmr.inputs['To Max'].default_value = WINDOW_STRENGTH
    add = nt.nodes.new('ShaderNodeMix')
    add.data_type = 'RGBA'
    add.blend_type = 'ADD'
    add.clamp_factor = False     # the factor is the strength, above 1
    add.inputs['B'].default_value = (1.0, 0.98, 0.96, 1)
    nt.links.new(tc.outputs['Generated'], wdot.inputs[0])
    nt.links.new(wdot.outputs['Value'], wmr.inputs['Value'])
    nt.links.new(wmr.outputs['Result'], add.inputs['Factor'])
    nt.links.new(mul.outputs['Result'], add.inputs['A'])
    nt.links.new(add.outputs['Result'], bg.inputs['Color'])
    bg.inputs['Strength'].default_value = 1.0
    nt.links.new(bg.outputs['Background'], out.inputs['Surface'])


# The environment's highlight window: direction (unit vector, up and to the
# upper right), angular radius and strength (added to the sky colour).
WINDOW_DIR = tuple(v / math.sqrt(0.35 ** 2 + 0.55 ** 2 + 0.76 ** 2)
                   for v in (0.35, 0.55, 0.76))
WINDOW_RADIUS_DEG = 14.0
WINDOW_STRENGTH = 12.0


def setup_light():
    """One large soft area light (softbox) above the panel top, slightly to
    the right and in front of the panel, as measured on the background."""
    ld = bpy.data.lights.new("Softbox", 'AREA')
    ld.shape = 'RECTANGLE'
    ld.size = 260.0
    ld.size_y = 180.0
    ld.energy = LIGHT_POWER_W
    ld.color = (1.0, 0.985, 0.97)
    try:
        ld.cycles.max_bounces = 16
    except AttributeError:
        pass
    ob = bpy.data.objects.new("Softbox", ld)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = LIGHT_POS
    d = (Vector((0, 0, 0)) - ob.location).normalized()
    ob.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    return ob


# Light position in mm relative to the control: to the right (+x), towards
# the top of the panel (+y) and in front of it (+z). Tuned by eye against the
# background (see docs/ui/blender.md).
LIGHT_POS = (35.0, 160.0, 400.0)
LIGHT_POWER_W = 2.0e6   # Blender units are mm, so the power is large


def setup_camera():
    cd = bpy.data.cameras.new("TopCamera")
    cd.type = 'ORTHO'
    cd.clip_start = 1.0
    cd.clip_end = 1000.0
    ob = bpy.data.objects.new("TopCamera", cd)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = (0, 0, 200.0)
    ob.rotation_euler = (0, 0, 0)
    bpy.context.scene.camera = ob
    return ob


# ---------------------------------------------------------------------------
# Materials

def principled(name, base, rough, metallic=0.0, spec=0.5, coat=0.0,
               coat_rough=0.05, emission=None, emission_strength=0.0,
               aniso=0.0, radial_tangent=False):
    m = bpy.data.materials.new(name)
    nt = node_tree(m)
    p = nt.nodes.get('Principled BSDF')
    if p is None:
        nt.nodes.clear()
        p = nt.nodes.new('ShaderNodeBsdfPrincipled')
        o = nt.nodes.new('ShaderNodeOutputMaterial')
        nt.links.new(p.outputs[0], o.inputs['Surface'])
    p.inputs['Base Color'].default_value = base
    p.inputs['Roughness'].default_value = rough
    p.inputs['Metallic'].default_value = metallic
    p.inputs['Specular IOR Level'].default_value = spec
    p.inputs['Coat Weight'].default_value = coat
    p.inputs['Coat Roughness'].default_value = coat_rough
    if emission is not None:
        p.inputs['Emission Color'].default_value = emission
        p.inputs['Emission Strength'].default_value = emission_strength
    if aniso > 0:
        p.inputs['Anisotropic'].default_value = aniso
        if radial_tangent:
            t = nt.nodes.new('ShaderNodeTangent')
            t.direction_type = 'RADIAL'
            t.axis = 'Z'
            nt.links.new(t.outputs['Tangent'], p.inputs['Tangent'])
    m.diffuse_color = base
    return m, p, nt


def plastic(name, base, rough, rough_var=0.035, grain=0.035, spec=0.5):
    """Moulded plastic: roughness that varies slowly over the part (by
    +-rough_var) and a fine grain in the normal (a light spark texture), so
    reflections are not perfectly uniform. Coordinates in object space, mm."""
    m, p, nt = principled(name, base, rough, spec=spec)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    big = nt.nodes.new('ShaderNodeTexNoise')
    big.inputs['Scale'].default_value = 0.12
    big.inputs['Detail'].default_value = 2.0
    nt.links.new(tc.outputs['Object'], big.inputs['Vector'])
    mr = nt.nodes.new('ShaderNodeMapRange')
    mr.inputs['From Min'].default_value = 0.3
    mr.inputs['From Max'].default_value = 0.7
    mr.inputs['To Min'].default_value = rough - rough_var
    mr.inputs['To Max'].default_value = rough + rough_var
    nt.links.new(big.outputs['Fac'], mr.inputs['Value'])
    nt.links.new(mr.outputs['Result'], p.inputs['Roughness'])
    if grain > 0:
        fine = nt.nodes.new('ShaderNodeTexNoise')
        fine.inputs['Scale'].default_value = 9.0
        fine.inputs['Detail'].default_value = 3.0
        nt.links.new(tc.outputs['Object'], fine.inputs['Vector'])
        bump = nt.nodes.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = grain
        bump.inputs['Distance'].default_value = 0.02
        nt.links.new(fine.outputs['Fac'], bump.inputs['Height'])
        nt.links.new(bump.outputs['Normal'], p.inputs['Normal'])
    return m


def panel_material(name, base):
    """Panel stand-in. Its colour is darkened by ambient occlusion, so the
    panel next to a control's base is darker where the control reflects it
    (the knurled flank of a knob sees mostly the panel at its foot)."""
    m, p, nt = principled(name, base, 0.5, spec=0.05)
    ao = nt.nodes.new('ShaderNodeAmbientOcclusion')
    ao.samples = 16
    ao.inputs['Distance'].default_value = 8.0
    ao.inputs['Color'].default_value = base
    nt.links.new(ao.outputs['Color'], p.inputs['Base Color'])
    return m


def glass_material(name, tint=(1, 1, 1, 1), gloss_rough=0.04):
    """Thin cover glass: Fresnel mix of a glossy reflection and a transparent
    pass-through, so light and shadow rays reach the panel below."""
    m = bpy.data.materials.new(name)
    nt = node_tree(m)
    nt.nodes.clear()
    o = nt.nodes.new('ShaderNodeOutputMaterial')
    tr = nt.nodes.new('ShaderNodeBsdfTransparent')
    tr.inputs['Color'].default_value = tint
    gl = nt.nodes.new('ShaderNodeBsdfGlossy')
    gl.inputs['Roughness'].default_value = gloss_rough
    fr = nt.nodes.new('ShaderNodeFresnel')
    fr.inputs['IOR'].default_value = 1.5
    mx = nt.nodes.new('ShaderNodeMixShader')
    nt.links.new(fr.outputs[0], mx.inputs['Fac'])
    nt.links.new(tr.outputs[0], mx.inputs[1])
    nt.links.new(gl.outputs[0], mx.inputs[2])
    nt.links.new(mx.outputs[0], o.inputs['Surface'])
    return m


def lcd_material(base):
    """Backlit STN LCD: diffuse plus a weak emission, both dimmed towards
    the edges of the window (uneven backlight, shade under the bezel).
    The vignette works in object space; the window is centred on its
    origin and LCD_HALF holds its half size in mm."""
    m, p, nt = principled("LCD", base, 0.65, spec=0.3, emission=base,
                          emission_strength=0.18)
    tc = nt.nodes.new('ShaderNodeTexCoord')
    sep = nt.nodes.new('ShaderNodeSeparateXYZ')
    nt.links.new(tc.outputs['Object'], sep.inputs[0])
    facs = []
    for axis, half, inner in (('X', LCD_HALF[0], 0.94), ('Y', LCD_HALF[1], 0.62)):
        ab = nt.nodes.new('ShaderNodeMath')
        ab.operation = 'ABSOLUTE'
        nt.links.new(sep.outputs[axis], ab.inputs[0])
        mr = nt.nodes.new('ShaderNodeMapRange')
        mr.interpolation_type = 'SMOOTHSTEP'
        mr.inputs['From Min'].default_value = half * inner
        mr.inputs['From Max'].default_value = half
        mr.inputs['To Min'].default_value = 1.0
        mr.inputs['To Max'].default_value = 0.72
        nt.links.new(ab.outputs[0], mr.inputs['Value'])
        facs.append(mr)
    mul = nt.nodes.new('ShaderNodeMath')
    mul.operation = 'MULTIPLY'
    nt.links.new(facs[0].outputs['Result'], mul.inputs[0])
    nt.links.new(facs[1].outputs['Result'], mul.inputs[1])
    for inp in ('Base Color', 'Emission Color'):
        mx = nt.nodes.new('ShaderNodeMix')
        mx.data_type = 'RGBA'
        mx.blend_type = 'MULTIPLY'
        mx.inputs['Factor'].default_value = 1.0
        mx.inputs['A'].default_value = base
        nt.links.new(mul.outputs[0], mx.inputs['B'])
        nt.links.new(mx.outputs['Result'], p.inputs[inp])
    return m


def build_materials():
    M = {}
    # Satin black plastic of the knob: the top a little glossier than the
    # knurled body; the skirt in between. Roughness varies slowly over the
    # surface and a fine grain breaks up the reflections (see plastic()).
    M['cap'] = plastic("CapTop", rgb(13, 12, 13), 0.26)
    M['knurl'] = plastic("CapKnurl", rgb(13, 12, 13), 0.6, spec=0.2)
    M['skirt'] = plastic("CapSkirt", rgb(15, 14, 15), 0.26)
    # the bevel ring around the top: polished in the mould, a little glossier
    M['bevel'] = plastic("CapBevel", rgb(13, 12, 13), 0.16, rough_var=0.02)
    # Off-white pointer paint, matte.
    M['paint'] = plastic("PointerPaint", rgb(218, 214, 204), 0.55, grain=0.0)
    # Panel stand-ins (shadow catchers, seen only in reflections).
    M['panel_red'] = panel_material("PanelRed", PANEL_RED)
    M['panel_dark'] = panel_material("PanelDark", PANEL_DARK)
    # Button plastic: slightly lighter, more matte than the knob.
    M['button'] = principled("ButtonPlastic", rgb(16, 15, 17), 0.45)[0]
    M['gap'] = principled("PanelGap", rgb(6, 5, 6), 0.8, spec=0.2)[0]
    # Display bezel.
    M['bezel'] = principled("BezelBlack", rgb(20, 19, 21), 0.34)[0]
    # Reflective/backlit STN LCD (yellow-green, colour from mockup v1).
    lcd_base = rgb(176, 214, 136)
    M['lcd'] = lcd_material(lcd_base)
    M['glass'] = glass_material("CoverGlass")
    # Smoked red filter of the LED display.
    M['ledfilter'] = principled("LEDFilter", rgb(42, 6, 8), 0.07, spec=0.5,
                                coat=1.0, coat_rough=0.03)[0]
    # LED bezel and lenses.
    M['ledbezel'] = principled("LEDBezel", rgb(18, 17, 18), 0.32)[0]
    for col, base_off, emit in (
            ('red', rgb(92, 8, 8), (1.0, 0.045, 0.02, 1)),
            ('green', rgb(14, 62, 16), (0.06, 1.0, 0.08, 1))):
        M[f'lens_{col}_off'] = principled(
            f"Lens_{col}_off", base_off, 0.18, spec=0.5, coat=1.0,
            coat_rough=0.03)[0]
        m, p, nt = principled(f"Lens_{col}_on", base_off, 0.18, spec=0.5,
                              coat=1.0, coat_rough=0.03, emission=emit,
                              emission_strength=1.7)
        # hot centre: whiter where the lens faces the camera
        lw = nt.nodes.new('ShaderNodeLayerWeight')
        lw.inputs['Blend'].default_value = 0.5
        mx = nt.nodes.new('ShaderNodeMix')
        mx.data_type = 'RGBA'
        mx.inputs['A'].default_value = (1.0, 0.22, 0.10, 1) if col == 'red' \
            else (0.30, 1.0, 0.30, 1)
        mx.inputs['B'].default_value = emit
        mr = nt.nodes.new('ShaderNodeMapRange')
        mr.inputs['From Min'].default_value = 0.0
        mr.inputs['From Max'].default_value = 0.22
        nt.links.new(lw.outputs['Facing'], mr.inputs['Value'])
        nt.links.new(mr.outputs['Result'], mx.inputs['Factor'])
        nt.links.new(mx.outputs['Result'], p.inputs['Emission Color'])
        M[f'lens_{col}_on'] = m
    return M


# ---------------------------------------------------------------------------
# Geometry: profiles swept along a closed path

def circle_path(n):
    def path(d, ang_mod=None):
        pts = []
        for k in range(n):
            a = 2 * math.pi * k / n
            r = d + (ang_mod(a) if ang_mod else 0.0)
            pts.append((r * math.cos(a), r * math.sin(a)))
        return pts
    return path


def rrect_path(w, h, radius, corner_seg=16):
    """Rounded rectangle of size w x h (mm) with corner radius `radius`,
    offset by d (positive = outward). Same vertex count for every d."""
    def path(d, ang_mod=None):
        r = radius + d
        hx = w / 2 - radius
        hy = h / 2 - radius
        pts = []
        for cx, cy, a0 in ((hx, hy, 0.0), (-hx, hy, 90.0),
                           (-hx, -hy, 180.0), (hx, -hy, 270.0)):
            for k in range(corner_seg + 1):
                a = math.radians(a0 + 90.0 * k / corner_seg)
                pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        return pts
    return path


def sweep(name, path, profile, mat_for_row=None, cap_top=True,
          ang_mod_for_row=None):
    """profile: list of (d, z) from the outer bottom inwards and upwards.
    Each row becomes a ring along path(d). Quads between rings; the last ring
    is closed with an n-gon when cap_top. mat_for_row(i) -> material index."""
    bm = bmesh.new()
    rings = []
    for i, (d, z) in enumerate(profile):
        mod = ang_mod_for_row(i) if ang_mod_for_row else None
        ring = [bm.verts.new((x, y, z)) for x, y in path(d, mod)]
        rings.append(ring)
    n = len(rings[0])
    for i in range(len(rings) - 1):
        a, b = rings[i], rings[i + 1]
        for k in range(n):
            k2 = (k + 1) % n
            f = bm.faces.new((a[k], a[k2], b[k2], b[k]))
            f.smooth = True
            if mat_for_row:
                f.material_index = mat_for_row(i)
    if cap_top:
        # close the top with a fan around a centre vertex (no long n-gon
        # triangles, which shade badly)
        f = bm.faces.new(rings[-1])
        res = bmesh.ops.poke(bm, faces=[f])
        for f2 in res['faces']:
            f2.smooth = True
            if mat_for_row:
                f2.material_index = mat_for_row(len(rings) - 1)
    bm.normal_update()
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    # Winding is consistent by construction (counter-clockwise path): faces
    # point outwards and upwards, and inwards on the inner wall of a window.
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def arc(cx, cz, r, a0, a1, n):
    """Points (d, z) on an arc in the profile plane, angles in degrees,
    d grows outwards."""
    out = []
    for k in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * k / n)
        out.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return out


def box(name, sx, sy, sz, loc):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc
    return ob


def plane(name, sx, sy, z, mat):
    ob = box(name, sx, sy, 0.0001, (0, 0, z))
    ob.data.materials.append(mat)
    return ob


# ---------------------------------------------------------------------------
# Controls

# Knob cap (radius mm, height mm). Our own design: a low skirt with a sloped
# top and a micro bevel on its edge, a slightly tapered body with 40 knurled
# ridges, a rounded top edge and a domed top with an engraved pointer line
# filled with paint. 20 mm across, 11 mm high. The dome is steep enough at
# its edge (about 13 degrees) to pick up a soft reflection of the softbox on
# the upper half of the top, as a real satin cap does.
KNOB_R = 10.0
KNOB_RIDGES = 36
KNOB_RIDGE_DEPTH = 0.38
KNOB_TOP_Z = 9.97       # top face (dome) height at its edge
KNOB_TOP_R = 6.30       # radius of the top face (dome)
KNOB_DOME = 0.67        # dome height above its edge (12 degrees at the edge)


def knob_top_z(r):
    """Height of the domed top face at radius r (r <= KNOB_TOP_R)."""
    return KNOB_TOP_Z + KNOB_DOME * (1.0 - (r / KNOB_TOP_R) ** 2)


def knob_profile():
    p = []
    mats = []      # 0 top plastic, 1 knurl, 2 skirt, 3 bevel ring
    knurl = []
    # skirt: short vertical edge, a 0.25 mm micro bevel, a top sloping up
    # towards the body at 21 degrees, so its upper right side catches the
    # environment's highlight window
    p += [(10.0, 0.0), (10.0, 0.70)]
    p += arc(9.75, 0.70, 0.25, 0, 69, 5)[1:]              # -> (9.84, 0.93)
    p += [(9.45, 1.08), (9.15, 1.20)]
    p += arc(9.04, 1.49, 0.30, 291, 180, 5)[1:]           # fillet -> (8.74, 1.49)
    skirt_end = len(p) - 1
    body0 = len(p)
    # knurled body, tapered 8.7 -> 7.4 mm
    nb = 16
    for k in range(nb + 1):
        t = k / nb
        p.append((8.70 - 1.30 * t, 1.62 + (9.30 - 1.62) * t))
    body1 = len(p) - 1
    # top edge: a small fillet, then a bevel ring at 21 degrees (0.9 mm wide,
    # it catches the highlight window as a crisp crescent), then the dome
    p += arc(7.05, 9.30, 0.35, 0, 69, 6)[1:]              # -> (7.18, 9.63)
    bevel0 = len(p) - 1
    p += [(6.75, 9.63 + 0.43 * math.tan(math.radians(21)))]
    p += [(KNOB_TOP_R, KNOB_TOP_Z)]
    bevel1 = len(p) - 1
    for r in (6.0, 5.6, 5.1, 4.5, 3.8, 3.0, 2.2, 1.5, 0.9, 0.4, 0.05):
        p.append((r, knob_top_z(r)))
    for i, (d, z) in enumerate(p):
        if body0 <= i <= body1:
            t = (i - body0) / (body1 - body0)
            # fade the ridges in and out at both ends of the body
            w = min(1.0, t / 0.10, (1.0 - t) / 0.08)
        else:
            w = 0.0
        knurl.append(max(0.0, w))
        if i <= skirt_end:
            mats.append(2)
        elif bevel0 <= i < bevel1:
            mats.append(3)
        elif body0 - 1 <= i < body1:
            mats.append(1)
        else:
            mats.append(0)
    return p, knurl, mats


def ridge(a):
    # evenly rounded ridges and grooves
    return -KNOB_RIDGE_DEPTH * 0.5 * (1.0 - math.cos(KNOB_RIDGES * a))


def dome_strip(name, r0, r1, half_w, z_off, depth=None, n=16):
    """A strip along +y following the dome at height knob_top_z + z_off.
    With depth, a closed slab from z_off - depth to z_off + 2 (a cutter)."""
    bm = bmesh.new()
    rows = []
    for k in range(n + 1):
        r = r0 + (r1 - r0) * k / n
        z = knob_top_z(min(r, KNOB_TOP_R)) + z_off
        if depth is None:
            rows.append((bm.verts.new((-half_w, r, z)), bm.verts.new((half_w, r, z))))
        else:
            zb = z - depth
            rows.append((bm.verts.new((-half_w, r, zb)), bm.verts.new((half_w, r, zb)),
                         bm.verts.new((half_w, r, z + 2.0)), bm.verts.new((-half_w, r, z + 2.0))))
    for k in range(n):
        a, b = rows[k], rows[k + 1]
        if depth is None:
            bm.faces.new((a[0], a[1], b[1], b[0]))
        else:
            for j in range(4):
                j2 = (j + 1) % 4
                bm.faces.new((a[j], b[j], b[j2], a[j2]))
    if depth is not None:
        bm.faces.new(tuple(reversed(rows[0])))
        bm.faces.new(rows[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = depth is None
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


# Pointer: an engraved groove 0.62 mm wide (2 logical px) from near the centre
# to the top edge, filled with off-white paint 0.07 mm below the surface.
PTR_R0, PTR_R1, PTR_W = 1.9, 5.9, 0.62


def build_knob(M, name="KnobCap"):
    prof, kn, mats = knob_profile()
    seg = KNOB_RIDGES * 18
    path = circle_path(seg)

    def mod_for_row(i):
        w = kn[i]
        if w <= 0:
            return None
        return lambda a: w * ridge(a)

    cap = sweep(name, path, prof, mat_for_row=lambda i: mats[i],
                ang_mod_for_row=mod_for_row)
    cap.data.materials.append(M['cap'])
    cap.data.materials.append(M['knurl'])
    cap.data.materials.append(M['skirt'])
    cap.data.materials.append(M['bevel'])
    # engrave the pointer groove (boolean, applied once)
    cutter = dome_strip(name + "Groove", PTR_R0, PTR_R1, PTR_W / 2, 0.0, depth=0.22)
    mod = cap.modifiers.new("Groove", 'BOOLEAN')
    mod.operation = 'DIFFERENCE'
    mod.object = cutter
    try:
        mod.solver = 'EXACT'
    except TypeError:
        pass
    with bpy.context.temp_override(object=cap, active_object=cap,
                                   selected_objects=[cap]):
        bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter)
    # the paint fill, slightly narrower than the groove so its walls show
    ptr = dome_strip(name + "Pointer", PTR_R0 + 0.08, PTR_R1 - 0.08,
                     PTR_W / 2 - 0.03, -0.07)
    ptr.data.materials.append(M['paint'])
    ptr.parent = cap
    return cap, [cap, ptr]


BUTTON_W, BUTTON_H, BUTTON_R = 12.5, 10.625, 1.7   # 40 x 34 logical px
BUTTON_UP_Z, BUTTON_DOWN_Z = 2.6, 0.9


def build_button(M, z, name):
    prof = [(0.0, 0.0), (0.0, z - 0.7)]
    prof += arc(-0.7, z - 0.7, 0.7, 0, 90, 8)[1:]          # -> (-0.7, z)
    prof += [(-1.0, z), (-1.4, z)]
    ob = sweep(name, rrect_path(BUTTON_W, BUTTON_H, BUTTON_R), prof)
    ob.data.materials.append(M['button'])
    return ob


def build_button_gap(M):
    # dark gap around the button in the panel cut-out
    prof = [(0.55, 0.012), (0.0, 0.012), (-1.0, 0.012)]
    ob = sweep("ButtonGap", rrect_path(BUTTON_W, BUTTON_H, BUTTON_R), prof)
    ob.data.materials.append(M['gap'])
    return ob


LED_R = 2.2   # lens radius of the unscaled model (bezel 5.9 mm across)
# Visible LED size (bezel) in logical px, as the editor draws them:
# red CLIP LED 11 px, green HARDWARE/DIAG LEDs 9 px. The model is scaled.
LED_FACE_PX = {'red': 11.0, 'green': 9.0}


def build_led(M, col):
    prof = [(2.95, 0.0), (2.95, 0.35)]
    prof += arc(2.6, 0.35, 0.35, 0, 90, 6)[1:]             # -> (2.6, 0.7)
    prof += [(2.35, 0.7), (2.25, 0.62), (2.2, 0.4)]
    bez = sweep(f"LEDBezel_{col}", circle_path(128), prof, cap_top=False)
    bez.data.materials.append(M['ledbezel'])
    # dome lens: spherical cap, base radius 2.2 at z 0.4, apex z 1.7
    h = 1.3
    rs = (LED_R ** 2 + h ** 2) / (2 * h)
    zc = 0.4 + h - rs
    lp = []
    for k in range(17):
        r = LED_R * (1 - k / 16) if k < 16 else 0.02
        lp.append((r, zc + math.sqrt(max(rs * rs - r * r, 0))))
    lens = sweep(f"LEDLens_{col}", circle_path(128), lp)
    lens.data.materials.append(M[f'lens_{col}_off'])
    lens.data.materials.append(M[f'lens_{col}_on'])
    sc = px(LED_FACE_PX[col]) / 5.9
    for ob in (bez, lens):
        ob.scale = (sc, sc, sc)
    return bez, lens


def build_display(M, name, w, h, inset, window_mat):
    """Bezel with a recessed window. w, h: outer size in mm."""
    r = 1.8
    zt = 1.4
    prof = [(0.0, 0.0), (0.0, zt - 0.45)]
    prof += arc(-0.45, zt - 0.45, 0.45, 0, 90, 7)[1:]     # -> (-0.45, zt)
    prof += [(-inset + 0.35, zt)]
    prof += arc(-inset + 0.35, zt - 0.3, 0.3, 90, 180, 5)[1:]  # -> (-inset+0.05, zt-0.3)
    prof += [(-inset, 0.45), (-inset - 0.1, 0.35)]
    bez = sweep(name + "Bezel", rrect_path(w, h, r), prof, cap_top=False)
    bez.data.materials.append(M['bezel'])
    # window floor (LCD or filter), slightly larger than the opening
    # inner rectangle of the opening, used for the window floor and glass
    iw, ih, ir = w - 2 * inset, h - 2 * inset, max(r - inset, 0.35)
    win = sweep(name + "Window", rrect_path(iw, ih, ir),
                [(0.2, 0.36), (0.0, 0.36), (-0.3, 0.36)])
    win.data.materials.append(window_mat)
    objs = [bez, win]
    if window_mat is M['lcd']:
        gl = sweep(name + "Glass", rrect_path(iw, ih, ir),
                   [(-0.02, 0.95), (-0.3, 0.95)])
        gl.data.materials.append(M['glass'])
        gl.visible_shadow = False
        objs.append(gl)
    return objs


# Display sizes (outer bezel), logical px -> mm
PRESET_DISP_PX = (488, 50)
LED_DISP_PX = (66, 46)
DISP_INSET_MM = 1.45


def px(v):
    return v / PX_PER_MM


LCD_HALF = (px(PRESET_DISP_PX[0]) / 2 - DISP_INSET_MM,
            px(PRESET_DISP_PX[1]) / 2 - DISP_INSET_MM)


# ---------------------------------------------------------------------------
# Jobs

def jobs_table():
    # name: frame size in logical px (w, h), panel colour, frame count
    return {
        'knob':              dict(size=(66, 66), panel='red', frames=KNOB_FRAMES),
        'knob-shadow':       dict(size=(96, 96), panel='red', frames=1),
        # exposure check only: the plain red panel, not a shadow catcher
        'calib':             dict(size=(40, 40), panel='red', frames=1),
        'button-up':         dict(size=(52, 46), panel='dark', frames=1),
        'button-down':       dict(size=(52, 46), panel='dark', frames=1),
        'led-red-off':       dict(size=(40, 40), panel='red', frames=1),
        'led-red-on':        dict(size=(40, 40), panel='red', frames=1),
        'led-green-off':     dict(size=(24, 24), panel='red', frames=1),
        'led-green-on':      dict(size=(24, 24), panel='red', frames=1),
        'display-preset':    dict(size=(504, 66), panel='dark', frames=1),
        'display-led':       dict(size=(82, 62), panel='dark', frames=1),
    }


def build_all():
    M = build_materials()
    S = {}
    S['cap'], S['cap_objs'] = build_knob(M)
    S['button_up'] = build_button(M, BUTTON_UP_Z, "ButtonUp")
    S['button_down'] = build_button(M, BUTTON_DOWN_Z, "ButtonDown")
    S['button_gap'] = build_button_gap(M)
    for col in ('red', 'green'):
        S[f'led_{col}'] = build_led(M, col)
    S['disp_preset'] = build_display(M, "PresetDisplay", px(PRESET_DISP_PX[0]),
                                     px(PRESET_DISP_PX[1]), DISP_INSET_MM, M['lcd'])
    S['disp_led'] = build_display(M, "LEDDisplay", px(LED_DISP_PX[0]),
                                  px(LED_DISP_PX[1]), DISP_INSET_MM, M['ledfilter'])
    S['panel_red'] = plane("PanelRed", 400, 400, 0.0, M['panel_red'])
    S['panel_dark'] = plane("PanelDark", 400, 400, 0.0, M['panel_dark'])
    for k in ('panel_red', 'panel_dark'):
        S[k].is_shadow_catcher = True
    S['M'] = M
    return S


def all_objects(S):
    out = []
    for k, v in S.items():
        if k == 'M':
            continue
        if isinstance(v, (list, tuple)):
            out += list(v)
        else:
            out.append(v)
    return list(dict.fromkeys(out))


def set_vis(ob, render=True, camera=True):
    ob.hide_render = not render
    ob.hide_viewport = not render
    ob.visible_camera = camera


def knob_angle(i, n):
    v = i / (n - 1) if n > 1 else 0.5
    return math.radians(KNOB_RANGE_DEG / 2 - KNOB_RANGE_DEG * v)


def prepare_job(S, name, spec):
    for ob in all_objects(S):
        set_vis(ob, render=False)
    for k in ('panel_red', 'panel_dark'):
        S[k].is_shadow_catcher = True
    panel = S['panel_red'] if spec['panel'] == 'red' else S['panel_dark']
    cap = S['cap']
    cap.rotation_euler = (0, 0, 0)
    if name == 'knob':
        for ob in S['cap_objs']:
            set_vis(ob)
        set_vis(panel, camera=False)
    elif name == 'knob-shadow':
        for ob in S['cap_objs']:
            set_vis(ob, camera=False)
        set_vis(panel)
    elif name.startswith('button'):
        set_vis(S['button_up' if name == 'button-up' else 'button_down'])
        set_vis(S['button_gap'])
        set_vis(panel)
    elif name.startswith('led'):
        col = 'red' if 'red' in name else 'green'
        bez, lens = S[f'led_{col}']
        set_vis(bez)
        set_vis(lens)
        on = name.endswith('-on')
        for poly in lens.data.polygons:
            poly.material_index = 1 if on else 0
        set_vis(panel)
    elif name == 'display-preset':
        for ob in S['disp_preset']:
            set_vis(ob)
        set_vis(panel)
    elif name == 'calib':
        set_vis(panel)
        panel.is_shadow_catcher = False
    elif name == 'display-led':
        for ob in S['disp_led']:
            set_vis(ob)
        set_vis(panel)
    sc = bpy.context.scene
    w, h = spec['size']
    sc.render.resolution_x = w * SCALE
    sc.render.resolution_y = h * SCALE
    cam = sc.camera
    cam.data.ortho_scale = max(w, h) / PX_PER_MM
    cam.location = (0, 0, 200.0)


def render_job(S, name, spec, outdir, frames_override=None, still_frame=-1):
    prepare_job(S, name, spec)
    sc = bpy.context.scene
    n = spec['frames']
    if n > 1 and frames_override:
        n = frames_override
    if n == 1 and still_frame >= 0:
        # one frame of the filmstrip as a still (tests and look development)
        S['cap'].rotation_euler = (0, 0, knob_angle(still_frame, KNOB_FRAMES))
    if n == 1:
        sc.render.filepath = os.path.join(outdir, f"{name}.png")
        bpy.ops.render.render(write_still=True)
        S['cap'].rotation_euler = (0, 0, 0)
        return
    d = os.path.join(outdir, name)
    os.makedirs(d, exist_ok=True)
    for i in range(n):
        S['cap'].rotation_euler = (0, 0, knob_angle(i, n))
        sc.render.filepath = os.path.join(d, f"{i:03d}.png")
        bpy.ops.render.render(write_still=True)
        print(f"[controls] {name} frame {i + 1}/{n}", flush=True)
    S['cap'].rotation_euler = (0, 0, 0)


def parse_args():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--jobs', default='all')
    ap.add_argument('--samples', type=int, default=128)
    ap.add_argument('--frames', type=int, default=0,
                    help='override knob frame count (tests only)')
    ap.add_argument('--still-frame', type=int, default=-1,
                    help='with --frames 1: render this frame (0..127) of the knob')
    ap.add_argument('--threads', type=int, default=3)
    ap.add_argument('--save-blend', default='')
    return ap.parse_args(argv)


def main():
    args = parse_args()
    reset()
    setup_render(args.samples, args.threads)
    setup_world()
    setup_light()
    setup_camera()
    S = build_all()
    table = jobs_table()
    names = [n for n in table if n != 'calib'] if args.jobs == 'all' \
        else args.jobs.split(',')
    if args.save_blend:
        # save a neutral state: knob row visible, everything else hidden
        prepare_job(S, 'knob', table['knob'])
        bpy.context.preferences.filepaths.save_version = 0   # no .blend1
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(args.save_blend),
                                    compress=True)
    os.makedirs(args.out, exist_ok=True)
    for n in names:
        print(f"[controls] rendering {n}", flush=True)
        render_job(S, n, table[n], args.out, args.frames or None, args.still_frame)


if __name__ == '__main__':
    main()
