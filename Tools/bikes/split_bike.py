"""Splits a Torque Shed Bike Models V2 bike (torque-shed-ue Data/BikesV2/<model>.glb and .json) into the pieces
Dead Iron draws and moves (Docs/Bikes.md), with each surface's look as a Dead Iron bare-surface tag.

    .bpy/bin/python Tools/bikes/split_bike.py <torque-shed-ue>/Data/BikesV2/corvano_mx.glb corvano_mx

    .bpy/bin/python Tools/bikes/split_bike.py <glb> <id> --out <dir>        (M4: the person's bought bikes, split from
                                                                             Torque Shed's exports on their PC into
                                                                             Data/Bikes/Bought/<id>, never in git)
    ... --shock Tools/bikes/bought/<id>/shock.json                         (M4: a bought bike whose shock the export
                                                                             fused into other surfaces: carve_shock)

Writes Data/Bikes/<id>/parts/<group>.glb and Data/Bikes/<id>/model.json (or <dir>/...):
  groups   body (the frame and all that is fixed to it), steer (bars, top of the fork), front_hub (fork lowers,
           calliper, mudguard: slide up the legs), front_wheel, swingarm (with chain and calliper), rear_wheel,
           shock_top, shock_bottom, shock_spring, side_stand. Each group's glb has its origin at its pivot
           (model.json "pivots"), in the model's frame: x forward from the rear axle, z up from the ground, y left
           (glTF's own axes after Blender: Unreal takes it as X forward, Y right, Z up, so y is mirrored back).
  slots    "<tag>__<surface>": tag is the bare kind's tag that Tools/ue_build_vehicle_materials.py draws
           (raw_steel, black_metal, chrome, alu_plate, rubber, bakelite, glass, lamp_lens, lamp_amber), the
           surface's colour, metallic and roughness as Torque Shed's model has them.
Needs Blender's Python (pip install bpy). Nothing here reads the bought bikes: they never come into the repo.
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

FINISH_TAG = {
    "cat_brushed_steel": "raw_steel", "cat_rubber": "rubber", "grip": "rubber", "cat_plastic": "bakelite",
    "leather": "bakelite", "cat_anodised": "alu_plate", "cat_cast_alloy": "alu_plate", "paint_silver": "alu_plate",
    "cat_titanium": "alu_plate", "cat_black_metal": "black_metal", "cat_powder": "black_metal", "chrome": "chrome",
    "cat_polished_alloy": "chrome", "lens_clear": "lamp_lens", "lens_amber": "lamp_amber", "v2glass": "glass",
}
GROUPS = ["body", "steer", "front_hub", "front_wheel", "swingarm", "rear_wheel", "shock_top", "shock_bottom",
          "shock_spring", "side_stand"]


TYRE_SECTIONS = {"sport": 10, "touring": 12, "sipes": 12, "cruiser": 16, "trail": 14, "blocks": 24}   # BikeParts.cpp TyreSectionsFor
TYRE_BULGE = 0.434


def tread_section(path):
    """Torque Shed's tread section (Tools/make_tyre_treads.py: glTF x across -1..1, y bead 0 to crown 1, z 0..1 along
    one section of the way round), its lod0: vertices and triangles."""
    import struct
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    blob = b[off + 8:off + 8 + struct.unpack("<I", b[off:off + 4])[0]]
    node = next(nd for nd in j["nodes"] if nd.get("name") == "lod0")
    prim = j["meshes"][node["mesh"]]["primitives"][0]

    def read(acc_i, comps, fmt):
        a = j["accessors"][acc_i]
        v = j["bufferViews"][a["bufferView"]]
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        size = struct.calcsize(fmt)
        stride = v.get("byteStride", size * comps)
        return [struct.unpack_from("<" + fmt * comps, blob, start + i * stride) for i in range(a["count"])]

    verts = read(prim["attributes"]["POSITION"], 3, "f")
    ia = j["accessors"][prim["indices"]]
    fmt = {5121: "B", 5123: "H", 5125: "I"}[ia["componentType"]]
    flat = [t[0] for t in read(prim["indices"], 1, fmt)]
    return verts, [tuple(flat[i:i + 3]) for i in range(0, len(flat), 3)]


def tyre_object(name, section, sections, rim_r, radius, width, rim_w):
    """The tyre round its axle (the wheel's origin), in the model's frame (x forward, y left, z up): Torque Shed's
    tread section bent round the hoop from just inside the rim to the crown, as Fit/BikeParts.cpp Wheels() does."""
    verts, tris = section
    half = width * 0.5
    bead = min(rim_w * 0.5 - 0.004, half * 0.9)
    base = rim_r - 0.006
    span = max(radius - rim_r, 0.02) + 0.006
    step = 2.0 * math.pi / sections
    out_v, out_f = [], []
    for k in range(sections):
        first = len(out_v)
        for (vx, vy, vz) in verts:
            a = (k + vz) * step
            r = base + vy * span
            x = vx * half
            if vy < TYRE_BULGE and abs(vx) >= 0.9:
                t = min(max((abs(vx) - 0.9) / 0.1, 0.0), 1.0)
                x = (-1.0 if vx < 0 else 1.0) * (bead + (half - bead) * t)
            # (Torque's Godot frame x right, y up, z back, as Blender's x forward, y left, z up.)
            out_v.append((-math.sin(a) * r, -x, math.cos(a) * r))
        out_f.extend((first + i, first + j2, first + k2) for (i, j2, k2) in tris)
    me = bpy.data.meshes.new(name)
    me.from_pydata(out_v, [], out_f)
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    # (The sections meet edge to edge: welded, so the tyre shades as one.)
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0002)
    bm.to_mesh(me)
    bm.free()
    for poly in me.polygons:
        poly.use_smooth = True
    return ob


def group_of(surface):
    if surface["slot"] == "side_stand":
        return "side_stand"
    return surface["node"] or "body"


def finish_tag(s, name):
    """A surface's Dead Iron tag: its finish's, or (M4: a bought model's own finishes, painted bodywork and the like)
    by how it looks: shiny metal chrome, metal the plate's, anything else the bakelite's (the rubber's material in the
    glb's own colour and roughness: paint, plastic)."""
    tag = FINISH_TAG.get(s.get("ue", ""))
    if tag:
        return tag
    metal, rough = float(s.get("metallic", 0.0)), float(s.get("roughness", 0.5))
    tag = ("chrome" if rough < 0.25 else "alu_plate") if metal > 0.5 else "bakelite"
    print("finish %s (%s): no tag of its own, drawn as %s" % (s.get("ue", "?"), name, tag))
    return tag


def carve_shock(src, spec, slot_group):
    """(M4) A bought bike whose rear shock Torque Shed's export fused into other surfaces (the Kawasakis'): its
    faces carved out into shock_top (body and top eye), shock_bottom (rod, lower seat, bottom eye) and
    shock_spring, by Tools/bikes/bought/<id>/shock.json (our own measurements of the model).

    A piece is taken whole or not at all: each island (faces joined at a shared point) of a named surface that lies
    wholly inside the capsule (radius_mm round the axis from the top mount to the bottom one, and inside that
    surface's span along it, mm from the top mount), so no bracket or linkage plate is torn. The taken faces are cut
    across the axis at split_mm: below it they go with the bottom eye (the rod slides up into the body as the
    swingarm rises). The spring: an island of a named spring surface, or one whose every corner lies between the
    spring's inner and outer radius (a coil round a body of its own surface), cut in half across the axis: its upper
    half is shock_spring, its lower half goes with the bottom eye. Each taken face keeps its look: its slot is copied
    for the group it now moves with."""
    top = Vector(spec["top_mm"]) / 1000.0
    bottom = Vector(spec["bottom_mm"]) / 1000.0
    axis = bottom - top
    axis.normalize()
    radius = spec["radius_mm"] / 1000.0
    spans = {k: (v[0] / 1000.0, v[1] / 1000.0) for k, v in spec["surfaces"].items()}
    spring = spec.get("spring", {})
    spring_surfaces = set(spring.get("surfaces", []))
    inner, outer = spring.get("inner_mm", -1.0) / 1000.0, spring.get("outer_mm", -1.0) / 1000.0
    split = spec["split_mm"] / 1000.0
    names = {i: m.name.split("__", 1)[-1] for i, m in enumerate(src.data.materials)}

    def along(co):
        d = co - top
        t = d.dot(axis)
        return t, (d - axis * t).length

    bm = bmesh.new()
    bm.from_mesh(src.data)
    bm.faces.ensure_lookup_table()
    # Islands, joined where faces share a point (the import splits points at hard edges: matched by place, 0.05 mm).
    parent = list(range(len(bm.faces)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    first = {}
    for f in bm.faces:
        if names[f.material_index] not in spans:
            continue
        for v in f.verts:
            k = (round(v.co.x * 20000), round(v.co.y * 20000), round(v.co.z * 20000), f.material_index)
            j = first.setdefault(k, f.index)
            a, b = root(j), root(f.index)
            if a != b:
                parent[a] = b
    inside, coil = {}, {}
    for f in bm.faces:
        if names[f.material_index] not in spans:
            continue
        lo, hi = spans[names[f.material_index]]
        corners = [along(v.co) for v in f.verts]
        r = root(f.index)
        inside[r] = inside.get(r, True) and all(rr <= radius and lo <= t <= hi for t, rr in corners)
        coil[r] = coil.get(r, True) and (names[f.material_index] in spring_surfaces or
                                         (inner >= 0 and all(inner <= rr <= outer for _, rr in corners)))
    # (1 a piece of the shock, 2 of its spring.)
    layer = bm.faces.layers.int.new("shock")
    taken = 0
    for f in bm.faces:
        if names[f.material_index] in spans and inside[root(f.index)]:
            f[layer] = 2 if coil[root(f.index)] else 1
            taken += 1
    if not taken:
        raise SystemExit("shock.json: no piece of %s lies wholly inside the capsule" % sorted(spans))
    # The game turns the spring with the body and does not squash it (DIBike.cpp): left whole, its coils would hang
    # below the bottom eye as the shock shortens. So its lower half rides with the bottom eye and its upper half with
    # the body, each half on its own seat; the halves overlap in the middle as the shock closes.
    ts = [along(v.co)[0] for f in bm.faces if f[layer] == 2 for v in f.verts]
    coil_mid = (min(ts) + max(ts)) * 0.5 if ts else None

    def cut_at(t, which):
        faces = [f for f in bm.faces if f[layer] in which]
        edges = list({e for f in faces for e in f.edges})
        verts = list({v for f in faces for v in f.verts})
        bmesh.ops.bisect_plane(bm, geom=faces + edges + verts, plane_co=top + axis * t, plane_no=axis)
    # Cut across the axis at the split (a long face of the body would otherwise go whole to one end), the spring at
    # its middle.
    cut_at(split, (1,))
    if coil_mid is not None:
        cut_at(coil_mid, (2,))
    copies = {}
    counts = {"shock_top": 0, "shock_bottom": 0, "shock_spring": 0}
    for f in bm.faces:
        if not f[layer]:
            continue
        t = along(f.calc_center_median())[0]
        if f[layer] == 2:
            g = "shock_spring" if t <= coil_mid else "shock_bottom"
        elif t > split:
            g = "shock_bottom"
        else:
            g = "shock_top"
        key = (f.material_index, g)
        if key not in copies:
            src.data.materials.append(src.data.materials[f.material_index])
            copies[key] = len(src.data.materials) - 1
            slot_group[copies[key]] = g
        f.material_index = copies[key]
        counts[g] += 1
    bm.faces.layers.int.remove(layer)
    bm.to_mesh(src.data)
    bm.free()
    src.data.update()
    print("shock carved from %s: %s faces (top %d, bottom %d, spring %d)" % (
        ", ".join(sorted(spans)), taken, counts["shock_top"], counts["shock_bottom"], counts["shock_spring"]))


def main(argv):
    out = None
    shock = None
    if "--shock" in argv:
        # (M4) Tools/bikes/bought/<id>/shock.json: where the model's own shock is (carve_shock).
        i = argv.index("--shock")
        shock = json.load(open(argv[i + 1]))
        argv = argv[:i] + argv[i + 2:]
    if "--out" in argv:
        i = argv.index("--out")
        out = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    treads = None
    if "--treads" in argv:
        # (M4) The bought bikes' exports sit away from torque-shed-ue: its Data/Parts/Redrawn/tyre named here.
        i = argv.index("--treads")
        treads = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    glb, bike_id = argv[0], argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = out or os.path.join(here, "..", "..", "Data", "Bikes", bike_id)
    parts_dir = os.path.join(out_dir, "parts")
    os.makedirs(parts_dir, exist_ok=True)
    info = json.load(open(os.path.splitext(glb)[0] + ".json"))
    surfaces = info["surfaces"]
    pts = info["points_mm"]
    if shock:
        # (M4) The model's own shock, measured (shock.json): its mounts are the points the game swings it on.
        pts["shock_top"], pts["shock_bottom"] = list(shock["top_mm"]), list(shock["bottom_mm"])
    # (M4) Torque Shed's split of a bought bike names its shock only when it found one apart (the Kawasakis' sits in
    # the frame's surfaces, so it does not move): stand-ins, the bottom a third of the way back along the swingarm,
    # the top 25 cm above its pivot, so the game has the points; no group hangs on them (unless --shock measured it).
    if "shock_top" not in pts or "shock_bottom" not in pts:
        sp, ra = pts["swing_pivot"], pts["rear_axle"]
        pts["shock_bottom"] = [sp[0] + (ra[0] - sp[0]) / 3.0, 0.0, sp[2] + (ra[2] - sp[2]) / 3.0]
        pts["shock_top"] = [sp[0] - 30.0, 0.0, sp[2] + 250.0]
        print("no shock in the model's points: stand-in top %s, bottom %s mm" % (pts["shock_top"], pts["shock_bottom"]))

    def at(key):
        p = pts[key]
        return Vector((p[0] / 1000.0, p[1] / 1000.0, p[2] / 1000.0))   # model frame: Torque Shed's points have +y on the left, as Blender does

    pivots = {
        "body": Vector((0, 0, 0)), "steer": at("steer_bottom"), "front_hub": at("front_axle"),
        "front_wheel": at("front_axle"), "swingarm": at("swing_pivot"), "rear_wheel": at("rear_axle"),
        "shock_top": at("shock_top"), "shock_bottom": at("shock_bottom"), "shock_spring": at("shock_top"),
        "side_stand": Vector([x / 1000.0 for x in pts["stand"]["pivot"]]),
    }

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=glb)
    src = [o for o in bpy.data.objects if o.type == "MESH"]
    assert len(src) == 1, "one mesh expected"
    src = src[0]
    lo = Vector([min(v.co[i] for v in src.data.vertices) for i in range(3)])
    hi = Vector([max(v.co[i] for v in src.data.vertices) for i in range(3)])
    print("bike bounds", tuple(round(x, 3) for x in lo), tuple(round(x, 3) for x in hi))

    # Each slot's group, its new name and its look.
    slot_group, slot_name = {}, {}
    for i, m in enumerate(src.data.materials):
        s = surfaces.get(m.name)
        if not s:
            raise SystemExit("surface %s not in the model's json" % m.name)
        tag = finish_tag(s, m.name)
        slot_group[i] = group_of(s)
        slot_name[i] = "%s__%s" % (tag, m.name)
        m.name = slot_name[i]
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        c = s.get("color", [0.5, 0.5, 0.5])
        alpha = 0.35 if tag == "glass" else 1.0
        bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], alpha)
        bsdf.inputs["Metallic"].default_value = float(s.get("metallic", 0.0))
        bsdf.inputs["Roughness"].default_value = float(s.get("roughness", 0.5))
        if tag == "glass":
            bsdf.inputs["Alpha"].default_value = alpha
    if shock:
        carve_shock(src, shock, slot_group)

    model = {"id": bike_id, "source": "torque-shed-ue Data/BikesV2/%s (%s)" % (os.path.basename(glb), info.get("name", "")),
             "frame": "x forward from the rear axle, y left, z up from the ground, m (Unreal: X forward, Y right, Z up)",
             "points": {k: [round(x, 4) for x in at(k)] for k in ("front_axle", "rear_axle", "steer_top", "steer_bottom",
                        "fork_top", "swing_pivot", "hip", "peg", "grip", "shock_top", "shock_bottom", "tank_cap")},
             "forkDir": pts["fork_dir"],
             "stand": {"pivot": [round(x, 4) for x in pivots["side_stand"]],
                       "axis": pts["stand"]["axis"],
                       "angleDownDeg": pts["stand"]["angle_down_deg"]},
             "pivots": {g: [round(x, 4) for x in pivots[g]] for g in GROUPS},
             "groups": [], "triangles": 0}
    for g in GROUPS:
        bpy.ops.object.select_all(action="DESELECT")
        dup = src.copy()
        dup.data = src.data.copy()
        bpy.context.collection.objects.link(dup)
        bm = bmesh.new()
        bm.from_mesh(dup.data)
        kill = [f for f in bm.faces if slot_group.get(f.material_index) != g]
        bmesh.ops.delete(bm, geom=kill, context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
        p = pivots[g]
        for v in bm.verts:
            v.co -= p
        tris = sum(len(f.verts) - 2 for f in bm.faces)
        bm.to_mesh(dup.data)
        bm.free()
        # Only the slots this group uses.
        used = sorted({poly.material_index for poly in dup.data.polygons})
        keep = [dup.data.materials[i] for i in used]
        remap = {old: new for new, old in enumerate(used)}
        index = [remap[poly.material_index] for poly in dup.data.polygons]
        # (Each face's slot set AFTER the slots are put back: clearing a mesh's materials puts every face on slot 0,
        # and 0.20.1's bikes wore one material each, their tyres the rims' black plastic.)
        dup.data.materials.clear()
        for m in keep:
            dup.data.materials.append(m)
        dup.data.polygons.foreach_set("material_index", index)
        dup.data.update()
        dup.name = "%s_%s" % (bike_id, g)
        # (M4) A bought model's wheels have their own tyres: none is bent round them. Told by its reach: a rim alone
        # stops well inside the stats' radius.
        model_tyre = False
        if g in ("front_wheel", "rear_wheel") and dup.data.vertices:
            reach = max(math.hypot(v.co.x, v.co.z) for v in dup.data.vertices)
            want = pts["stats"]["front_radius" if g == "front_wheel" else "rear_radius"] / 1000.0
            model_tyre = reach > 0.95 * want
            if model_tyre:
                print("%-13s the model's own tyre (reaches %.3f of %.3f m)" % (g, reach, want))
        if g in ("front_wheel", "rear_wheel") and not model_tyre:
            # Its tyre (Torque Shed's model has rims only: the game bends a tread round each one). A motocross
            # knobbly: the stats' radius, rim and width, the stats' tread (0.20.1 showed bare rims floating
            # 6 cm off the ground, the person: "with no tyres").
            front = g == "front_wheel"
            st = pts["stats"]
            tread = st.get("tread_front" if front else "tread_rear", "knobs")
            path = os.path.join(treads or os.path.join(os.path.dirname(os.path.abspath(glb)), "..", "Parts", "Redrawn", "tyre"),
                                tread + ".glb")
            if not os.path.exists(path):
                raise SystemExit("no tread %s (%s): the tyres come from torque-shed-ue Data/Parts/Redrawn/tyre" % (tread, path))
            rim_w = 2.0 * max(abs(v.co.y) for poly in dup.data.polygons if poly.material_index == 0
                              for v in (dup.data.vertices[i] for i in poly.vertices))
            ty = tyre_object(dup.name + "_tyre", tread_section(path), TYRE_SECTIONS.get(tread, 32),
                             st["front_rim" if front else "rear_rim"] / 1000.0, st["front_radius" if front else "rear_radius"] / 1000.0,
                             st["front_width" if front else "rear_width"] / 1000.0, rim_w)
            mat = bpy.data.materials.new("rubber__tyre_%s" % ("front" if front else "rear"))
            mat.use_nodes = True
            bsdf = mat.node_tree.nodes.get("Principled BSDF")
            bsdf.inputs["Base Color"].default_value = (0.035, 0.034, 0.033, 1.0)
            bsdf.inputs["Metallic"].default_value = 0.0
            bsdf.inputs["Roughness"].default_value = 0.88
            dup.data.materials.append(mat)
            slot = len(dup.data.materials) - 1
            ty.data.materials.append(mat)
            for poly in ty.data.polygons:
                poly.material_index = 0
            ttris = len(ty.data.polygons)
            bpy.ops.object.select_all(action="DESELECT")
            ty.select_set(True)
            dup.select_set(True)
            bpy.context.view_layer.objects.active = dup
            bpy.ops.object.join()
            keep.append(mat)
            tris += ttris
            print("%-13s tyre: %s, %d sections, %d triangles, rim %.3f m wide (slot %d)" % (g, tread, TYRE_SECTIONS.get(tread, 32), ttris, rim_w, slot))
        if tris == 0:
            bpy.data.objects.remove(dup)
            continue
        dup.select_set(True)
        bpy.context.view_layer.objects.active = dup
        path = os.path.join(parts_dir, g + ".glb")
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=False,
                                  export_yup=True, export_normals=True, export_texcoords=False, export_materials="EXPORT")
        model["groups"].append({"id": g, "file": "parts/%s.glb" % g, "triangles": tris,
                                "slots": [m.name for m in keep]})
        model["triangles"] += tris
        bpy.data.objects.remove(dup)
        print("%-13s %7d triangles, %d slots" % (g, tris, len(keep)))
    with open(os.path.join(out_dir, "model.json"), "w") as f:
        json.dump(model, f, indent=1)
    print("DONE %s: %d groups, %d triangles" % (bike_id, len(model["groups"]), model["triangles"]))


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
