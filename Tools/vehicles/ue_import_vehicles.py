"""Dead Iron's vehicles in Unreal: imports every part mesh in Data/Vehicles (the Blender rebuilds,
Tools/vehicles/rebuild, Docs/VehicleRebuild.md) as a static mesh. Run in the editor on the PC:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/vehicles/ue_import_vehicles.py"
    ... -ExecutePythonScript="<full path>/Tools/vehicles/ue_import_vehicles.py all"
    ... -ExecutePythonScript="<full path>/Tools/vehicles/ue_import_vehicles.py ranger scout"

Give both paths in full: the editor resolves relative ones against its own folder, not the project's.
With no words, only parts not yet in the project; 'all' re-imports everything; kinds re-import those.
(The old export's look and its 'rebuild' mode are gone: the rebuilds are the only trucks. A project that
still has /Game/VehiclesRebuild from before can delete that folder; run this once with 'all'.)
The look-at <kind>_assembled.glb is not imported: Interchange splits it into a mesh per node, and the
game doesn't use it (open it in any glTF viewer instead).

Each part lands at /Game/Vehicles/<Kind>/SM_<Kind>_<part> (UE 5.8's Interchange puts it in a
<Kind>/<file>/StaticMeshes/ folder of its own; import_mesh moves it to that path), with:
  * Nanite on for every part with no see-through surface (Docs/VehicleRebuild.md "Import and look":
    the rebuilt trucks are 0.2 to 1 million triangles); parts carrying glass or lens slots stay off
    Nanite, drawn see-through. The fallback mesh keeps every triangle (100%), because fine paint reads
    the part's LOD 0 on the CPU in UV 3 (Workshop/DIWorkPaint.cpp ReadMesh). Meshes already imported
    are switched too, so a plain rerun brings an old project up to date.
  * Its material slots as exported, named by surface tag (paint, paint_frame, paint_engine,
    paint_trim, raw_steel, rubber, glass, ...: Data/Vehicles/index.json 'surfaces'). If the paint
    system's materials exist (/Game/Vehicles/Materials/MI_Vehicle_<tag>), each slot gets its own;
    otherwise the slot keeps the material the importer made from the glTF (flat colour, metal, rough).
    The paint system drives the "paint*" slots per part (Color, Rust, Grime...; finish 'paint' in the
    index) and leaves the rest alone, as torque-shed-ue's bikes do.
  * Sockets from vehicle.json: Grip (where a hand takes it), Bolt_0.. (its fixings), Eye (a crane's
    lifting eye), Hinge (on hinged parts, at the pivot, its X along the hinge line).
  * A simple collision: a box for a small part (<12 kg or a panel), else a 26-sided hull.

The frames: a part's pivot is its origin (hinge, wheel hub or grip). vehicle.json's pivotUE is where
that pivot sits on the vehicle in Unreal's own frame (cm, x forward, y right, z up) with the meshes
turned yaw -90: Unreal's glTF importer lays glTF's (x, y, z) on its (x, z, y), so the vehicle (which
faces glTF +z) faces Unreal +Y as imported. check_frame() measures that on the Ranger's bumper and
says if this importer does it differently.
"""
import json
import os
import sys

import unreal

# project_dir() is relative to the engine's binaries folder: make it whole first.
ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DATA = os.path.join(ROOT, "Data", "Vehicles")
DEST = "/Game/Vehicles"
MATS = DEST + "/Materials"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("[DeadIron] vehicles: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] vehicles: " + msg)


def title(s):
    return s[:1].upper() + s[1:]


def mesh_path(kind, part):
    return "%s/%s/SM_%s_%s" % (DEST, title(kind), title(kind), part)


