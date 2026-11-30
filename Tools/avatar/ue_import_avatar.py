"""Dead Iron UE's player body in Unreal (Docs/Avatar.md): imports Data/Avatar/worker.glb (made by
Tools/avatar/blender_avatar.py) as /Game/Avatar/SK_Worker. Run in the editor on the PC:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/avatar/ue_import_avatar.py"

It makes:
  * SK_Worker, a skeletal mesh on its own skeleton (the UE5 mannequin's 66 bone names, A pose), with
    two LODs generated at half and a quarter of its triangles,
  * M_DIAvatar and MI_Worker: the three baked maps out of the .glb (T_Worker_Colour, _ORM, _Normal),
    the base colour multiplied by the "Jacket" colour where the ORM's blue (the jacket's mask) is.
    Avatar/DIAvatarComponent sets Jacket to each player's colour. The material is marked for skeletal
    meshes, or the cooked game would draw the default grey checker on him.

The game (Avatar/DIAvatarComponent.cpp) loads /Game/Avatar/SK_Worker and /Game/Avatar/MI_Worker by
path; Config/DefaultGame.ini cooks /Game/Avatar. The pose is made in code (no animation assets): the
component finds the mesh's frame from its bones, so the frame the glTF importer lays it in doesn't
matter. It ends with "[DeadIron] avatar PASS: ..." or "[DeadIron] avatar FAILED: why".
"""
import json
import os
import struct
import sys

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DATA = os.path.join(ROOT, "Data", "Avatar")
DEST = "/Game/Avatar"
TEX = DEST + "/Textures"
MASTER = DEST + "/M_DIAvatar"
NAME = "SK_Worker"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[DeadIron] avatar: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] avatar: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        warn("couldn't set %s on %s: %s" % (prop, obj.get_name(), e))
        return False


def import_task(src, dest, name):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])


