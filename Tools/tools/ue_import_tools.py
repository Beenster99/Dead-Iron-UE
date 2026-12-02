"""Dead Iron UE's hand tools in Unreal: imports every tool in Data/Tools/tools.json (made by
Tools/tools/blender_hand_tools.py) as /Game/Tools/SM_<Id>. Run in the editor on the PC:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/tools/ue_import_tools.py"
    ... -ExecutePythonScript="<full path>/Tools/tools/ue_import_tools.py spanner jack"

Give both paths in full (the editor resolves relative ones against its own folder). With no words,
every tool is imported again. Each mesh gets:
  * its own material, MI_<Id> (a child of /Game/Tools/M_DITool), on every slot of every LOD, wearing
    the three baked textures taken straight out of the .glb (T_<Id>_Colour, _ORM, _Normal in
    /Game/Tools/Textures). Not the glTF importer's own material: in 0.2.0 that came out white in the
    game (its LOD materials were left in the deleted _Import folder, and the importer's master material
    belongs to an editor plugin), so the tools are no longer at its mercy. The script checks each slot
    wears MI_<Id> with its own colour texture and fails if not.
  * LOD1 and LOD2 from <id>_LOD1.glb and <id>_LOD2.glb (half and a fifth of the triangles), switched
    at screen sizes 0.3 and 0.1,
  * Nanite off (a few thousand triangles, held close; LODs do the work at a distance),
  * a simple collision: a box for the small ones, convex hulls for the jack, the pump and the guns,
  * a "Grip" socket: where the hand holds it, its X along the tool's working end and its Z the tool's
    top. Kit/DIKitItem.cpp puts that socket in the player's hand, so the frame the glTF importer
    lays the mesh in doesn't matter: this script measures it first on Data/Tools/axis_probe.glb.

The game (Kit/DIKitItem.cpp, ModelOf) loads /Game/Tools/SM_<Id> by path; Config/DefaultGame.ini
cooks /Game/Tools. It ends with "[DeadIron] tools PASS: N meshes" or "[DeadIron] tools FAILED: why".
"""
import json
import os
import struct
import sys

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DATA = os.path.join(ROOT, "Data", "Tools")
DEST = "/Game/Tools"
TEMP = "/Game/Tools/_Import"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
TEX = DEST + "/Textures"
MASTER = DEST + "/M_DITool"
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

HULLS = {"jack": 8, "pump": 6, "blaster": 5, "primerGun": 5, "sprayGun": 5, "multimeter": 1, "booster": 4, "batteries": 2}
SCREEN = [1.0, 0.3, 0.1]


def log(msg):
    unreal.log("[DeadIron] tools: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] tools: " + msg)


def asset_name(tool_id):
    return "SM_" + tool_id[:1].upper() + tool_id[1:]


def import_mesh(src, dest, name):
    """Import a .glb and return its static mesh, moved to dest/name."""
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
        # Interchange (UE 5.8) makes a folder of assets for a glb, <dest>/<file>/StaticMeshes/...
        stem = os.path.splitext(os.path.basename(src))[0]
        found = [a for a in (unreal.load_asset(p) for p in eal.list_assets(dest + "/" + stem, recursive=True, include_folder=False))
                 if isinstance(a, unreal.StaticMesh)]
        if len(found) == 1:
            mesh = found[0]
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("no static mesh from " + src)
    at = mesh.get_path_name().split(".")[0]
    if at != path:
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        if eal.rename_asset(at, path):
            mesh = unreal.load_asset(path)
        else:
            warn("couldn't move %s to %s" % (at, path))
    return mesh


# --- The tools' own material ----------------------------------------------------------------------

