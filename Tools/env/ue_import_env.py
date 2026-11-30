"""Imports Dead Iron UE's environment models into the editor: FredDibnah's props with their masses,
and torque-shed-ue's moor ground cover, walls, far scars, ford gravel and barn/workshop props.
Run in the editor (Si-Beast, UE 5.8) after Tools/env/convert_housebuilder.py has written Data/Env:

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/env/ue_import_env.py"
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/env/ue_import_env.py all"
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/env/ue_import_env.py farm. animal.sheep"
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/env/ue_import_env.py torqueshed"

With no arguments only models not yet in the project are imported; 'all' re-imports everything;
id prefixes re-import just those FredDibnah ids; 'torqueshed' (re)imports only torque-shed-ue's sets.
Materials are always rebuilt (they're quick).

Where things land:
  /Game/Env/Materials/          M_EnvMaster (Tint x the slot pattern's detail map, its normal map, Rough,
                                Metal, Glow; UVs are metres so Tile = 1 / the pattern's size), M_EnvGlass,
                                M_EnvVertexColour (torque-shed's foliage and turf: vertex colour is the colour),
                                M_EnvStone (torque-shed's walls, scars and gravel: vertex colour is stone
                                masks), one instance per slot
  /Game/Env/FredDibnah/<category>/SM_<id>
  /Game/Env/TorqueShed/<set>/SM_<name>

Every mesh is checked on every run, not only fresh imports:
  * Nanite: on for every opaque mesh (env_props.json 'nanite'); off where a slot is see-through, which
    Nanite can't draw, and those get three reduced LODs instead when they're over 1,000 triangles.
  * Collision: 'static' props collide by their own triangles (complex as simple); 'dynamic' and 'heavy'
    props get convex hulls (Chaos can't simulate a triangle mesh).
  * Mass and physics class as metadata tags on the mesh (DeadIron.MassKg, DeadIron.Physics,
    DeadIron.Id). A static mesh has no mass of its own in Unreal: whatever places a 'dynamic' or 'heavy'
    prop calls SetMassOverrideInKg(NAME_None, MassKg) on its component (the map builder reads
    Data/Env/FredDibnah/env_props.json, or the tags). 'heavy' props start asleep.
  * Every slot has the project's own material with the Nanite and instanced-mesh usage flags, so
    nothing falls back to the checker when placed by PCG or as instances.
"""
import json
import os
import sys

import unreal

