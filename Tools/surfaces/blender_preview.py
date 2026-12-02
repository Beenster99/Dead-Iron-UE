"""Close-up previews of the surface library (Docs/Surfaces.md), rendered in Blender's Cycles: a pressed steel
door skin aged New to Wreck by Tools/surfaces/compose.py, the workshop's blast, prime and paint over the
wreck, and a board of every set. Two lightings close to the game's: the shed (warm dome pendants overhead,
cool daylight from the roller door) and outdoors (sun and sky).

These are the look check before Unreal: the final judgement is Unreal renders in the game's own lighting
(the B0c capture run on the PC), from the same textures and the same recipe (age.hlsl).

    pip install bpy==5.3.0                     (Blender as a Python module; CPU rendering, no GPU needed)
    python3 Tools/surfaces/blender_preview.py --out <folder> [--only wreck_shed_close,...] [--samples 64]
"""
import argparse
import math
import os
import sys
import tempfile
import time

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import compose  # noqa: E402
import field  # noqa: E402
import panel  # noqa: E402

import bpy  # noqa: E402

PPCM = 24            # composite texels per cm (0.4 mm): finer than a pixel in the close-ups
VPCM = 6             # mesh vertices per cm (1.7 mm): the dent, swage, rust crust and holes in the silhouette


def save_png(path, a, mode):
    Image.fromarray(np.round(np.clip(a, 0, 1) * 255).astype(np.uint8), mode).save(path)


def bake_panel(lib, cond, stage, tmp, key):
    """Compose the panel's maps at PPCM and write them for Blender; return the height field for the mesh."""
    X, Y, edge, cavity, low, dent, swage = panel.layout(PPCM)
    col, rough, metal, h, op = compose.age(lib, X, Y, edge, cavity, low, dent, cond, stage=stage)
    # Corners of the unfolded sheet are cut away (the flanges are folded separately).
    F = panel.F
    corner = ((X < F) | (X > panel.W + F)) & ((Y < F) | (Y > panel.H + F))
    op = np.where(corner, 0.0, op)
    # Fine relief as a normal map (OpenGL, Blender's), high-passed: the mesh carries the coarse shape.
    sig = PPCM / VPCM
    fine = h - field.blur_np(h, sig)
    px = 10.0 / PPCM
    gy, gx = np.gradient(fine, px)
    nx, ny, nz = -gx, gy, np.ones_like(fine)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    nrm = np.stack([nx / ln, ny / ln, nz / ln], -1) * 0.5 + 0.5
    paths = {}
    for name, a, mode in (("color", field.to_srgb(col), "RGB"), ("rough", rough, "L"), ("metal", metal, "L"),
                          ("normal", nrm, "RGB"), ("alpha", op, "L")):
        p = os.path.join(tmp, "%s_%s.png" % (key, name))
        save_png(p, a, mode)
        paths[name] = p
    return paths, h, op, (X, Y, dent, swage)