def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        warn("couldn't set %s on %s: %s" % (prop, obj.get_name(), e))
        return False


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("couldn't connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def master():
    """M_DITool: base colour from Colour, roughness from ORM's G, metallic from ORM's B, normal from
    Normal (Blender's baked maps, Docs/Tools.md). Made afresh each run (only the tools use it)."""
    if eal.does_asset_exist(MASTER):
        m = unreal.load_asset(MASTER)
        mel.delete_all_material_expressions(m)
    else:
        m = asset_tools.create_asset("M_DITool", DEST, unreal.Material, unreal.MaterialFactoryNew())
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, -300, parameter_name="Colour", texture=white)
    # (A Linear Color sampler needs a linear default: UE 5.8 refuses the sRGB white square there.)
    lin_path = DEST + "/T_ToolLinearWhite"
    lin = unreal.load_asset(lin_path) if eal.does_asset_exist(lin_path) else eal.duplicate_asset(
        "/Engine/EngineResources/WhiteSquareTexture", lin_path)
    if lin:
        lin.set_editor_property("srgb", False)
        eal.save_loaded_asset(lin)
    orm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0, parameter_name="ORM", texture=lin or white,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 300, parameter_name="Normal", texture=flatn,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_property(col, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glb_images(src):
    """{image name: (bytes, extension)} embedded in a .glb (the generator names them <id>_colour,
    <id>_orm, <id>_normal)."""
    raw = open(src, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g = json.loads(raw[20:20 + n].decode("utf-8"))
    rest = raw[20 + n:]
    blen = struct.unpack("<I", rest[0:4])[0]
    blob = rest[8:8 + blen]
    out = {}
    for im in g.get("images", []):
        bv = g["bufferViews"][im["bufferView"]]
        start = bv.get("byteOffset", 0)
        ext = ".png" if im.get("mimeType") == "image/png" else ".jpg"
        out[im.get("name", "")] = (blob[start:start + bv["byteLength"]], ext)
    return out


def import_texture(path, name, kind):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", TEX)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(TEX + "/" + name)
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError("couldn't import %s as a texture" % path)
    if kind == "colour":
        tex.set_editor_property("srgb", True)
    elif kind == "orm":
        tex.set_editor_property("srgb", False)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property("srgb", False)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        try_set(tex, "flip_green_channel", True)   # glTF's normal maps are green-up (OpenGL); UE's green-down
    eal.save_loaded_asset(tex)
    return tex


def tool_material(tool_id, src, parent):
    """MI_<Id> wearing the three maps out of the tool's LOD0 .glb."""
    name = asset_name(tool_id)[3:]
    work = os.path.join(ROOT, "Saved", "ToolTextures")
    os.makedirs(work, exist_ok=True)
    images = glb_images(src)
    texs = {}
    for kind, param in (("colour", "Colour"), ("orm", "ORM"), ("normal", "Normal")):
        key = tool_id + "_" + kind
        if key not in images:
            raise RuntimeError("%s has no image %s (has %s)" % (src, key, ", ".join(sorted(images))))
        data, ext = images[key]
        path = os.path.join(work, key + ext)
        with open(path, "wb") as f:
            f.write(data)
        texs[param] = import_texture(path, "T_%s_%s" % (name, param), kind)
    mi_path = DEST + "/MI_" + name
    mi = unreal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        if mi is not None:
            eal.delete_asset(mi_path)
        mi = asset_tools.create_asset("MI_" + name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for param, tex in texs.items():
        mel.set_material_instance_texture_parameter_value(mi, param, tex)
    eal.save_loaded_asset(mi)
    return mi, texs["Colour"]


def wear(mesh, tool_id, mi, colour):
    """Every slot (LOD1 and LOD2 brought their own) wears MI_<Id>; then checked."""
    slots = mesh.get_editor_property("static_materials")
    for i in range(len(slots)):
        mesh.set_material(i, mi)
    bad = []
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        m = s.get_editor_property("material_interface")
        if m is None or m.get_path_name().split(".")[0] != mi.get_path_name().split(".")[0]:
            bad.append("slot %d wears %s" % (i, m.get_path_name() if m else "nothing"))
    got = mel.get_material_instance_texture_parameter_value(mi, "Colour")
    if got is None or got.get_path_name() != colour.get_path_name():
        bad.append("MI's Colour is %s" % (got.get_path_name() if got else "nothing"))
    if bad:
        raise RuntimeError("%s: %s" % (tool_id, "; ".join(bad)))
    log("%s wears %s on %d slots (colour %s)" % (tool_id, mi.get_name(), len(slots), colour.get_name()))


def measure_frame():
    """How a Blender point (m) lands in an imported mesh (cm): a list of three (ue_axis, sign), one
    per Blender axis. The probe is 1 x 2 x 3 cm along Blender x, y, z with its corner at the origin."""
    probe = import_mesh(os.path.join(DATA, "axis_probe.glb"), TEMP, "SM_AxisProbe")
    b = probe.get_bounding_box()
    lo = [b.min.x, b.min.y, b.min.z]
    hi = [b.max.x, b.max.y, b.max.z]
    out = []
    for size in (1.0, 2.0, 3.0):
        best = None
        for j in range(3):
            if abs((hi[j] - lo[j]) - size) < 0.3:
                sign = 1.0 if abs(lo[j]) < 0.3 else -1.0
                best = (j, sign)
        if best is None:
            raise RuntimeError("probe bounds %s / %s don't match a 1 x 2 x 3 cm box" % (lo, hi))
        out.append(best)
    if sorted(j for j, _ in out) != [0, 1, 2]:
        raise RuntimeError("probe axes ambiguous: %s" % out)
    log("frame: Blender x -> UE %s%s, y -> %s%s, z -> %s%s" % tuple(
        v for (j, s) in out for v in ("+" if s > 0 else "-", "XYZ"[j])))
    return out


def to_ue(frame, v):
    """A Blender vector (any units) in the imported mesh's frame (same units)."""
    r = [0.0, 0.0, 0.0]
    for i, (j, s) in enumerate(frame):
        r[j] += s * v[i]
    return unreal.Vector(r[0], r[1], r[2])


def no_nanite(mesh):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            sme.set_nanite_settings(mesh, ns, True)
    except Exception as e:
        warn("%s: couldn't turn Nanite off (%s)" % (mesh.get_name(), e))


def add_lods(mesh, tool_id, rec):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = import_mesh(os.path.join(DATA, rec[key]), TEMP, "%s_LOD%d" % (asset_name(tool_id), i))
        got = sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            warn("%s: LOD%d not set (%s)" % (tool_id, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        sme.set_lod_screen_sizes(mesh, SCREEN)
    except Exception:
        try:
            models = mesh.get_editor_property("source_models")
            for i, m in enumerate(models[:len(SCREEN)]):
                ss = m.get_editor_property("screen_size")
                ss.set_editor_property("default", SCREEN[i])
                m.set_editor_property("screen_size", ss)
            mesh.set_editor_property("source_models", models)
        except Exception as e:
            warn("%s: LOD screen sizes left automatic (%s)" % (tool_id, e))
    return sme.get_lod_count(mesh)


def collision(mesh, tool_id):
    try:
        sme.remove_collisions(mesh)
    except Exception:
        pass
    hulls = HULLS.get(tool_id, 0)
    try:
        if hulls > 1:
            sme.set_convex_decomposition_collisions(mesh, hulls, 24, 100000)
        elif hulls == 1:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
        else:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    except Exception as e:
        warn("%s: convex hulls failed (%s); a 26-sided hull instead" % (tool_id, e))
        sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
    return sme.get_simple_collision_count(mesh)


def grip_socket(mesh, frame):
    # UE 5.8: StaticMesh.sockets is protected; find the old one by name.
    old = mesh.find_socket("Grip")
    if old:
        mesh.remove_socket(old)
    s = unreal.StaticMeshSocket(mesh)
    s.set_editor_property("socket_name", "Grip")
    s.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
    x = to_ue(frame, (1.0, 0.0, 0.0))
    z = to_ue(frame, (0.0, 0.0, 1.0))
    s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(x, z))
    mesh.add_socket(s)


def extra_sockets(mesh, frame, rec):
    """The sockets a tool's record names besides the Grip (the torque wrench's "Lcd", "LedL" and "LedR",
    where the game draws its reading and lights): "at" in Blender metres, "x" and "z" Blender directions."""
    made = []
    for name, sk in sorted(rec.get("sockets", {}).items()):
        old = mesh.find_socket(name)
        if old:
            mesh.remove_socket(old)
        s = unreal.StaticMeshSocket(mesh)
        s.set_editor_property("socket_name", name)
        s.set_editor_property("relative_location", to_ue(frame, [100.0 * v for v in sk["at"]]))
        s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(to_ue(frame, sk["x"]), to_ue(frame, sk["z"])))
        mesh.add_socket(s)
        made.append(name)
    for name in made:
        if not mesh.find_socket(name):
            raise RuntimeError("%s: socket %s not kept" % (mesh.get_name(), name))
    return made


def main(argv):
    index = json.load(open(os.path.join(DATA, "tools.json")))
    tools = index["tools"]
    ids = [a for a in argv if a in tools] or list(tools)
    unknown = [a for a in argv if a not in tools]
    if unknown:
        warn("not in tools.json: %s" % ", ".join(unknown))
    frame = measure_frame()
    parent = master()
    done = []
    worn = {}
    for tool_id in ids:
        rec = tools[tool_id]
        name = asset_name(tool_id)
        mesh = import_mesh(os.path.join(DATA, rec["lod0"]), DEST, name)
        no_nanite(mesh)
        lods = add_lods(mesh, tool_id, rec)
        hulls = collision(mesh, tool_id)
        grip_socket(mesh, frame)
        more = extra_sockets(mesh, frame, rec)
        if more:
            log("%s: sockets %s" % (tool_id, ", ".join(more)))
        mi, colour = tool_material(tool_id, os.path.join(DATA, rec["lod0"]), parent)
        wear(mesh, tool_id, mi, colour)
        eal.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        size = (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)
        want = [100.0 * (rec["bounds_blender_m"]["max"][i] - rec["bounds_blender_m"]["min"][i]) for i in range(3)]
        got_sorted, want_sorted = sorted(size), sorted(want)
        if any(abs(g - w) > 1.0 for g, w in zip(got_sorted, want_sorted)):
            warn("%s: size %s cm, expected %s cm" % (tool_id, [round(v, 1) for v in size], [round(v, 1) for v in want]))
        log("%s -> %s/%s: %d LODs, %d collision shapes, %.0f x %.0f x %.0f cm" % (tool_id, DEST, name, lods, hulls, size[0], size[1], size[2]))
        done.append(tool_id)
        worn[tool_id] = (mi.get_path_name(), colour.get_path_name())
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    # Each tool its own material and colour map (in 0.2.0 only the last one imported, the spray gun, drew).
    for k in (0, 1):
        seen = {}
        for tool_id, w in worn.items():
            if w[k] in seen:
                unreal.log_error("[DeadIron] tools FAILED: %s and %s share %s" % (seen[w[k]], tool_id, w[k]))
                if tool_id in done:
                    done.remove(tool_id)
            seen[w[k]] = tool_id
    missing = [t for t in ids if t not in done]
    if missing:
        unreal.log_error("[DeadIron] tools FAILED: not imported: %s" % ", ".join(missing))
    else:
        unreal.log("[DeadIron] tools PASS: %d meshes" % len(done))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] tools FAILED: %s" % e)
        raise