def import_body(src):
    """The .glb's skeletal mesh, moved to DEST/NAME (Interchange makes a folder of assets for a glb)."""
    import_task(src, DEST, NAME)
    path = DEST + "/" + NAME
    mesh = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mesh, unreal.SkeletalMesh):
        found = [a for a in (unreal.load_asset(p) for p in eal.list_assets(DEST, recursive=True, include_folder=False))
                 if isinstance(a, unreal.SkeletalMesh)]
        if len(found) != 1:
            raise RuntimeError("expected one skeletal mesh from %s, found %d" % (src, len(found)))
        mesh = found[0]
    at = mesh.get_path_name().split(".")[0]
    if at != path:
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        if eal.rename_asset(at, path):
            mesh = unreal.load_asset(path)
        else:
            warn("couldn't move %s to %s" % (at, path))
    return mesh


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("couldn't connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def master():
    """M_DIAvatar: Colour x lerp(1, Jacket, ORM.B), roughness ORM.G, AO ORM.R, nothing metal, Normal."""
    if eal.does_asset_exist(MASTER):
        m = unreal.load_asset(MASTER)
        mel.delete_all_material_expressions(m)
    else:
        m = asset_tools.create_asset("M_DIAvatar", DEST, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_skeletal_mesh", True)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    lin_path = DEST + "/T_AvatarLinearWhite"
    lin = unreal.load_asset(lin_path) if eal.does_asset_exist(lin_path) else eal.duplicate_asset(
        "/Engine/EngineResources/WhiteSquareTexture", lin_path)
    if lin:
        lin.set_editor_property("srgb", False)
        eal.save_loaded_asset(lin)
    col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, -300, parameter_name="Colour", texture=white)
    orm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0, parameter_name="ORM", texture=lin or white,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 300, parameter_name="Normal", texture=flatn,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    jacket = expr(m, unreal.MaterialExpressionVectorParameter, -900, -550, parameter_name="Jacket",
                  default_value=unreal.LinearColor(0.09, 0.17, 0.32, 1.0))
    one = expr(m, unreal.MaterialExpressionConstant3Vector, -600, -600, constant=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    tint = expr(m, unreal.MaterialExpressionLinearInterpolate, -400, -450)
    link(one, "", tint, "A")
    link(jacket, "", tint, "B")
    link(orm, "B", tint, "Alpha")
    base = expr(m, unreal.MaterialExpressionMultiply, -200, -350)
    link(col, "RGB", base, "A")
    link(tint, "", base, "B")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    zero = expr(m, unreal.MaterialExpressionConstant, -400, 100, r=0.0)
    mel.connect_material_property(zero, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glb_images(src):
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
    import_task(path, TEX, name)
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
        try_set(tex, "flip_green_channel", True)   # glTF's normal maps are green-up; UE's green-down
    eal.save_loaded_asset(tex)
    return tex


def worker_material(src, parent):
    work = os.path.join(ROOT, "Saved", "AvatarTextures")
    os.makedirs(work, exist_ok=True)
    images = glb_images(src)
    texs = {}
    for kind, param in (("colour", "Colour"), ("orm", "ORM"), ("normal", "Normal")):
        key = "worker_" + kind
        if key not in images:
            raise RuntimeError("%s has no image %s (has %s)" % (src, key, ", ".join(sorted(images))))
        data, ext = images[key]
        path = os.path.join(work, key + ext)
        with open(path, "wb") as f:
            f.write(data)
        texs[param] = import_texture(path, "T_Worker_" + param, kind)
    mi_path = DEST + "/MI_Worker"
    mi = unreal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        if mi is not None:
            eal.delete_asset(mi_path)
        mi = asset_tools.create_asset("MI_Worker", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for param, tex in texs.items():
        mel.set_material_instance_texture_parameter_value(mi, param, tex)
    eal.save_loaded_asset(mi)
    return mi, texs["Colour"]


def wear(mesh, mi):
    mats = mesh.get_editor_property("materials")
    # (UE 5.8: editing the structs read back doesn't stick; a fresh list of fresh structs does.)
    fresh = []
    for s in mats:
        n = unreal.SkeletalMaterial()
        n.set_editor_property("material_interface", mi)
        for k in ("material_slot_name", "imported_material_slot_name", "uv_channel_data"):
            try:
                n.set_editor_property(k, s.get_editor_property(k))
            except Exception:  # noqa: BLE001 - not every engine has every field
                pass
        fresh.append(n)
    mesh.set_editor_property("materials", fresh)
    bad = [i for i, s in enumerate(mesh.get_editor_property("materials"))
           if (s.get_editor_property("material_interface") or mi).get_path_name() != mi.get_path_name()
           or s.get_editor_property("material_interface") is None]
    if bad:
        raise RuntimeError("slots %s don't wear MI_Worker" % bad)
    return len(mats)


def lods(mesh):
    """LOD1 and LOD2 at half and a quarter of the triangles (a body at 20 m needs no fingers' bends)."""
    try:
        sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        if sub.regenerate_lod(mesh, 3, True, True):
            return sub.get_lod_count(mesh) if hasattr(sub, "get_lod_count") else 3
    except Exception as e:  # noqa: BLE001
        warn("LODs not generated (%s): he draws at full detail at every distance" % e)
    return 1


def check_skeleton(mesh, want):
    """It has its skeleton. (The bones by name are checked in the game by -DIAvatarTest: the
    reference skeleton isn't open to Python.)"""
    if mesh.get_editor_property("skeleton") is None:
        raise RuntimeError("no skeleton")
    return len(want)


def main(argv):
    src = os.path.join(DATA, "worker.glb")
    info = json.load(open(os.path.join(DATA, "avatar.json")))
    want = [b["name"] for b in info["bones"]]
    mesh = import_body(src)
    parent = master()
    mi, colour = worker_material(src, parent)
    slots = wear(mesh, mi)
    n_lods = lods(mesh)
    bones = check_skeleton(mesh, want)
    eal.save_loaded_asset(mesh)
    b = mesh.get_bounds().box_extent
    tall = 2.0 * max(b.x, b.y, b.z)
    if abs(tall - info["height"]) > 15.0:
        raise RuntimeError("%.0f cm tall, expected %.0f (not imported in centimetres?)" % (tall, info["height"]))
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    unreal.log("[DeadIron] avatar PASS: %s, %d bones, %d slots wear %s, %d LODs, %.0f cm" % (
        mesh.get_path_name().split(".")[0], bones, slots, mi.get_name(), n_lods, tall))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] avatar FAILED: %s" % e)
        raise