def import_mesh(src, kind, name):
    dest = "%s/%s" % (DEST, title(kind))
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])
    path = dest + "/" + name
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        # Interchange (UE 5.8) makes a folder of assets for a glb, <dest>/<file>/StaticMeshes/...:
        # the mesh is the one static mesh in it (else, the one named after the part).
        stem = os.path.splitext(os.path.basename(src))[0]
        found = [a for a in (unreal.load_asset(p) for p in eal.list_assets(dest + "/" + stem, recursive=True, include_folder=False))
                 if isinstance(a, unreal.StaticMesh)]
        if len(found) != 1:
            found = [a for a in found if a.get_name().endswith(name.split("_", 2)[-1])]
        if len(found) == 1:
            mesh = found[0]
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("no static mesh from " + src)
    at = mesh.get_path_name().split(".")[0]
    if at != path:
        # Move it where the game loads it from (DITruck loads /Game/Vehicles/<Kind>/SM_<Kind>_<part>).
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        if eal.rename_asset(at, path):
            mesh = unreal.load_asset(path)
        else:
            warn("couldn't move %s to %s" % (at, path))
    return mesh


SEE_THROUGH = {"glass", "lens", "lens_red", "lens_amber"}


def see_through(part):
    """True if any of the part's surfaces is drawn see-through (glass, lamp lenses): those parts stay off Nanite."""
    surfaces = json.load(open(os.path.join(DATA, "index.json"))).get("surfaces", {})
    tags = [x["tag"] if isinstance(x, dict) else x for x in part.get("surfaces", [])]
    finishes = {surfaces.get(t, {}).get("finish", t) for t in tags}
    return bool(finishes & SEE_THROUGH)


def set_nanite(mesh, part):
    """Nanite on for opaque parts, off for see-through ones; the fallback keeps every triangle. Returns
    True if the mesh changed (so the caller saves it)."""
    want = not see_through(part)
    try:
        ns = mesh.get_editor_property("nanite_settings")
        changed = ns.get_editor_property("enabled") != want
        ns.set_editor_property("enabled", want)
        if want:
            try:
                if abs(ns.get_editor_property("fallback_percent_triangles") - 1.0) > 1e-6:
                    changed = True
                ns.set_editor_property("fallback_percent_triangles", 1.0)
                target = getattr(unreal.NaniteFallbackTarget, "PERCENT_TRIANGLES", None)
                if target is not None and ns.get_editor_property("fallback_target") != target:
                    ns.set_editor_property("fallback_target", target)
                    changed = True
            except Exception as e:
                warn("%s: couldn't keep the full fallback mesh (%s); fine paint may read fewer triangles" % (mesh.get_name(), e))
        if changed:
            sme.set_nanite_settings(mesh, ns, True)
        return changed
    except Exception as e:
        warn("%s: couldn't set Nanite %s (%s)" % (mesh.get_name(), "on" if want else "off", e))
        return False


def rust_uvs(mesh):
    """Where rust starts (Docs/Condition.md) rides in UV channels 1 and 2 (the exporter's TEXCOORD_1 and
    TEXCOORD_2): kept at full precision (a 16-bit UV can't hold a box's centimetres far from 0), and the
    lightmap's UVs, if made, go after them, never over them."""
    try:
        bs = sme.get_lod_build_settings(mesh, 0)
        bs.set_editor_property("use_full_precision_u_vs", True)
        if bs.get_editor_property("generate_lightmap_u_vs"):
            bs.set_editor_property("src_lightmap_index", 0)
            bs.set_editor_property("dst_lightmap_index", max(3, bs.get_editor_property("dst_lightmap_index")))
        sme.set_lod_build_settings(mesh, 0, bs)
    except Exception as e:
        warn("%s: couldn't set full-precision UVs (%s)" % (mesh.get_name(), e))


def fine_uvs(mesh):
    """The fine work mask (Source/DeadIron/Workshop/DIWorkPaint, Docs/Workshop.md: blasting and painting
    about a millimetre at a time) is painted into a texture laid over the part by an unwrap with no
    overlaps: the lightmap UVs Unreal makes, in UV channel 3 (after the rust boxes' 1 and 2), packed at a
    fine resolution so its charts lie close. The game reads them back on the CPU to lay the part flat,
    so the mesh keeps a CPU copy."""
    try:
        bs = sme.get_lod_build_settings(mesh, 0)
        bs.set_editor_property("generate_lightmap_u_vs", True)
        bs.set_editor_property("src_lightmap_index", 0)
        bs.set_editor_property("dst_lightmap_index", 3)
        bs.set_editor_property("min_lightmap_resolution", 512)
        sme.set_lod_build_settings(mesh, 0, bs)
    except Exception as e:
        warn("%s: couldn't make the fine mask's UVs (%s)" % (mesh.get_name(), e))
    try:
        mesh.set_editor_property("allow_cpu_access", True)
    except Exception as e:
        warn("%s: couldn't keep a CPU copy (%s)" % (mesh.get_name(), e))