ROOT = os.path.abspath(unreal.Paths.project_dir())
FD = os.path.join(ROOT, "Data", "Env", "FredDibnah")
TS = os.path.join(ROOT, "Data", "Env", "TorqueShed")
DEST = "/Game/Env"
MATS = DEST + "/Materials"
# Glass (glass_master): its tint is darkened by GLASS_BODY and its opacity thinned by GLASS_SEE.
GLASS_BODY = 0.25
GLASS_SEE = 0.45
TS_SETS = {   # set: (folder under Data/Env/TorqueShed, Nanite)
    "Foliage": ("Foliage", True),
    "Walls": ("Walls", True),
    "Far": ("Far", True),
    "Ford": ("Ford", True),
    "Props": (os.path.join("Props", "Blender"), False),
}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("[DeadIron] env: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] env: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        warn("couldn't set %s: %s" % (prop, e))
        return False


# --- Materials ----------------------------------------------------------------------------------

def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("couldn't connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def new_asset(name, folder, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return asset_tools.create_asset(name, folder, cls, factory)


def usage(m):
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)


def env_master():
    """M_EnvMaster: base = Tint x lerp(1, Detail map, Detail); normal = lerp(flat, Normal map, Detail);
    Rough, Metal, Glow x Tint as light. UVs (metres) x Tile."""
    m = new_asset("M_EnvMaster", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    tile = expr(m, unreal.MaterialExpressionScalarParameter, -1400, 120, parameter_name="Tile", default_value=1.0)
    uvs = expr(m, unreal.MaterialExpressionMultiply, -1200, 0)
    link(uv, "", uvs, "A")
    link(tile, "", uvs, "B")
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, -300, parameter_name="PatternA", texture=white)
    nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 400, parameter_name="PatternN", texture=flatn,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    link(uvs, "", col, "UVs")
    link(uvs, "", nrm, "UVs")
    detail = expr(m, unreal.MaterialExpressionScalarParameter, -700, -450, parameter_name="Detail", default_value=1.0)
    ld = expr(m, unreal.MaterialExpressionLinearInterpolate, -600, -300, const_a=1.0)
    link(col, "RGB", ld, "B")
    link(detail, "", ld, "Alpha")
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -600, -550, parameter_name="Tint", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    base = expr(m, unreal.MaterialExpressionMultiply, -350, -400)
    link(tint, "", base, "A")
    link(ld, "", base, "B")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -350, 100, parameter_name="Rough", default_value=0.8)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = expr(m, unreal.MaterialExpressionScalarParameter, -350, 200, parameter_name="Metal", default_value=0.0)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    flat_v = expr(m, unreal.MaterialExpressionConstant3Vector, -700, 550, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    fl = expr(m, unreal.MaterialExpressionLinearInterpolate, -500, 400)
    link(flat_v, "", fl, "A")
    link(nrm, "RGB", fl, "B")
    link(detail, "", fl, "Alpha")
    mel.connect_material_property(fl, "", unreal.MaterialProperty.MP_NORMAL)
    glow = expr(m, unreal.MaterialExpressionScalarParameter, -350, 600, parameter_name="Glow", default_value=0.0)
    em = expr(m, unreal.MaterialExpressionMultiply, -200, 600)
    link(tint, "", em, "A")
    link(glow, "", em, "B")
    mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glass_master():
    m = new_asset("M_EnvGlass", MATS, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -500, 0, parameter_name="Tint", default_value=unreal.LinearColor(0.85, 0.9, 0.9, 1.0))
    # Clear glass has almost no colour of its own (what shows on it is the reflection), and a pale body
    # reads as milky under Unreal's translucency: the tint is kept dark (GLASS_BODY) and the opacity
    # each surface asks for is thinned (GLASS_SEE), so windows read clearly see-through.
    body = expr(m, unreal.MaterialExpressionMultiply, -300, 0, const_b=GLASS_BODY)
    link(tint, "", body, "A")
    mel.connect_material_property(body, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -500, 150, parameter_name="Rough", default_value=0.05)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    op = expr(m, unreal.MaterialExpressionScalarParameter, -500, 300, parameter_name="Opacity", default_value=0.3)
    see = expr(m, unreal.MaterialExpressionMultiply, -300, 300, const_b=GLASS_SEE)
    link(op, "", see, "A")
    mel.connect_material_property(see, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def vertex_colour_master():
    """M_EnvVertexColour: torque-shed's ground cover, walls, scars and gravel carry their colour per vertex."""
    m = new_asset("M_EnvVertexColour", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    vc = expr(m, unreal.MaterialExpressionVertexColor, -600, 0)
    gain = expr(m, unreal.MaterialExpressionScalarParameter, -600, 200, parameter_name="Gain", default_value=1.0)
    mul = expr(m, unreal.MaterialExpressionMultiply, -350, 0)
    link(vc, "", mul, "A")
    link(gain, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -350, 250, parameter_name="Rough", default_value=0.9)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    try_set(m, "two_sided", True)   # grass blades and fronds are single sheets
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def stone_master(stone_a, stone_n):
    """M_EnvStone: torque-shed's stone-by-stone walls, scars and ford gravel, whose vertex colour is masks
    (Tools/env/torque_shed/buttertubs_stone.py): R brightness (0.5 = as is), B lichen, A moss. Base =
    Tint x 2R x FredDibnah's stone detail map, then lichen and moss over it; UV0 is metres of surface."""
    m = new_asset("M_EnvStone", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    tile = expr(m, unreal.MaterialExpressionScalarParameter, -1400, 120, parameter_name="Tile", default_value=1.0)
    uvs = expr(m, unreal.MaterialExpressionMultiply, -1200, 0)
    link(uv, "", uvs, "A")
    link(tile, "", uvs, "B")
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, -300, parameter_name="PatternA", texture=stone_a or white)
    nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 400, parameter_name="PatternN", texture=stone_n or flatn,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    link(uvs, "", col, "UVs")
    link(uvs, "", nrm, "UVs")
    vc = expr(m, unreal.MaterialExpressionVertexColor, -1000, -700)
    r2 = expr(m, unreal.MaterialExpressionMultiply, -800, -700, const_b=2.0)
    link(vc, "R", r2, "A")
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -800, -550, parameter_name="Tint", default_value=unreal.LinearColor(0.30, 0.29, 0.28, 1.0))
    t1 = expr(m, unreal.MaterialExpressionMultiply, -600, -600)
    link(tint, "", t1, "A")
    link(r2, "", t1, "B")
    t2 = expr(m, unreal.MaterialExpressionMultiply, -450, -450)
    link(t1, "", t2, "A")
    link(col, "RGB", t2, "B")
    lichen = expr(m, unreal.MaterialExpressionVectorParameter, -450, -800, parameter_name="Lichen", default_value=unreal.LinearColor(0.42, 0.44, 0.36, 1.0))
    l1 = expr(m, unreal.MaterialExpressionLinearInterpolate, -250, -500)
    link(t2, "", l1, "A")
    link(lichen, "", l1, "B")
    link(vc, "B", l1, "Alpha")
    moss = expr(m, unreal.MaterialExpressionVectorParameter, -250, -800, parameter_name="Moss", default_value=unreal.LinearColor(0.05, 0.09, 0.02, 1.0))
    l2 = expr(m, unreal.MaterialExpressionLinearInterpolate, -50, -500)
    link(l1, "", l2, "A")
    link(moss, "", l2, "B")
    link(vc, "A", l2, "Alpha")
    mel.connect_material_property(l2, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -250, 200, parameter_name="Rough", default_value=0.9)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def import_texture(path, dest, name, normal=False):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(dest + "/" + name)
    if not tex:
        warn("couldn't import " + path)
        return None
    tex.set_editor_property("srgb", not normal)
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        try_set(tex, "flip_green_channel", True)   # FredDibnah's maps are Godot's (OpenGL, green up)
    eal.save_loaded_asset(tex)
    return tex


def materials():
    """{slot: material instance} for FredDibnah's slots (FD materials.json) and torque-shed's props (TS)."""
    master, glass, vcol = env_master(), glass_master(), vertex_colour_master()
    fd = json.load(open(os.path.join(FD, "materials.json")))
    textures = {}
    for pat in sorted({s["pattern"] for s in fd.values() if s.get("pattern")}):
        a = os.path.join(FD, "Textures", pat + "_a.png")
        n = os.path.join(FD, "Textures", pat + "_n.png")
        if os.path.exists(a) and os.path.exists(n):
            textures[pat] = (import_texture(a, MATS + "/Textures", "T_Env_%s_A" % pat),
                             import_texture(n, MATS + "/Textures", "T_Env_%s_N" % pat, normal=True))
    out = {}
    for slot, s in fd.items():
        see_through = float(s.get("alpha", 1.0)) < 1.0
        mi = new_asset("MI_Env_" + slot, MATS + "/FredDibnah", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", glass if see_through else master)
        r, g, b = s.get("rgb", [0.5, 0.5, 0.5])
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(r, g, b, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Rough", float(s.get("rough", 0.8)))
        if see_through:
            mel.set_material_instance_scalar_parameter_value(mi, "Opacity", float(s.get("alpha", 0.3)))
        else:
            mel.set_material_instance_scalar_parameter_value(mi, "Metal", float(s.get("metal", 0.0)))
            if s.get("glow"):
                mel.set_material_instance_scalar_parameter_value(mi, "Glow", 1.5)
            tex = textures.get(s.get("pattern") or "")
            if tex and tex[0] and tex[1]:
                mel.set_material_instance_texture_parameter_value(mi, "PatternA", tex[0])
                mel.set_material_instance_texture_parameter_value(mi, "PatternN", tex[1])
                mel.set_material_instance_scalar_parameter_value(mi, "Tile", 1.0 / max(float(s.get("size", 1.0)), 0.01))
            else:
                mel.set_material_instance_scalar_parameter_value(mi, "Detail", 0.0)
        eal.save_loaded_asset(mi)
        out[slot] = mi
    ts = {}
    tsm = os.path.join(TS, "Props", "materials.json")
    if os.path.exists(tsm):
        for key, s in json.load(open(tsm))["materials"].items():
            mi = new_asset("MI_EnvTS_" + key, MATS + "/TorqueShed", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            see_through = s.get("base") == "glass"
            mi.set_editor_property("parent", glass if see_through else master)
            c = s.get("tint", [0.5, 0.5, 0.5])
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(c[0], c[1], c[2], 1.0))
            mel.set_material_instance_scalar_parameter_value(mi, "Rough", float(s.get("rough", 0.5)))
            if see_through:
                mel.set_material_instance_scalar_parameter_value(mi, "Opacity", float(s.get("opacity", 0.25)))
            else:
                mel.set_material_instance_scalar_parameter_value(mi, "Metal", float(s.get("metal", 0.0)))
                mel.set_material_instance_scalar_parameter_value(mi, "Detail", 0.0)
                if s.get("emissive"):
                    mel.set_material_instance_scalar_parameter_value(mi, "Glow", float(s["emissive"]))
            eal.save_loaded_asset(mi)
            ts[key] = mi
    stone = textures.get("stone", (None, None))
    smi = new_asset("MI_EnvTS_Stone", MATS + "/TorqueShed", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    smi.set_editor_property("parent", stone_master(stone[0], stone[1]))
    eal.save_loaded_asset(smi)
    vmi = new_asset("MI_EnvTS_VertexColour", MATS + "/TorqueShed", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    vmi.set_editor_property("parent", vcol)
    eal.save_loaded_asset(vmi)
    log("%d FredDibnah slot materials (%d patterns), %d torque-shed prop materials" % (len(out), len(textures), len(ts)))
    return out, ts, vmi, smi


# --- Meshes -------------------------------------------------------------------------------------

def import_mesh(path, dest, name):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    asset_tools.import_asset_tasks([t])
    mesh = None
    for p in list(t.get_editor_property("imported_object_paths") or []) + list(eal.list_assets(dest, recursive=False)):
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh) and (mesh is None or a.get_name() == name):
            mesh = a
    if mesh is None:
        raise RuntimeError("no static mesh imported from " + path)
    want = dest + "/" + name
    if mesh.get_path_name().split(".")[0] != want:
        # Some importer versions name the mesh after the glTF node: give it its fixed name.
        eal.rename_asset(mesh.get_path_name().split(".")[0], want)
        mesh = unreal.load_asset(want)
    # The importer makes its own materials and textures from the glTF beside the mesh: ours replace them.
    for p in eal.list_assets(dest, recursive=True):
        a = unreal.load_asset(p)
        if isinstance(a, (unreal.MaterialInterface, unreal.Texture)) and not p.startswith(MATS):
            eal.delete_asset(p.split(".")[0])
    return mesh


def nanite(mesh, on):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if bool(ns.get_editor_property("enabled")) == on:
            return
        ns.set_editor_property("enabled", on)
        try:
            sms.set_nanite_settings(mesh, ns, True)
        except Exception:
            mesh.set_editor_property("nanite_settings", ns)
            mesh.modify()
            getattr(mesh, "post_edit_change", lambda: None)()  # (UE 5.8: no longer on StaticMesh)
    except Exception as e:
        warn("%s: couldn't set Nanite %s (%s)" % (mesh.get_name(), on, e))


def lods(mesh, tris):
    """Three reduced LODs for a mesh Nanite can't draw (a see-through slot)."""
    if tris <= 1000 or sms.get_lod_count(mesh) >= 3:
        return
    opts = unreal.EditorScriptingMeshReductionOptions()
    opts.set_editor_property("auto_compute_lod_screen_size", True)
    opts.set_editor_property("reduction_settings", [
        unreal.EditorScriptingMeshReductionSettings(1.0, 1.0),
        unreal.EditorScriptingMeshReductionSettings(0.5, 0.4),
        unreal.EditorScriptingMeshReductionSettings(0.2, 0.15),
    ])
    sms.set_lods(mesh, opts)


def collision(mesh, physics, size_m):
    bs = mesh.get_editor_property("body_setup")
    if physics == "static":
        if bs is None:
            sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
            bs = mesh.get_editor_property("body_setup")
        if bs and bs.get_editor_property("collision_trace_flag") != unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            mesh.modify()
            getattr(mesh, "post_edit_change", lambda: None)()  # (UE 5.8: no longer on StaticMesh)
        return
    # Chaos simulates convex hulls: a few for a small prop, more for a big awkward one (a tractor).
    if sms.get_convex_collision_count(mesh) == 0:
        hulls = 4 if max(size_m) < 1.5 else 8 if max(size_m) < 4.0 else 12
        if not sms.set_convex_decomposition_collisions(mesh, hulls, 16, 100000):
            sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
        bs = mesh.get_editor_property("body_setup")
        if bs:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)


def give_materials(mesh, by_slot, fallback=None):
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        name = str(s.get_editor_property("material_slot_name"))
        mi = by_slot.get(name)
        if mi is None:   # importers sometimes suffix slot names (stone_a98_001, MI_stone_a98...)
            for key in sorted(by_slot, key=len, reverse=True):
                if key in name:
                    mi = by_slot[key]
                    break
        mi = mi or fallback
        if mi is None:
            warn("%s: slot %s has no material" % (mesh.get_name(), name))
            continue
        mesh.set_material(i, mi)


def tag(mesh, pid, p):
    eal.set_metadata_tag(mesh, "DeadIron.Id", pid)
    eal.set_metadata_tag(mesh, "DeadIron.MassKg", "%.3f" % p["mass_kg"])
    eal.set_metadata_tag(mesh, "DeadIron.Physics", p["physics"])
    eal.set_metadata_tag(mesh, "DeadIron.Label", p["label"])


def fd_path(pid, p):
    return "%s/FredDibnah/%s/%s" % (DEST, p["category"], p["asset"])


def run(args):
    mats, ts_mats, vmi, smi = materials()
    props = json.load(open(os.path.join(FD, "env_props.json")))["props"]
    every = "all" in args
    only_ts = "torqueshed" in args
    prefixes = [a for a in args if a not in ("all", "torqueshed")]
    done = bad = 0
    if not only_ts:
        for pid, p in props.items():
            path = fd_path(pid, p)
            picked = any(pid.startswith(x) for x in prefixes)
            if prefixes and not picked:
                continue
            fresh = every or picked or not eal.does_asset_exist(path)
            try:
                if fresh:
                    mesh = import_mesh(os.path.join(ROOT, p["file"]), path.rsplit("/", 1)[0], p["asset"])
                else:
                    mesh = unreal.load_asset(path)
                give_materials(mesh, mats)
                nanite(mesh, p["nanite"])
                if not p["nanite"]:
                    lods(mesh, p["tris"])
                collision(mesh, p["physics"], p["size_m"])
                tag(mesh, pid, p)
                eal.save_loaded_asset(mesh)
                done += 1
            except Exception as e:
                warn("%s: %s" % (pid, e))
                bad += 1
    if only_ts or every or not prefixes:
        for set_name, (folder, nan) in TS_SETS.items():
            src = os.path.join(TS, folder)
            if not os.path.isdir(src):
                continue
            for f in sorted(os.listdir(src)):
                if not f.endswith(".glb"):
                    continue
                stem = os.path.splitext(f)[0]
                name = stem if stem.startswith("SM_") else "SM_" + stem
                dest = "%s/TorqueShed/%s" % (DEST, set_name)
                try:
                    if every or only_ts or not eal.does_asset_exist(dest + "/" + name):
                        mesh = import_mesh(os.path.join(src, f), dest, name)
                    else:
                        mesh = unreal.load_asset(dest + "/" + name)
                    if set_name == "Props":
                        give_materials(mesh, ts_mats)
                    elif set_name in ("Walls", "Ford") or stem.startswith("scars_"):
                        give_materials(mesh, {}, smi)   # vertex colour is stone masks
                    else:
                        give_materials(mesh, {}, vmi)   # vertex colour is the colour
                    nanite(mesh, nan)
                    if set_name in ("Walls", "Far", "Ford"):
                        collision(mesh, "static", [1, 1, 1])
                    eal.save_loaded_asset(mesh)
                    done += 1
                except Exception as e:
                    warn("%s/%s: %s" % (set_name, f, e))
                    bad += 1
    log("%d meshes ready, %d failed" % (done, bad))


run(sys.argv[1:])