def panel_mesh(name, h, op):
    """The door skin as a mesh: face, flanges folded back 90 degrees, displaced by the composite's height
    (mm), the dent pressed in, the swage line raised. Vertices where the sheet has rusted through, or in
    the cut corners, are left out."""
    F, W, H = panel.F, panel.W, panel.H
    nu, nv = int((W + 2 * F) * VPCM) + 1, int((H + 2 * F) * VPCM) + 1
    us = np.linspace(0, W + 2 * F, nu)
    vs = np.linspace(0, H + 2 * F, nv)
    U, V = np.meshgrid(us, vs)
    # Sample height and opacity at the vertices.
    iy = np.clip((V * PPCM).astype(int), 0, h.shape[0] - 1)
    ix = np.clip((U * PPCM).astype(int), 0, h.shape[1] - 1)
    hm = field.blur_np(h, PPCM / VPCM * 0.5)[iy, ix] / 10.0           # cm
    keep = np.ones_like(U, dtype=bool)          # holes are cut by the material's alpha (crisp at texel size)
    dent = panel.dent_shape(U, V)                                   # cm: crumpled facets, creases, buckles
    yy = V - panel.SWAGE_Y
    inface = (U > F) & (U < W + F) & (V > F) & (V < H + F)
    sw = 0.4 * field.smoothstep(-0.6, 0.6, -yy) * inface
    off = hm + (dent + sw) * inface
    # Fold: (u, v) on the unfolded sheet -> 3D (x right, y toward the viewer, z up), cm.
    x = U - F - W / 2.0
    z = (H / 2.0 + F) - V
    y = np.zeros_like(U) + off
    left, right = U < F, U > W + F
    top, bot = V < F, V > H + F
    x = np.where(left, -W / 2.0 - off, np.where(right, W / 2.0 + off, x))
    y = np.where(left, -(F - U), np.where(right, -(U - (W + F)), y))
    z = np.where(top, H / 2.0 + off, np.where(bot, -H / 2.0 - off, z))
    y = np.where(top & ~(left | right), -(F - V), np.where(bot & ~(left | right), -(V - (H + F)), y))
    corner = (left | right) & (top | bot)
    keep &= ~corner
    verts = np.stack([x, -y, z], -1).reshape(-1, 3) / 100.0           # metres; the face looks along -Y
    idx = np.arange(nu * nv).reshape(nv, nu)
    q = np.stack([idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:], idx[:-1, 1:]], -1).reshape(-1, 4)
    k = keep.reshape(-1)
    q = q[k[q].all(1)]
    used = np.unique(q)
    remap = -np.ones(nu * nv, dtype=np.int64)
    remap[used] = np.arange(len(used))
    q = remap[q]
    verts = verts[used]
    uv = np.stack([U.reshape(-1)[used] / (W + 2 * F), 1.0 - V.reshape(-1)[used] / (H + 2 * F)], -1)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(verts))
    me.vertices.foreach_set("co", verts.astype(np.float32).reshape(-1))
    me.loops.add(q.size)
    me.loops.foreach_set("vertex_index", q.astype(np.int32).reshape(-1))
    me.polygons.add(len(q))
    me.polygons.foreach_set("loop_start", (np.arange(len(q)) * 4).astype(np.int32))
    me.polygons.foreach_set("loop_total", np.full(len(q), 4, np.int32))
    me.update()
    me.validate()
    lay = me.uv_layers.new(name="UVMap")
    lay.data.foreach_set("uv", uv[q.reshape(-1)].astype(np.float32).reshape(-1))
    me.polygons.foreach_set("use_smooth", np.ones(len(q), bool))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    sol = ob.modifiers.new("thickness", "SOLIDIFY")
    sol.thickness = 0.0009                                           # 0.9 mm sheet: the cut edges show
    sol.offset = -1
    return ob


def img_node(nt, path, colour):
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(path)
    n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    n.interpolation = "Cubic"
    return n


def panel_material(paths):
    m = bpy.data.materials.new("panel")
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]
    c = img_node(nt, paths["color"], True)
    r = img_node(nt, paths["rough"], False)
    mt = img_node(nt, paths["metal"], False)
    n = img_node(nt, paths["normal"], False)
    a = img_node(nt, paths["alpha"], False)
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(c.outputs["Color"], bs.inputs["Base Color"])
    nt.links.new(r.outputs["Color"], bs.inputs["Roughness"])
    nt.links.new(mt.outputs["Color"], bs.inputs["Metallic"])
    nt.links.new(n.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bs.inputs["Normal"])
    nt.links.new(a.outputs["Color"], bs.inputs["Alpha"])
    return m