def wear_of(folder, part):
    """The part's baked wear map (Tools/vehicles/wear/bake_wear.py: Data/Vehicles/<kind>/wear/<file>.png) and
    the hash its bake recorded for the glb, or (None, None) when it has none."""
    stem = os.path.splitext(os.path.basename(part["file"]))[0]
    png = os.path.join(folder, "wear", stem + ".png")
    man = os.path.join(folder, "wear", "wear.json")
    if not os.path.exists(png) or not os.path.exists(man):
        return None, None
    info = json.load(open(man))["parts"].get(stem)
    return (png, info["glb"]) if info else (None, None)


def wear_uvs(mesh):
    """A part with a baked wear map brings its own unwrap in UV 3 (the bake's, the one its map is laid on), so
    Unreal mustn't make one over it; the fine work mask (DIWorkPaint) reads the same UV 3 off its CPU copy."""
    try:
        bs = sme.get_lod_build_settings(mesh, 0)
        bs.set_editor_property("generate_lightmap_u_vs", False)
        sme.set_lod_build_settings(mesh, 0, bs)
        mesh.set_editor_property("allow_cpu_access", True)
    except Exception as e:
        warn("%s: couldn't keep its own UV 3 (%s)" % (mesh.get_name(), e))


def import_wear(kind, part_id, png):
    """/Game/Vehicles/<Kind>/Wear/T_<Kind>_<part>_Wear: linear (R convex edge, G cavity), no sRGB, BC7.
    DIWorkshopLook gives it to the part's surface material by that path."""
    dest = "%s/%s/Wear" % (DEST, title(kind))
    name = "T_%s_%s_Wear" % (title(kind), part_id)
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", png)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    tex = unreal.load_asset(dest + "/" + name)
    if not tex:
        warn("%s: wear map didn't import" % name)
        return
    try:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    except Exception as e:
        warn("%s: %s" % (name, e))
    eal.save_loaded_asset(tex)


WEAR_TAG = "DIWearBake"


def has_fine_uvs(mesh):
    try:
        return sme.get_num_uv_channels(mesh, 0) >= 4 and mesh.get_editor_property("allow_cpu_access")
    except Exception:
        return True


def has_rust_uvs(mesh):
    try:
        return sme.get_num_uv_channels(mesh, 0) >= 3
    except Exception:
        return True


def same_slots(mesh, part):
    """Whether the mesh has a slot for each of the part's surfaces and no others."""
    try:
        have = set(str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials"))
        return have == set(s["tag"] for s in part.get("surfaces", []))
    except Exception:
        return True


def same_size(mesh, part):
    """Whether the mesh has as many triangles as the part has now (her engine and her frame lost their fittings
    when those became parts of their own, Tools/vehicles/ancillaries.py: imported before, they are imported again)."""
    try:
        want = part.get("triangles")
        return not want or mesh.get_num_triangles(0) == want
    except Exception:
        return True


def same_box(mesh, part):
    """Whether the mesh's box is the part's box now (vehicle.json bounds, less its pivot). A part reshaped
    with its triangles kept, the Scout's and Wayfarer's windows, doors and sides stretched up by
    Tools/vehicles/raise_cab.py, has the same triangles and slots as before, so only its box tells it:
    0.7.1's raised roofs floated over the old, unstretched windows because those weren't imported again.
    Parts drawn as many copies (instances, onPlates) have no one box and are not compared."""
    b, pv = part.get("bounds"), part.get("pivot")
    if not b or not pv or part.get("instances") or part.get("onPlates"):
        return True
    try:
        box = mesh.get_bounding_box()
    except Exception:
        return True
    lo = to_ue([a - c for a, c in zip(b["min"], pv)])
    hi = to_ue([a - c for a, c in zip(b["max"], pv)])
    for g0, g1, w0, w1 in ((box.min.x, box.max.x, lo.x, hi.x), (box.min.y, box.max.y, lo.y, hi.y), (box.min.z, box.max.z, lo.z, hi.z)):
        w0, w1 = min(w0, w1), max(w0, w1)
        # (cm; either way round along an axis, as the frame check allows nothing else to differ.)
        if not ((abs(g0 - w0) < BOX_CM and abs(g1 - w1) < BOX_CM) or (abs(g0 + w1) < BOX_CM and abs(g1 + w0) < BOX_CM)):
            return False
    return True


BOX_CM = 1.0


def give_materials(mesh):
    """Each slot the paint system's instance for its tag, where there is one."""
    changed = False
    mats = mesh.get_editor_property("static_materials")
    for i, s in enumerate(mats):
        tag = str(s.get_editor_property("material_slot_name"))
        mi = MATS + "/MI_Vehicle_" + tag
        if eal.does_asset_exist(mi):
            mesh.set_material(i, unreal.load_asset(mi))
            changed = True
    return changed


def to_ue(v):
    """A point in the part's glTF frame (m) as the imported mesh has it (cm): glTF (x, y, z) -> (x, z, y)."""
    return unreal.Vector(v[0] * 100.0, v[2] * 100.0, v[1] * 100.0)


def add_sockets(mesh, part):
    want = []
    if "grip" in part:
        want.append(("Grip", part["grip"]))
    for i, b in enumerate(part.get("bolts", [])):
        want.append(("Bolt_%d" % i, b))
    if "eye" in part:
        want.append(("Eye", part["eye"]))
    if "hinge" in part:
        want.append(("Hinge", part["hinge"].get("at", [0.0, 0.0, 0.0])))
    added = 0
    for name, at in want:
        if mesh.find_socket(name):
            continue
        added += 1
        s = unreal.StaticMeshSocket(mesh)
        s.set_editor_property("socket_name", name)
        s.set_editor_property("relative_location", to_ue(at))
        if name == "Hinge":
            ax = to_ue(part["hinge"]["axis"])
            s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_x(ax))
        mesh.add_socket(s)
    return added


def collision(mesh, part):
    try:
        if sme.get_simple_collision_count(mesh):
            return
        small = part.get("mass", 0) < 12 or part.get("drawn") in ("door", "bonnet", "lid")
        shape = unreal.ScriptCollisionShapeType.BOX if small else unreal.ScriptCollisionShapeType.NDOP26
        sme.add_simple_collisions(mesh, shape)
    except Exception as e:
        warn("%s: no collision (%s)" % (mesh.get_name(), e))