def tiled_material(lib, name, tint=None, scale_m=0.25):
    """A library set straight onto a swatch: tiled at its own size over a tile scale_m across."""
    meta = lib.meta["sets"][name]
    root = lib.root
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    rep = scale_m * 100.0 / meta["tile_cm"]
    mp.inputs["Scale"].default_value = (rep, rep, 1)
    nt.links.new(tc.outputs["UV"], mp.inputs["Vector"])
    c = img_node(nt, os.path.join(root, meta["files"]["color"]), True)
    a = img_node(nt, os.path.join(root, meta["files"]["armh"]), False)
    n = img_node(nt, gl_normal(root, meta["files"]["normal"]), False)
    for t in (c, a, n):
        t.extension = "REPEAT"
        nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(a.outputs["Color"], sep.inputs["Color"])
    if tint is not None:
        mu = nt.nodes.new("ShaderNodeMix")
        mu.data_type = "RGBA"
        mu.blend_type = "MULTIPLY"
        mu.inputs[0].default_value = 1.0
        nt.links.new(c.outputs["Color"], mu.inputs[6])
        mu.inputs[7].default_value = (*[float(v) for v in tint], 1.0)
        nt.links.new(mu.outputs[2], bs.inputs["Base Color"])
    else:
        nt.links.new(c.outputs["Color"], bs.inputs["Base Color"])
    nt.links.new(sep.outputs["Green"], bs.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bs.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(n.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bs.inputs["Normal"])
    return m


_GL = {}


def gl_normal(root, fname):
    """The library's normals are DirectX (Unreal); Blender wants OpenGL: flip green."""
    if fname not in _GL:
        a = np.asarray(Image.open(os.path.join(root, fname))).copy()
        a[..., 1] = 255 - a[..., 1]
        p = os.path.join(tempfile.gettempdir(), "gl_" + fname)
        Image.fromarray(a).save(p)
        _GL[fname] = p
    return _GL[fname]


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def setup_render(samples, w, h):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    sc.cycles.max_bounces = 6
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.image_settings.file_format = "PNG"
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.film_transparent = False


def plain(name, colour, rough):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    return m


def add_plane(name, size, loc, rot, mat):
    bpy.ops.mesh.primitive_plane_add(size=size, location=loc, rotation=rot)
    ob = bpy.context.active_object
    ob.name = name
    ob.data.materials.append(mat)
    return ob


def lighting(kind):
    sc = bpy.context.scene
    world = bpy.data.worlds.new("w")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    if kind == "shed":
        # The shed: concrete floor, a block wall behind, dome pendants overhead (warm, 3000 K), the roller
        # door's daylight from the right (cool, soft), very little fill.
        bg.inputs["Color"].default_value = (0.03, 0.03, 0.034, 1)
        bg.inputs["Strength"].default_value = 1.0
        add_plane("floor", 12, (0, 0, -0.62), (0, 0, 0), plain("concrete", (0.16, 0.155, 0.145), 0.85))
        add_plane("wall", 12, (0, 2.2, 1.5), (math.radians(90), 0, 0), plain("block", (0.11, 0.105, 0.1), 0.9))
        for i, (x, z) in enumerate([(-0.9, 2.1), (1.1, 2.3)]):
            bpy.ops.object.light_add(type="SPOT", location=(x, -1.2, z))
            l = bpy.context.active_object
            l.data.energy = 110
            l.data.spot_size = math.radians(110)
            l.data.spot_blend = 0.6
            l.data.shadow_soft_size = 0.18
            l.data.color = (1.0, 0.78, 0.55)
            l.rotation_euler = (math.radians(35), 0, math.radians(-15 if x < 0 else 15))
        bpy.ops.object.light_add(type="AREA", location=(3.2, -2.0, 1.2))
        d = bpy.context.active_object
        d.data.shape = "RECTANGLE"
        d.data.size, d.data.size_y = 3.0, 2.5
        d.data.energy = 320
        d.data.color = (0.78, 0.86, 1.0)
        d.rotation_euler = (math.radians(90), 0, math.radians(56))
    else:
        tex = world.node_tree.nodes.new("ShaderNodeTexSky")
        try:
            tex.sky_type = "NISHITA"
        except Exception:
            pass
        tex.sun_elevation = math.radians(32)
        tex.sun_rotation = math.radians(215)
        world.node_tree.links.new(tex.outputs["Color"], bg.inputs["Color"])
        bg.inputs["Strength"].default_value = 0.25
        add_plane("ground", 40, (0, 0, -0.62), (0, 0, 0), plain("ground", (0.09, 0.085, 0.06), 0.95))
        bpy.ops.object.light_add(type="SUN", location=(0, 0, 5))
        s = bpy.context.active_object
        s.data.energy = 3.0
        s.data.angle = math.radians(1.2)
        s.data.color = (1.0, 0.95, 0.86)
        s.rotation_euler = (math.radians(58), 0, math.radians(-35))


def camera(loc, target, lens):
    bpy.ops.object.camera_add(location=loc)
    cam = bpy.context.active_object
    d = np.array(target) - np.array(loc)
    rx = math.atan2(math.hypot(d[0], d[1]), -d[2])
    rz = math.atan2(-d[0], d[1])
    cam.rotation_euler = (rx, 0, rz)
    cam.data.lens = lens
    cam.data.clip_start = 0.01
    bpy.context.scene.camera = cam
    return cam


def render(path):
    bpy.context.scene.render.filepath = path
    t = time.time()
    bpy.ops.render.render(write_still=True)
    print("rendered %s (%.0f s)" % (os.path.basename(path), time.time() - t), flush=True)


# Shots: name -> (condition, stage, lighting, camera position, target, lens mm, size)
WHOLE = ((0.35, -1.6, 0.18), (0.0, 0.0, -0.02), 50)
CLOSE = ((0.62, -0.42, -0.02), (0.3, 0.0, -0.2), 50)       # arm's length, raking light across the dent
DENTCAM = ((0.60, -0.34, 0.06), (0.22, 0.0, -0.11), 70)  # the dent, raking light along its crease
EDGE = ((-0.38, -0.30, -0.12), (-0.5, 0.0, -0.3), 45)      # the bottom corner where water lies


def shots():
    s = {}
    for cn in compose.CONDITIONS:
        s[cn + "_shed_whole"] = (cn, "aged", "shed", WHOLE, (1280, 860))
        s[cn + "_shed_close"] = (cn, "aged", "shed", CLOSE, (1280, 860))
        s[cn + "_outdoor_close"] = (cn, "aged", "outdoor", EDGE, (1280, 860))
        s[cn + "_dent_close"] = (cn, "aged", "shed", DENTCAM, (1280, 860))
    for st in ("blasted", "primed", "painted"):
        s["wreck_" + st + "_shed_close"] = ("wreck", st, "shed", CLOSE, (1280, 860))
    return s


def board(lib, out, samples):
    """Every set on a 25 cm tile, 4 x 4, in the shed's light."""
    clear()
    setup_render(samples, 1600, 1600)
    lighting("shed")
    names = list(lib.meta["sets"])
    tints = {"paint_gloss": compose.PAINT["post_red"], "paint_old": compose.PAINT["lochaber_green"],
             "primer": compose.PRIMER["red_oxide"], "canvas_weave": np.array([0.32, 0.30, 0.2])}
    for i, n in enumerate(names):
        x = (i % 4 - 1.5) * 0.27
        z = (1.5 - i // 4) * 0.27 - 0.05
        bpy.ops.mesh.primitive_plane_add(size=0.25, location=(x, 0.0, z), rotation=(math.radians(90), 0, 0))
        ob = bpy.context.active_object
        ob.data.materials.append(tiled_material(lib, n, tints.get(n)))
    camera((0.0, -1.55, -0.02), (0.0, 0.0, -0.05), 50)
    render(os.path.join(out, "library_board.png"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", default="")
    ap.add_argument("--samples", type=int, default=64)
    ap.add_argument("--board", action="store_true", help="also the board of every set")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    lib = compose.Library()
    only = set(x for x in a.only.split(",") if x)
    tmp = tempfile.mkdtemp(prefix="surf_")
    baked = {}
    for name, (cn, stage, light, cam, size) in shots().items():
        if only and name not in only:
            continue
        key = cn + "_" + stage
        if key not in baked:
            baked[key] = bake_panel(lib, compose.CONDITIONS[cn], stage, tmp, key)
        paths, h, op, _ = baked[key]
        clear()
        setup_render(a.samples, *size)
        lighting(light)
        ob = panel_mesh("panel", h, op)
        ob.data.materials.append(panel_material(paths))
        camera(*cam)
        render(os.path.join(a.out, name + ".png"))
    if a.board or "library_board" in only:
        board(lib, a.out, a.samples)


if __name__ == "__main__":
    main()