def import_kind(kind, force):
    folder = os.path.join(DATA, kind)
    manifest = json.load(open(os.path.join(folder, "vehicle.json")))
    n = 0
    # (Her cab's levers come as meshes of their own, turned as they are worked: Docs/Dash.md. Named by `mesh`,
    # lever_<id>, so the parts' names stay theirs.)
    levers = [dict(l, id=l["mesh"]) for l in manifest.get("levers", [])]
    # (A vehicle upgrade that rides her wheels, a set of tyres or chains, has a copy made for each other
    # wheel of another size or side: `onWheels`, Docs/VehicleUpgrades.md. Each is a mesh of its own, with
    # its place's surfaces and no fixings.)
    riders = [dict(id=r["mesh"], file=r["file"], triangles=r.get("triangles"), surfaces=p.get("surfaces", []), group="rider")
              for p in manifest["parts"] for r in p.get("onWheels", []) if r["mesh"] != p["id"]]
    riders = list({r["id"]: r for r in riders}.values())
    # (A crane's or legs' moving pieces, its column, boom, stages, head, legs and feet, each a mesh of its
    # own turned and run out by the game about its own pivot: `moving`, Docs/VehicleUpgrades.md.)
    riders += [dict(id=r["mesh"], file=r["file"], triangles=r.get("triangles"), surfaces=r.get("surfaces", p.get("surfaces", [])), group="moving")
               for p in manifest["parts"] for r in p.get("moving", [])]
    for part in manifest["parts"] + levers + riders:
        path = mesh_path(kind, part["id"])
        # (A mesh imported before the parts carried their rust boxes, or whose surfaces have changed since
        # (the Ranger's bed is steel now), is imported again: Docs/Condition.md. So is one reshaped since,
        # its box no longer the part's: same_box.)
        wear_png, wear_hash = wear_of(folder, part)
        if not force and eal.does_asset_exist(path):
            old = unreal.load_asset(path)
            # (A part baked since it was imported comes in again: its glb now carries the bake's UV 3.)
            same_bake = not wear_png or eal.get_metadata_tag(old, WEAR_TAG) == wear_hash
            if same_bake and has_rust_uvs(old) and same_slots(old, part) and same_size(old, part) and same_box(old, part):
                # (A part that has gained fixings since, an axle made to come off: its sockets, and no more.)
                changed = add_sockets(old, part)
                if set_nanite(old, part):
                    changed = True
                if not has_fine_uvs(old) and not wear_png:
                    fine_uvs(old)
                    changed = True
                if changed:
                    eal.save_loaded_asset(old)
                continue
        mesh = import_mesh(os.path.join(folder, part["file"]), kind, "SM_%s_%s" % (title(kind), part["id"]))
        set_nanite(mesh, part)
        rust_uvs(mesh)
        if wear_png:
            wear_uvs(mesh)
            import_wear(kind, part["id"], wear_png)
            eal.set_metadata_tag(mesh, WEAR_TAG, wear_hash)
        else:
            fine_uvs(mesh)
        give_materials(mesh)
        add_sockets(mesh, part)
        if part.get("group") in ("part", "running"):
            collision(mesh, part)
        eal.save_loaded_asset(mesh)
        n += 1
    log("%s: %d parts imported (%d in the manifest, %d levers)" % (kind, n, len(manifest["parts"]), len(levers)))


def check_frame():
    """The Ranger's bumper is wide across her (glTF x) and short fore and aft (glTF z): imported, its box
    must be what vehicle.json's bounds (less its pivot) give under glTF (x, y, z) -> UE (x, z, y)."""
    m = unreal.load_asset(mesh_path("ranger", "bumper"))
    if not m:
        return
    part = [p for p in json.load(open(os.path.join(DATA, "ranger", "vehicle.json")))["parts"] if p["id"] == "bumper"][0]
    lo = [a - b for a, b in zip(part["bounds"]["min"], part["pivot"])]
    hi = [a - b for a, b in zip(part["bounds"]["max"], part["pivot"])]
    want_lo, want_hi = to_ue(lo), to_ue(hi)
    b = m.get_bounding_box()
    got = [(b.min.x, b.max.x), (b.min.y, b.max.y), (b.min.z, b.max.z)]
    want = [(want_lo.x, want_hi.x), (want_lo.y, want_hi.y), (want_lo.z, want_hi.z)]
    if all(abs(g0 - w0) < 2 and abs(g1 - w1) < 2 for (g0, g1), (w0, w1) in zip(got, want)):
        log("frame as expected: glTF (x, y, z) -> UE (x, z, y); vehicles face +Y as imported (yaw -90 to face +X)")
    else:
        warn("frame not as expected: the Ranger's bumper box is %s, expected %s under glTF (x, y, z) -> UE (x, z, y). "
             "pivotUE, the sockets and DITruck's placing all assume that mapping" % (got, want))


def main(args):
    force = "all" in args
    index = json.load(open(os.path.join(DATA, "index.json")))
    kinds = [a for a in args if a in index["kinds"]] or sorted(index["kinds"])
    for k in kinds:
        try:
            import_kind(k, force or k in args)
        except Exception as e:
            warn("%s: %s" % (k, e))
    check_frame()


if __name__ == "__main__":
    main(sys.argv[1:])
