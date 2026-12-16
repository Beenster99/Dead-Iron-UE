"""Fits out the sheds with real models: imports every prop placed.json uses, gives the grey-box barn real
walls, roof, floor and yard, places the props and the barn's lights, and saves the level. Run in the
editor on the PC after the level builders (Tools/ue_build_yard.py, and the estate's), before packaging:

    UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="G:\\Dev\\Dead-Iron-UE\\Tools\\shed\\ue_shed.py" -unattended
    ... ue_shed.py all          re-import every prop, not only the new ones

Hands off: it fetches the CC0 Poly Haven scans it needs itself (Tools/shed/fetch_shed.py, into
build/shed, about 430 MB the first time), and ends with one line, "[DeadIron] shed: PASS ..." or
"[DeadIron] shed: FAILED: <why>". Safe to run again: it takes out what it placed last time first.
Docs/Shed.md has the whole story.

Where things land (all cooked: Config/DefaultGame.ini cooks /Game/Shed, and the levels use them):
  /Game/Shed/Props/<id>/SM_<id>   every prop: torque-shed-ue's Blender props (Data/Env/TorqueShed/Props),
                                   ours (Data/Shed/Models) and Poly Haven's (build/shed)
  /Game/Shed/Materials/           M_PropMaster and friends, after torque-shed-ue's Tools/ue_import_props.py:
                                   one MI_Prop_<key> per materials.json key, tint x the scanned surface;
                                   M_ShedSurface and MI_Skin_<name> for the barn's blocks (skins.json)

The materials, mesh import and the importer's frame are torque-shed-ue's (Tools/ue_import_props.py at
commit 456b80e), which builds the same props on the same PC with UE 5.8.
"""
import hashlib
import json
import math
import os
import sys

import unreal

ROOT = os.path.abspath(unreal.Paths.project_dir())
HERE = os.path.join(ROOT, "Tools", "shed")
sys.path.insert(0, HERE)
import fetch_shed  # noqa: E402
import gltf_flatten  # noqa: E402

TS = os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props")
SHED = os.path.join(ROOT, "Data", "Shed")
FETCHED = os.path.join(ROOT, "build", "shed")
DEST = "/Game/Shed/Props"
MATS = "/Game/Shed/Materials"
# Glass (glass_master): its tint is darkened by GLASS_BODY and its opacity thinned by GLASS_SEE.
GLASS_BODY = 0.25
GLASS_SEE = 0.45
TAG = "DIShed"
CUBE = "/Engine/BasicShapes/Cube"
# The Yard map's own concrete pad stands this proud of its field (Tools/ue_build_yard.py), over the whole
# frontage: the hardstanding, laid flush with the estate's yard (z 0), was buried 3 cm under it there
# (build 28: upgrades:hardstanding met the pad first). On the Yard it is laid flush with the pad instead.
YARD_PAD_TOP = 5.0

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

problems = []


def log(msg):
    unreal.log("[DeadIron] shed: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] shed: " + msg)


def problem(msg):
    problems.append(msg)
    unreal.log_error("[DeadIron] shed: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001 - an engine version without it
        warn("couldn't set %s: %s" % (prop, e))
        return False

def fit_fixture(lc, fixture, lumens):
    """(Q2) Makes a light a real fitting (Data/Lights/photometry.json, Docs/Lighting.md 'Lamps'): its IES profile
    /Game/Lights/IES/IES_<fixture> (Tools/lights/ue_import_ies.py) with 'use IES brightness' scaled to its lumens
    (real candela), its colour temperature, size and reach, its shadow (ray traced by MegaLights) and its light in
    the fog. Without the profile: the same peak candela, no beam shape (and a warning)."""
    with open(os.path.join(ROOT, "Data", "Lights", "photometry.json")) as f:
        fx = json.load(f)["fixtures"][fixture]
    with open(os.path.join(ROOT, "Data", "Lights", "IES", "index.json")) as f:
        ix = json.load(f)["fixtures"][fixture]
    scale = float(lumens) / float(fx["ratedLumens"])
    path = "/Game/Lights/IES/IES_" + fixture
    prof = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    try_set(lc, "intensity_units", unreal.LightUnits.CANDELAS)
    if prof:
        try_set(lc, "ies_texture", prof)
        try_set(lc, "use_ies_brightness", True)
        try_set(lc, "ies_brightness_scale", scale)
    else:
        unreal.log_warning("[DeadIron] shed: %s isn't imported (run Tools/lights/ue_import_ies.py first): no beam shape" % path)
        try_set(lc, "use_ies_brightness", False)
    try_set(lc, "intensity", float(ix["peakCd"]) * scale)
    try_set(lc, "use_temperature", True)
    try_set(lc, "temperature", float(fx["tempK"]))
    try_set(lc, "source_radius", float(fx["sourceRadiusCm"]))
    try_set(lc, "source_length", float(fx.get("sourceLengthCm", 0.0)))
    try_set(lc, "attenuation_radius", float(fx["reachCm"]))
    if isinstance(lc, unreal.SpotLightComponent):
        outer = max(2.0, min(80.0, float(ix["spreadDeg"]) + 3.0))
        try_set(lc, "outer_cone_angle", outer)
        try_set(lc, "inner_cone_angle", outer * 0.96)
    try_set(lc, "cast_shadows", True)
    try_set(lc, "cast_volumetric_shadow", True)
    try_set(lc, "volumetric_scattering_intensity", float(fx.get("fogScatter", 1.0)))
    return prof is not None



# --- Materials (torque-shed-ue's) -------------------------------------------------------------------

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
    """Every master may be drawn as Nanite and instanced; without the flags a packaged game shows the checker."""
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)


_LINEAR_WHITE = []


def linear_white(white):
    # Made once per run: both masters use it, and remaking it would leave the first one's sampler empty.
    if _LINEAR_WHITE:
        return _LINEAR_WHITE[0]
    path = MATS + "/T_PropLinearWhite"
    if eal.does_asset_exist(path):
        tex = unreal.load_asset(path)
        if tex:
            _LINEAR_WHITE.append(tex)
            return tex
    tex = eal.duplicate_asset("/Engine/EngineResources/WhiteSquareTexture", path)
    if not tex:
        warn("couldn't make %s" % path)
        return white
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    eal.save_loaded_asset(tex)
    _LINEAR_WHITE.append(tex)
    return tex


def master():
    """M_PropMaster: Tint x (the scan's light and shade, by Detail), Rough x (the scan's roughness, by
    Detail), Metal, the scan's normal, Glow x Tint as light; UVs (metres) x Tile."""
    m = new_asset("M_PropMaster", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1600, 0)
    tile = expr(m, unreal.MaterialExpressionScalarParameter, -1600, 120, parameter_name="Tile", default_value=1.0)
    uvs = expr(m, unreal.MaterialExpressionMultiply, -1400, 0)
    link(uv, "", uvs, "A")
    link(tile, "", uvs, "B")
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1200, -300, parameter_name="ScanColor", texture=white)
    rgh = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 200, parameter_name="ScanRough", texture=linear_white(white),
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 600, parameter_name="ScanNormal", texture=flatn,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    for t in (col, rgh, nrm):
        link(uvs, "", t, "UVs")
    detail = expr(m, unreal.MaterialExpressionScalarParameter, -1200, -450, parameter_name="Detail", default_value=0.6)
    gain = expr(m, unreal.MaterialExpressionScalarParameter, -1200, -550, parameter_name="ScanGain", default_value=2.0)
    lum = expr(m, unreal.MaterialExpressionDotProduct, -900, -300)
    w = expr(m, unreal.MaterialExpressionConstant3Vector, -1100, -150, constant=unreal.LinearColor(0.3, 0.59, 0.11, 1.0))
    link(col, "RGB", lum, "A")
    link(w, "", lum, "B")
    lg = expr(m, unreal.MaterialExpressionMultiply, -750, -300)
    link(lum, "", lg, "A")
    link(gain, "", lg, "B")
    ld = expr(m, unreal.MaterialExpressionLinearInterpolate, -600, -300, const_a=1.0)
    link(lg, "", ld, "B")
    link(detail, "", ld, "Alpha")
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -600, -500, parameter_name="Tint", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    base = expr(m, unreal.MaterialExpressionMultiply, -350, -350)
    link(tint, "", base, "A")
    link(ld, "", base, "B")
    true_c = expr(m, unreal.MaterialExpressionMultiply, -350, -650)
    link(tint, "", true_c, "A")
    link(col, "RGB", true_c, "B")
    true_amt = expr(m, unreal.MaterialExpressionScalarParameter, -350, -750, parameter_name="TrueColour", default_value=0.0)
    picked = expr(m, unreal.MaterialExpressionLinearInterpolate, -150, -450)
    link(base, "", picked, "A")
    link(true_c, "", picked, "B")
    link(true_amt, "", picked, "Alpha")
    mel.connect_material_property(picked, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r2 = expr(m, unreal.MaterialExpressionMultiply, -900, 200, const_b=2.0)
    link(rgh, "R", r2, "A")
    rd = expr(m, unreal.MaterialExpressionLinearInterpolate, -700, 200, const_a=1.0)
    link(r2, "", rd, "B")
    link(detail, "", rd, "Alpha")
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -700, 350, parameter_name="Rough", default_value=0.5)
    rm = expr(m, unreal.MaterialExpressionMultiply, -500, 200)
    link(rough, "", rm, "A")
    link(rd, "", rm, "B")
    rc = expr(m, unreal.MaterialExpressionClamp, -350, 200, min_default=0.03, max_default=1.0)
    link(rm, "", rc, "")
    mel.connect_material_property(rc, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = expr(m, unreal.MaterialExpressionScalarParameter, -350, 400, parameter_name="Metal", default_value=0.0)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    fl = expr(m, unreal.MaterialExpressionLinearInterpolate, -700, 600, const_b=0.0)
    flat_v = expr(m, unreal.MaterialExpressionConstant3Vector, -900, 750, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    link(flat_v, "", fl, "A")
    link(nrm, "RGB", fl, "B")
    link(detail, "", fl, "Alpha")
    mel.connect_material_property(fl, "", unreal.MaterialProperty.MP_NORMAL)
    glow = expr(m, unreal.MaterialExpressionScalarParameter, -350, 550, parameter_name="Glow", default_value=0.0)
    em = expr(m, unreal.MaterialExpressionMultiply, -200, 550)
    link(tint, "", em, "A")
    link(glow, "", em, "B")
    mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def plain_master():
    m = new_asset("M_PropPlain", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -500, -100, parameter_name="Tint", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -500, 100, parameter_name="Rough", default_value=0.5)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = expr(m, unreal.MaterialExpressionScalarParameter, -500, 250, parameter_name="Metal", default_value=0.0)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    glow = expr(m, unreal.MaterialExpressionScalarParameter, -500, 400, parameter_name="Glow", default_value=0.0)
    em = expr(m, unreal.MaterialExpressionMultiply, -250, 400)
    link(tint, "", em, "A")
    link(glow, "", em, "B")
    mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def glass_master():
    m = new_asset("M_PropGlass", MATS, unreal.Material, unreal.MaterialFactoryNew())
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
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -500, 150, parameter_name="Rough", default_value=0.03)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    op = expr(m, unreal.MaterialExpressionScalarParameter, -500, 300, parameter_name="Opacity", default_value=0.25)
    see = expr(m, unreal.MaterialExpressionMultiply, -300, 300, const_b=GLASS_SEE)
    link(op, "", see, "A")
    mel.connect_material_property(see, "", unreal.MaterialProperty.MP_OPACITY)
    spec = expr(m, unreal.MaterialExpressionConstant, -500, 400, r=1.0)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def printed_master():
    """A printed atlas (labels): row Courier of Rows, unit UVs over the face."""
    m = new_asset("M_PropPrinted", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    u = expr(m, unreal.MaterialExpressionComponentMask, -1000, -100, r=True, g=False, b=False, a=False)
    v = expr(m, unreal.MaterialExpressionComponentMask, -1000, 100, r=False, g=True, b=False, a=False)
    link(uv, "", u, "")
    link(uv, "", v, "")
    row = expr(m, unreal.MaterialExpressionScalarParameter, -1000, 250, parameter_name="Courier", default_value=0.0)
    rows = expr(m, unreal.MaterialExpressionScalarParameter, -1000, 350, parameter_name="Rows", default_value=8.0)
    add = expr(m, unreal.MaterialExpressionAdd, -800, 150)
    link(v, "", add, "A")
    link(row, "", add, "B")
    div = expr(m, unreal.MaterialExpressionDivide, -650, 150)
    link(add, "", div, "A")
    link(rows, "", div, "B")
    uv2 = expr(m, unreal.MaterialExpressionAppendVector, -500, 0)
    link(u, "", uv2, "A")
    link(div, "", uv2, "B")
    tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -300, 0, parameter_name="Atlas",
               texture=unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    link(uv2, "", tex, "UVs")
    mel.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionScalarParameter, -300, 250, parameter_name="Rough", default_value=0.55)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def import_texture(path, dest, name, normal=False, srgb=True):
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
    tex.set_editor_property("srgb", srgb and not normal)
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        try_set(tex, "flip_green_channel", True)   # Poly Haven's nor_gl is OpenGL's
    eal.save_loaded_asset(tex)
    return tex


def scan(sid):
    """{color, rough, normal} textures of one scanned surface: kept in git (torque-shed's drawn two) or
    fetched (build/shed/_tex). Empty when it isn't here."""
    kept = os.path.join(TS, "Scans", sid)
    folder = kept if os.path.isdir(kept) else os.path.join(FETCHED, "_tex", sid)
    dest = MATS + "/Scans/" + sid
    maps = {}
    for name in ("color", "rough", "normal"):
        asset = "%s/T_%s_%s" % (dest, sid, name)
        f = os.path.join(folder, name + ".jpg")
        have = unreal.load_asset(asset) if eal.does_asset_exist(asset) else None
        # (A scan imported at 2k before the 4k fetch (8 Dec 2026) is imported again from the 4k file.)
        if have and (not os.path.exists(f) or kept == folder or have.blueprint_get_size_x() >= 4096):
            maps[name] = have
        elif os.path.exists(f):
            maps[name] = import_texture(f, dest, "T_%s_%s" % (sid, name), normal=name == "normal", srgb=name == "color")
    return maps if all(maps.get(n) for n in ("color", "rough", "normal")) else {}


def prop_materials(spec):
    """MI_Prop_<key> for every key in torque-shed's materials.json."""
    m_master, m_plain, m_glass, m_printed = master(), plain_master(), glass_master(), printed_master()
    out, plain = {}, []
    for key, s in spec["materials"].items():
        glass = s["base"] == "glass"
        mi = new_asset("MI_Prop_" + key, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if s["base"] == "printed":
            mi.set_editor_property("parent", m_printed)
            f = os.path.join(TS, "Textures", os.path.basename(s.get("texture", "")))
            tex = import_texture(f, MATS + "/Printed", "T_" + os.path.splitext(os.path.basename(f))[0]) if os.path.isfile(f) else None
            if tex:
                mel.set_material_instance_texture_parameter_value(mi, "Atlas", tex)
            else:
                warn("printed %s: no %s" % (key, f))
            mel.set_material_instance_scalar_parameter_value(mi, "Rows", float(s.get("rows", 1)))
            mel.set_material_instance_scalar_parameter_value(mi, "Rough", s.get("rough", 0.55))
            eal.save_loaded_asset(mi)
            out[key] = mi
            continue
        sid = s.get("scan") or spec["scans"].get(s["base"])
        maps = {} if glass or s["base"] == "emissive" or not sid else scan(sid)
        if not maps and not glass and s["base"] != "emissive" and sid:
            plain.append(key)
        mi.set_editor_property("parent", m_glass if glass else (m_master if maps else m_plain))
        c = s.get("tint", [0.5, 0.5, 0.5])
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(c[0], c[1], c[2], 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Rough", s.get("rough", 0.5))
        if glass:
            mel.set_material_instance_scalar_parameter_value(mi, "Opacity", s.get("opacity", 0.25))
        else:
            mel.set_material_instance_scalar_parameter_value(mi, "Metal", s.get("metal", 0.0))
            mel.set_material_instance_scalar_parameter_value(mi, "Tile", s.get("tile", 1.0))
            if s.get("emissive"):
                mel.set_material_instance_scalar_parameter_value(mi, "Glow", s["emissive"])
            if maps:
                for k, param in (("true", "TrueColour"), ("detail", "Detail")):
                    if k in s:
                        mel.set_material_instance_scalar_parameter_value(mi, param, float(s[k]))
                for name, param in (("color", "ScanColor"), ("rough", "ScanRough"), ("normal", "ScanNormal")):
                    mel.set_material_instance_texture_parameter_value(mi, param, maps[name])
        eal.save_loaded_asset(mi)
        out[key] = mi
    log("%d prop materials%s" % (len(out), "; plain colour (scan missing): " + ", ".join(plain) if plain else ""))
    return out


# --- The barn's skins: a scan laid by world position -------------------------------------------------

# Box projection by the face's main axis (the blocks are engine cubes, every face axis-aligned): walls
# get (along, -up) so a scan stands upright, floors and roofs (x, y). Size is the scan's width in cm.
SURF_UV = """
float3 n = abs(N);
float2 uv = (n.z >= n.x && n.z >= n.y) ? P.xy : ((n.x >= n.y) ? float2(P.y, -P.z) : float2(P.x, -P.z));
return uv / max(Size, 1.0);
"""
# The scan's tangent-space normal turned into world space for that face (the material takes world normals).
# Tex comes from a Normal sampler (the scans are TC_NORMALMAP), already in -1..1.
SURF_NORMAL = """
float3 t = Tex;
float3 n = abs(N);
float3 w;
if (n.z >= n.x && n.z >= n.y) w = float3(t.x, -t.y, t.z * sign(N.z));
else if (n.x >= n.y) w = float3(t.z * sign(N.x), t.x, t.y);
else w = float3(t.x, t.z * sign(N.y), t.y);
return normalize(w);
"""


def custom(m, x, y, code, inputs, out=None):
    c = mel.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    ins = []
    for name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def surface_master():
    """M_ShedSurface: an upper and a lower scan (below world height LowerTop cm), each laid by world
    position at its real size, tinted; world-space normals."""
    m = new_asset("M_ShedSurface", MATS, unreal.Material, unreal.MaterialFactoryNew())
    usage(m)
    try_set(m, "tangent_space_normal", False)
    wpos = expr(m, unreal.MaterialExpressionWorldPosition, -2200, 0)
    wn = expr(m, unreal.MaterialExpressionVertexNormalWS, -2200, 200)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flatn = unreal.load_asset("/Engine/EngineMaterials/FlatNormal") or unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    lin = linear_white(white)
    sets = []
    for k, (prefix, y0) in enumerate((("", -600), ("Lower", 900))):
        size = expr(m, unreal.MaterialExpressionScalarParameter, -2000, y0 + 300, parameter_name=prefix + "Size", default_value=200.0)
        uvn = custom(m, -1800, y0, SURF_UV, ("P", "N", "Size"))
        link(wpos, "", uvn, "P")
        link(wn, "", uvn, "N")
        link(size, "", uvn, "Size")
        col = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1500, y0, parameter_name=prefix + "Color", texture=white)
        rgh = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1500, y0 + 250, parameter_name=prefix + "Rough", texture=lin,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1500, y0 + 500, parameter_name=prefix + "Normal", texture=flatn,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        for t in (col, rgh, nrm):
            link(uvn, "", t, "UVs")
        tint = expr(m, unreal.MaterialExpressionVectorParameter, -1300, y0 - 150, parameter_name=prefix + "Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
        c = expr(m, unreal.MaterialExpressionMultiply, -1100, y0)
        link(col, "RGB", c, "A")
        link(tint, "", c, "B")
        rmul = expr(m, unreal.MaterialExpressionScalarParameter, -1300, y0 + 250, parameter_name=prefix + "RoughScale", default_value=1.0)
        r = expr(m, unreal.MaterialExpressionMultiply, -1100, y0 + 250)
        link(rgh, "R", r, "A")
        link(rmul, "", r, "B")
        wnorm = custom(m, -1100, y0 + 500, SURF_NORMAL, ("Tex", "N"), unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        link(nrm, "RGB", wnorm, "Tex")
        link(wn, "", wnorm, "N")
        sets.append((c, r, wnorm))
    # Below LowerTop (cm, world z) the lower scan, if LowerOn is 1.
    z = expr(m, unreal.MaterialExpressionComponentMask, -1000, 1600, r=False, g=False, b=True, a=False)
    link(wpos, "", z, "")
    top = expr(m, unreal.MaterialExpressionScalarParameter, -1000, 1700, parameter_name="LowerTop", default_value=-100000.0)
    below = expr(m, unreal.MaterialExpressionSubtract, -850, 1650)
    link(top, "", below, "A")
    link(z, "", below, "B")
    step = expr(m, unreal.MaterialExpressionSaturate, -700, 1650)
    hard = expr(m, unreal.MaterialExpressionMultiply, -775, 1650, const_b=1.0)
    link(below, "", hard, "A")
    link(hard, "", step, "")
    for (u, l), prop in zip(zip(sets[0], sets[1]), (unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_ROUGHNESS, unreal.MaterialProperty.MP_NORMAL)):
        mix = expr(m, unreal.MaterialExpressionLinearInterpolate, -400, 0)
        link(u, "", mix, "A")
        link(l, "", mix, "B")
        link(step, "", mix, "Alpha")
        mel.connect_material_property(mix, "", prop)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def skin_materials():
    spec = json.load(open(os.path.join(SHED, "skins.json")))["skins"]
    parent = surface_master()
    out = {}
    for name, s in spec.items():
        mi = new_asset("MI_Skin_" + name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", parent)
        ok = True
        for prefix, part in (("", s), ("Lower", s.get("lower"))):
            if not part:
                continue
            maps = scan(part["texture"])
            if not maps:
                problem("skin %s: scan %s isn't here (fetch failed?)" % (name, part["texture"]))
                ok = False
                continue
            for k, param in (("color", "Color"), ("rough", "Rough"), ("normal", "Normal")):
                mel.set_material_instance_texture_parameter_value(mi, prefix + param, maps[k])
            mel.set_material_instance_scalar_parameter_value(mi, prefix + "Size", 100.0 * float(part["size"]))
            t = part.get("tint", [1, 1, 1])
            mel.set_material_instance_vector_parameter_value(mi, prefix + "Tint", unreal.LinearColor(t[0], t[1], t[2], 1.0))
            mel.set_material_instance_scalar_parameter_value(mi, prefix + "RoughScale", float(part.get("rough", 1.0)))
        if s.get("lower"):
            mel.set_material_instance_scalar_parameter_value(mi, "LowerTop", float(s["lower"]["top"]))
        eal.save_loaded_asset(mi)
        if ok:
            out[name] = mi
    log("%d skins" % len(out))
    return out


# --- Meshes ------------------------------------------------------------------------------------------

def mesh_path(pid):
    return "%s/%s/SM_%s" % (DEST, pid, pid)


def unskinned(path):
    """A glTF with skinned meshes imports as skeletal: write a static copy without the skin."""
    if not path.lower().endswith(".gltf"):
        return path
    with open(path) as f:
        g = json.load(f)
    if not g.get("skins"):
        return path
    g.pop("skins", None)
    g.pop("animations", None)
    for n in g.get("nodes", []):
        n.pop("skin", None)
    for m in g.get("meshes", []):
        for prim in m.get("primitives", []):
            attrs = prim.get("attributes", {})
            for k in [k for k in attrs if k.startswith("JOINTS_") or k.startswith("WEIGHTS_")]:
                del attrs[k]
    out = path[:-5] + "_static.gltf"
    with open(out, "w") as f:
        json.dump(g, f)
    return out


def static_only():
    """Interchange's options for a glTF that it would bring in as a skeletal mesh even without a skin
    (Poly Haven's rusted wheel rim does on UE 5.8): every mesh static, no animations."""
    try:
        p = unreal.InterchangeGenericAssetsPipeline()
        # (UE 5.8 keeps the mesh type on the common meshes properties, not the mesh pipeline.)
        try:
            p.get_editor_property("common_meshes_properties").set_editor_property(
                "force_all_mesh_as_type", unreal.InterchangeForceMeshType.IFMT_STATIC_MESH)
        except Exception:  # noqa: BLE001 - older engines: on the mesh pipeline
            mp = p.get_editor_property("mesh_pipeline")
            mp.set_editor_property("force_all_mesh_as_type", unreal.InterchangeForceMeshType.IFMT_STATIC_MESH)
        try:
            p.get_editor_property("mesh_pipeline").set_editor_property("import_skeletal_meshes", False)
        except Exception:  # noqa: BLE001
            pass
        try:
            p.get_editor_property("animation_pipeline").set_editor_property("import_animations", False)
        except Exception:  # noqa: BLE001 - only the mesh type matters
            pass
        stack = unreal.InterchangePipelineStackOverride()
        stack.add_pipeline(p)
        return stack
    except Exception as e:  # noqa: BLE001
        warn("couldn't make Interchange's static-only options: %s" % e)
        return None


# Bumped when the way a prop is imported changes, so the next run imports the scans again by itself.
# flat1: a model of several nodes comes in as one mesh (gltf_flatten.py), not just its first piece.
IMPORT_VERSION = "flat1"


def import_mesh(path, pid):
    dest = "%s/%s" % (DEST, pid)
    static = gltf_flatten.flatten(unskinned(path))   # one node, one mesh: one static mesh, not one per node
    if static != path and eal.does_directory_exist(dest):
        eal.delete_directory(dest)
    mesh = None
    for attempt in ("default", "static only"):
        options = None
        if attempt == "static only":
            options = static_only()
            if options is None:
                break
            warn("%s came in without a static mesh: importing it again as static only" % pid)
            if eal.does_directory_exist(dest):
                eal.delete_directory(dest)
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", static)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", "SM_" + pid)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        if options is not None:
            t.set_editor_property("options", options)
        asset_tools.import_asset_tasks([t])
        # The biggest static mesh it made, should a model still come in as several.
        best = 0.0
        for p in list(t.get_editor_property("imported_object_paths") or []) + list(eal.list_assets(dest, recursive=True)):
            a = unreal.load_asset(p)
            if isinstance(a, unreal.StaticMesh):
                b = a.get_bounding_box()
                size = (b.max.x - b.min.x) * (b.max.y - b.min.y) * (b.max.z - b.min.z)
                if mesh is None or size > best:
                    mesh, best = a, size
        if mesh is not None:
            break
    if mesh is None:
        raise RuntimeError("no static mesh imported from " + path)
    if mesh.get_path_name().split(".")[0] != mesh_path(pid):
        eal.rename_asset(mesh.get_path_name().split(".")[0], mesh_path(pid))
        mesh = unreal.load_asset(mesh_path(pid))
    return mesh


def nanite(mesh, pid, on):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if bool(ns.get_editor_property("enabled")) != on:
            ns.set_editor_property("enabled", on)
            try:
                sms.set_nanite_settings(mesh, ns, True)
            except Exception:
                mesh.set_editor_property("nanite_settings", ns)
                mesh.modify()
                getattr(mesh, "post_edit_change", lambda: None)()  # (UE 5.8: no longer on StaticMesh)
    except Exception as e:  # noqa: BLE001
        warn("%s: couldn't set Nanite %s (%s)" % (pid, on, e))
    if on:
        # The importer's own materials (Poly Haven's) need the Nanite usage flag, or they draw as the checker.
        for s in mesh.get_editor_property("static_materials"):
            m = s.get_editor_property("material_interface")
            base = m.get_base_material() if m else None
            if base and base.get_path_name().startswith("/Game/") and not base.get_path_name().startswith(MATS):
                try:
                    if not base.get_editor_property("used_with_nanite"):
                        base.set_editor_property("used_with_nanite", True)
                        mel.recompile_material(base)
                        eal.save_loaded_asset(base)
                except Exception as e:  # noqa: BLE001
                    warn("%s: no Nanite usage on %s (%s)" % (pid, base.get_name(), e))


def translucent(mesh):
    for s in mesh.get_editor_property("static_materials"):
        m = s.get_editor_property("material_interface")
        base = m.get_base_material() if m else None
        try:
            if base and base.get_editor_property("blend_mode") == unreal.BlendMode.BLEND_TRANSLUCENT:
                return True
        except Exception:  # noqa: BLE001
            pass
    return False


# Shed gear that is a Chaos physics body when it lies on the floor (Data/Gear/gear.json, Docs/Physics.md):
# its mesh gets convex hulls round its real shape (a drum rolls, a tyre rolls, a bin tips) instead of one box.
def physics_props():
    try:
        kinds = json.load(open(os.path.join(ROOT, "Data", "Gear", "gear.json"), encoding="utf-8"))["kinds"]
    except Exception as e:  # noqa: BLE001
        warn("gear.json: %s" % e)
        return set()
    return {k for k, v in kinds.items() if v.get("physics", True)}


PHYSICS_PROPS = None
HULL_TAG = "hulls1"   # (bumped when the hulls' settings change, so every gear mesh gets them again)


def hulls(mesh, pid):
    """Convex decomposition: up to 12 hulls of 24 points each round the prop's shape (Chaos simulates hulls,
    not triangles). Done once a mesh (its metadata tag), as it takes a few seconds a prop."""
    if eal.get_metadata_tag(mesh, "DeadIron.Hulls") == HULL_TAG and sms.get_convex_collision_count(mesh) > 0:
        return
    try:
        sms.remove_collisions(mesh)
        ok = sms.set_convex_decomposition_collisions(mesh, 12, 24, 100000)
    except Exception as e:  # noqa: BLE001
        ok = False
        warn("%s: no convex hulls (%s): it keeps a box" % (pid, e))
    if not ok or sms.get_simple_collision_count(mesh) == 0:
        sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
        return
    bs = mesh.get_editor_property("body_setup")
    if bs and bs.get_editor_property("collision_trace_flag") != unreal.CollisionTraceFlag.CTF_USE_DEFAULT:
        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    eal.set_metadata_tag(mesh, "DeadIron.Hulls", HULL_TAG)
    log("%s: %d convex hulls for Chaos" % (pid, sms.get_convex_collision_count(mesh)))


def collision(mesh, pid, how):
    """'box': one simple box, 'complex': its own triangles; 'none' is per actor (the mesh keeps a box).
    Shed gear that simulates (physics_props) gets convex hulls instead (Docs/Physics.md)."""
    global PHYSICS_PROPS
    if PHYSICS_PROPS is None:
        PHYSICS_PROPS = physics_props()
    if pid in PHYSICS_PROPS and how != "complex":
        hulls(mesh, pid)
        return
    bs = mesh.get_editor_property("body_setup")
    if bs is None or (sms.get_simple_collision_count(mesh) == 0 and how != "complex"):
        sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
        bs = mesh.get_editor_property("body_setup")
    want = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if how == "complex" else unreal.CollisionTraceFlag.CTF_USE_DEFAULT
    if bs and bs.get_editor_property("collision_trace_flag") != want:
        bs.set_editor_property("collision_trace_flag", want)
        mesh.modify()
        getattr(mesh, "post_edit_change", lambda: None)()  # (UE 5.8: no longer on StaticMesh)


def give_materials(mesh, mats):
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        name = str(s.get_editor_property("material_slot_name"))
        mi = mats.get(name)
        if mi is None:
            for key in sorted(mats, key=len, reverse=True):
                if key in name:
                    mi = mats[key]
                    break
        if mi is None:
            problem("%s: slot %s has no prop material" % (mesh.get_name(), name))
            continue
        mesh.set_material(i, mi)


def slots_ok(mesh, pid):
    """Every slot has a material of the project's own: an empty one, or the engine's, draws as the checker."""
    bad = 0
    for s in mesh.get_editor_property("static_materials"):
        m = s.get_editor_property("material_interface")
        base = m.get_base_material() if m else None
        if base is None or base.get_path_name().startswith("/Engine/"):
            problem("%s: slot %s has %s: it would draw as the checker" % (pid, s.get_editor_property("material_slot_name"),
                                                                           base.get_path_name() if base else "no material"))
            bad += 1
    return bad == 0


def import_props(placed, force, mats):
    wanted = dict(placed["props"])
    # The importer's frame is read off two lopsided torque-shed props, placed or not.
    for pid in ("whiteboard", "bench_mobile"):
        wanted.setdefault(pid, {"set": "torqueshed", "file": "Data/Env/TorqueShed/Props/Blender/%s.glb" % pid})
    # The overhead hoist's moving parts and its remote: not placed, the game builds them (Hoist/, Docs/Hoist.md).
    for pid in ("hoist_trolley", "hoist_bridge", "hoist_hook", "hoist_link", "hoist_remote"):
        wanted.setdefault(pid, {"set": "shed", "file": "Data/Shed/Models/%s.glb" % pid})
    # The fourth wall's roller doors' slats: not placed, the game stacks them (Upgrades/DIRollerDoor).
    wanted.setdefault("roller_slat", {"set": "upgrades", "file": "Data/Upgrades/Models/roller_slat.glb"})
    # ...and the round barrel they wind on (Upgrades/DIRollerDoor's Drum, turned as they run).
    wanted.setdefault("roller_drum", {"set": "upgrades", "file": "Data/Upgrades/Models/roller_drum.glb"})
    # The notes pinned to the noticeboard and their pins: not placed, the game pins one for each live
    # contract (Contracts/DIContractPinboard, Docs/Contracts.md).
    for pid in ("note_sheet", "note_slip", "note_pin"):
        wanted.setdefault(pid, {"set": "shed", "file": "Data/Shed/Models/%s.glb" % pid})
    # The pressure washer's gun and lance: not placed, the game hands it out of the washer's holster
    # (Washer/ADIPressureWasher, Docs/Washer.md).
    wanted.setdefault("washer_lance", {"set": "washer", "file": "Data/Washer/Models/Parts/washer_lance.glb"})
    # The yard's scrap skip and Mr Hughes's skip lorry in pieces: not placed (the skip's spot is a marker), the game
    # stands the skip there and drives the lorry (Scrap/ADIScrapSkip, Docs/Scrap.md). Models: Tools/scrap/blender_scrap.py.
    for pid in ("scrap_skip", "scrap_chains", "skip_lorry", "skip_lorry_arms", "skip_lorry_leg", "skip_lorry_wheel",
                "skip_lorry_barrel", "skip_lorry_rod"):
        wanted.setdefault(pid, {"set": "scrap", "file": "Data/Scrap/Models/%s.glb" % pid})
    collide = {}
    # (The skip holds what is scrapped as real bodies, and the lorry is walked round: their own shapes.)
    collide["scrap_skip"] = "complex"
    collide["skip_lorry"] = "complex"
    for shed in placed["sheds"].values():
        for a in shed["actors"]:
            if not a["prop"]:
                continue   # (a marker: no mesh)
            c = a["collide"]
            if collide.get(a["prop"]) != "complex":
                collide[a["prop"]] = c if c != "none" else collide.get(a["prop"], "box")
    ready = {}
    for pid, p in sorted(wanted.items()):
        src = os.path.join(ROOT, p["file"])
        try:
            stale = eal.does_asset_exist(mesh_path(pid)) and p["set"] == "polyhaven" and \
                eal.get_metadata_tag(unreal.load_asset(mesh_path(pid)), "DeadIron.Import") != IMPORT_VERSION
            # Our own props (every set but the Poly Haven scans: the pressure washer, the shed's own models, the
            # fault-finding board, the shop's and the upgrades') come in again whenever their file changes, by its
            # hash. (Until 2026-12-01 only the washer and the shed's did: 0.8.0 kept the old 1.5 m fault board's
            # mesh and drew the new 2.4 m chart over it.)
            src_hash = None
            if p["set"] != "polyhaven" and os.path.exists(src):
                src_hash = hashlib.sha1(open(src, "rb").read()).hexdigest()
                stale = stale or (eal.does_asset_exist(mesh_path(pid)) and
                                  eal.get_metadata_tag(unreal.load_asset(mesh_path(pid)), "DeadIron.Source") != src_hash)
            if force or stale or not eal.does_asset_exist(mesh_path(pid)):
                if not os.path.exists(src):
                    problem("%s: %s isn't here%s" % (pid, p["file"], " (the Poly Haven fetch failed?)" if p["set"] == "polyhaven" else ""))
                    continue
                mesh = import_mesh(src, pid)
            else:
                mesh = unreal.load_asset(mesh_path(pid))
            if p["set"] != "polyhaven":
                give_materials(mesh, mats)
            # Nanite for every opaque prop (the scans are tens of thousands of triangles); torque-shed's
            # props with glass stay plain meshes (Nanite can't draw see-through).
            nanite(mesh, pid, not translucent(mesh))
            collision(mesh, pid, collide.get(pid, "box"))
            eal.set_metadata_tag(mesh, "DeadIron.Id", pid)
            eal.set_metadata_tag(mesh, "DeadIron.Import", IMPORT_VERSION)
            if src_hash:
                eal.set_metadata_tag(mesh, "DeadIron.Source", src_hash)
            eal.save_loaded_asset(mesh)
            if slots_ok(mesh, pid):
                ready[pid] = mesh
        except Exception as e:  # noqa: BLE001
            problem("%s: %s" % (pid, e))
    log("%d of %d props ready in %s" % (len(ready), len(wanted), DEST))
    return ready


def importer_frame(ready):
    """(extra yaw, mirror x) so a prop's right (+x, its own frame) lands on Unreal +x and its front (+z)
    on +y at yaw 0, read off the whiteboard (all in front of its wall) and the mobile bench (its handle
    out on its right). torque-shed-ue's."""
    def lopsided(pid, thin):
        if pid not in ready:
            return None
        b = ready[pid].get_bounding_box()
        lo, hi = (b.min.x, b.min.y), (b.max.x, b.max.y)
        axes = []
        for k in (0, 1):
            ext = hi[k] - lo[k]
            sign = 1.0 if hi[k] > -lo[k] else -1.0
            axes.append((ext, k, sign))
        ext, k, sign = (min if thin else max)(axes)
        v = [0.0, 0.0]
        v[k] = sign
        return v
    front = lopsided("whiteboard", True)
    right = lopsided("bench_mobile", False)
    if not front or not right or abs(front[0] * right[0] + front[1] * right[1]) > 0.5:
        warn("couldn't read the importer's frame: assuming front +y, right +x")
        return 0.0, False
    mirror = right[0] * front[1] - right[1] * front[0] < 0.0
    if mirror:
        right, front = [-right[0], right[1]], [-front[0], front[1]]
    alpha = math.degrees(math.atan2(right[1], right[0]))
    log("importer frame: right %s, front %s -> yaw %+.0f%s" % (right, front, -alpha, ", mirrored" if mirror else ""))
    return -alpha, mirror


# --- Dressing a level --------------------------------------------------------------------------------

def tag(actor, name):
    tags = list(actor.get_editor_property("tags") or [])
    if unreal.Name(name) not in tags:
        tags.append(unreal.Name(name))
        actor.set_editor_property("tags", tags)


def has_tag(actor, name):
    return unreal.Name(name) in list(actor.get_editor_property("tags") or [])


def anchor_of(shed, level):
    """(origin cm, yaw) of the shed's frame: the level's own, or its anchor's (the estate's barn).
    The anchor is where the map placed it (Data/Maps/Estate/sites.json, 'sites_id': sim x, z, y in metres
    to Unreal cm, and its yaw), the frame make_sites.py lays the barn's own glb x and z in on Unreal x
    and y. That works on a World Partition level whose barn isn't loaded in the editor; the actor's
    rotation would also carry the importer's frame, which the shed's props bring with them. Without a
    sites_id, the actor labelled 'label' is the anchor."""
    a = shed.get("anchor")
    if not a:
        return unreal.Vector(0, 0, 0), 0.0
    act = next((x for x in level if x.get_actor_label() == a.get("label")), None)
    sid = a.get("sites_id")
    if sid:
        path = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Data", "Maps", "Estate", "sites.json")
        hits = [i for i in json.load(open(path))["items"] if i["id"] == sid] if os.path.exists(path) else []
        if not hits:
            return None, None
        it = hits[0]
        origin = unreal.Vector(it["x"] * 100.0, it["z"] * 100.0, it["y"] * 100.0)
        if act is not None and (act.get_actor_location() - origin).length() > 1.0:
            warn("%s stands at %s, sites.json says %s: dressing it where sites.json says" % (a["label"], act.get_actor_location(), origin))
        return origin, float(it["yaw"]) + float(a.get("yaw", 0.0))
    if act is None:
        return None, None
    return act.get_actor_location(), act.get_actor_rotation().yaw + float(a.get("yaw", 0.0))


_SHELL_SKINS = {}


def shell_skin(skin, shed_name, ground_z, skins):
    """The skin for a shell block: skins.json's, or for one with a lower scan (the blockwork dado, below a
    world height), MI_Skin_<skin>_<shed>: the same with its LowerTop raised to this shed's ground (the
    yard's tops are over the Yard map's ground at z 0)."""
    s = json.load(open(os.path.join(SHED, "skins.json")))["skins"].get(skin, {})
    base = skins.get(skin)
    if base is None or not s.get("lower") or abs(ground_z) < 0.5:
        return base
    # Reused, not made afresh per block: new_asset deletes the old one, and every block already given it
    # was left on no material (the engine's grid: the packaged props test's checker).
    path = MATS + "/MI_Skin_%s_%s" % (skin, shed_name)
    if path in _SHELL_SKINS:
        return _SHELL_SKINS[path]
    mi = new_asset("MI_Skin_%s_%s" % (skin, shed_name), MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if mi is None and eal.does_asset_exist(path):
        mi = unreal.load_asset(path)
    _SHELL_SKINS[path] = mi
    mi.set_editor_property("parent", base)
    mel.set_material_instance_scalar_parameter_value(mi, "LowerTop", ground_z + float(s["lower"]["top"]))
    eal.save_loaded_asset(mi)
    return mi


def mobility_of(shed):
    """Static, but movable in a shed the game moves at load (rig_tag: a baked map's, carried to its yard)."""
    return unreal.ComponentMobility.MOVABLE if shed.get("rig_tag") else unreal.ComponentMobility.STATIC


def build_shell(name, shed, world, ayaw, ground_z, skins, blocks=None, folder="Shed/Shell", tags=()):
    """The shed's walls, roof and floor where no level builder made them (the estate's: the Yard map's
    barn again): engine cubes at 'centre', 'size' (cm, the shed's frame), skinned as the Yard's blocks.
    (Also the inspection pit's walls, floor and steps: blocks, with their own folder and tags.)"""
    cube = unreal.load_asset(CUBE)
    n = 0
    for b in (shed.get("shell", []) if blocks is None else blocks):
        a = actors_sub.spawn_actor_from_class(unreal.StaticMeshActor, world(*b["centre"]), unreal.Rotator(0.0, 0.0, ayaw))
        a.set_actor_label("Shed " + b["label"])
        a.set_folder_path(folder)
        tag(a, TAG)
        for t in tags:
            tag(a, t)
        try_set(a, "is_spatially_loaded", False)
        c = a.static_mesh_component
        c.set_static_mesh(cube)
        c.set_world_scale3d(unreal.Vector(*[v / 100.0 for v in b["size"]]))
        mat = shell_skin(b.get("skin", ""), name, ground_z, skins)
        if mat is None:
            problem("%s: no skin %s for %s" % (name, b.get("skin"), b["label"]))
        else:
            c.set_material(0, mat)
        c.set_editor_property("mobility", mobility_of(shed))
        c.set_collision_profile_name("BlockAll")
        n += 1
    return n


# --- The painted bays and the inspection pit (Tools/shed/bays.py, Docs/Shed.md "Painted bays and the pit") ---

PAINT_YELLOW = (0.80, 0.55, 0.04)   # (linear) traffic yellow, a little dulled by the floor's grime
HATCH_PERIOD = 20.0                 # cm: a yellow and a black stripe
PAINT_DEPTH = 1.0                   # cm the decal reaches above and below the floor (bays.PAINT_DEPTH)
# The paint's colour, worn by the floor's own scan, and for the pit's edge yellow and black stripes at 45
# degrees to the shed's walls, all from the floor's world position (so nothing stretches whatever a decal's
# size). Yaw is the shed's yaw on its map. RGB the colour, A how much paint is left.
PAINT_CODE = """
float a = radians(Yaw);
float2 l = float2(cos(a) * WP.x + sin(a) * WP.y, -sin(a) * WP.x + cos(a) * WP.y);
float band = frac((l.x + l.y) / Period);
float k = step(0.5, band) * Hatch;
float3 col = lerp(Paint, float3(0.015, 0.015, 0.015), k);
float left = lerp(0.55, 0.95, saturate((Wear - 0.35) * 3.0));
return float4(col * lerp(0.8, 1.0, Wear), left);
"""


def paint_master():
    """M_FloorPaint: a deferred decal (paint on the floor, nothing standing proud of it)."""
    m = new_asset("M_FloorPaint", MATS, unreal.Material, unreal.MaterialFactoryNew())
    # Blend mode first: each set recompiles, and a decal that is still opaque logs "Failed to compile"
    # (build 26). The cook compiled it cleanly; this keeps the builder log clean too.
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    if m.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_TRANSLUCENT:
        warn("M_FloorPaint: blend mode is %s, not translucent" % m.get_editor_property("blend_mode"))
    wpos = expr(m, unreal.MaterialExpressionWorldPosition, -1600, 0)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    lin = linear_white(white)
    uvs = expr(m, unreal.MaterialExpressionComponentMask, -1400, 300, r=True, g=True, b=False, a=False)
    link(wpos, "", uvs, "")
    scale = expr(m, unreal.MaterialExpressionDivide, -1250, 300, const_b=150.0)
    link(uvs, "", scale, "A")
    wear = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1050, 300, parameter_name="Wear", texture=lin,
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    link(scale, "", wear, "UVs")
    hatch = expr(m, unreal.MaterialExpressionScalarParameter, -1050, 550, parameter_name="Hatch", default_value=0.0)
    yaw = expr(m, unreal.MaterialExpressionScalarParameter, -1050, 650, parameter_name="Yaw", default_value=0.0)
    period = expr(m, unreal.MaterialExpressionScalarParameter, -1050, 750, parameter_name="Period", default_value=HATCH_PERIOD)
    colour = expr(m, unreal.MaterialExpressionVectorParameter, -1050, 850, parameter_name="Paint", default_value=unreal.LinearColor(*PAINT_YELLOW, 1.0))
    c = custom(m, -700, 300, PAINT_CODE, ("WP", "Wear", "Hatch", "Yaw", "Period", "Paint"), unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    link(wpos, "", c, "WP")
    link(wear, "R", c, "Wear")
    link(hatch, "", c, "Hatch")
    link(yaw, "", c, "Yaw")
    link(period, "", c, "Period")
    link(colour, "", c, "Paint")
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -400, 250, r=True, g=True, b=True, a=False)
    link(c, "", rgb, "")
    alpha = expr(m, unreal.MaterialExpressionComponentMask, -400, 400, r=False, g=False, b=False, a=True)
    link(c, "", alpha, "")
    rough = expr(m, unreal.MaterialExpressionConstant, -400, 550, r=0.62)
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


_PAINT = {}


def paint_material(kind, shed_name, ayaw):
    """MI_FloorPaint_<kind>_<shed>: the line's or the hatch's paint, its stripes square to this shed."""
    key = "MI_FloorPaint_%s_%s" % (kind, shed_name)
    if key in _PAINT:
        return _PAINT[key]
    if "master" not in _PAINT:
        _PAINT["master"] = paint_master()
    mi = new_asset(key, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", _PAINT["master"])
    maps = scan(json.load(open(os.path.join(SHED, "skins.json")))["skins"]["yard_concrete"]["texture"])
    if maps:
        mel.set_material_instance_texture_parameter_value(mi, "Wear", maps["rough"])
    else:
        warn("the floor's scan isn't here: the paint is unworn")
    mel.set_material_instance_scalar_parameter_value(mi, "Hatch", 1.0 if kind == "hatch" else 0.0)
    # The stripes run at 45 degrees to the shed's own x; the shed stands at ayaw on its map.
    mel.set_material_instance_scalar_parameter_value(mi, "Yaw", float(ayaw))
    eal.save_loaded_asset(mi)
    _PAINT[key] = mi
    return mi


def build_paint(name, shed, world, ayaw):
    """Each bay line and the pit's edge as a decal pointing down at the floor ('paint' in placed.json)."""
    n = 0
    for d in shed.get("paint", []):
        (cx, cy), (sx, sy) = d["centre"], d["size"]
        # Pitch -90: the decal's own x (what it projects along) points down, its y stays the shed's y and
        # its z turns to the shed's x. decal_size is half of each. A decal's own "yaw" (the delivery area's
        # hatching) turns it about the vertical after that.
        a = actors_sub.spawn_actor_from_class(unreal.DecalActor, world(cx, cy, d["z"]), unreal.Rotator(0.0, -90.0, ayaw + float(d.get("yaw", 0.0))))
        a.set_actor_label("Shed paint " + d["label"])
        a.set_folder_path("Shed/Paint")
        tag(a, TAG)
        tag(a, "DIFloorPaint")
        try_set(a, "is_spatially_loaded", False)
        a.set_decal_material(paint_material(d["kind"], name, ayaw))
        c = a.get_component_by_class(unreal.DecalComponent)
        if c is None:
            problem("%s: %s has no decal" % (name, d["label"]))
            continue
        c.set_editor_property("decal_size", unreal.Vector(PAINT_DEPTH, sy / 2.0, sx / 2.0))
        try_set(c, "fade_screen_size", 0.0)
        try_set(c, "mobility", mobility_of(shed))
        n += 1
    return n


def build_pit(name, shed, world, ayaw, ground_z, skins):
    """The inspection pit: its walls, floor and steps (tagged DIShedPit: a baked map's ground leaves them a
    hole), its lamps (on the shed's switch) and its two spots (DIPitSteps, DIPitWork: the game's check)."""
    p = shed.get("pit")
    if not p:
        return 0
    if not shed.get("rig_tag"):
        # The estate's own tiles must have the ground under it left out (a baked map's is cut at load).
        import bays
        ok, why = bays.terrain_cut_ok(ROOT)
        if ok:
            log("%s: pit: %s" % (name, why))
        else:
            problem("%s: the pit would be full of ground: %s" % (name, why))
    n = build_shell(name, shed, world, ayaw, ground_z, skins, blocks=p["blocks"], folder="Shed/Pit", tags=("DIShedPit",))
    for l in p["lights"]:
        a = actors_sub.spawn_actor_from_class(unreal.PointLight, world(*l["at"]), unreal.Rotator(0.0, 0.0, ayaw))
        a.set_actor_label("Shed " + l["label"])
        a.set_folder_path("Shed/Pit")
        tag(a, TAG)
        tag(a, "DIShedLamp")
        try_set(a, "is_spatially_loaded", False)
        lc = a.get_component_by_class(unreal.PointLightComponent)
        try_set(lc, "mobility", unreal.ComponentMobility.MOVABLE)
        fit_fixture(lc, "bulkhead", l["lumens"])   # (Q2: a real bulkhead, shadowed: MegaLights)
        try_set(lc, "attenuation_radius", 320.0)
    for sp in p["spots"]:
        a = actors_sub.spawn_actor_from_class(unreal.TargetPoint, world(*sp["at"]), unreal.Rotator(0.0, 0.0, sp["yaw"] + ayaw))
        a.set_actor_label("Shed " + sp["label"])
        a.set_folder_path("Shed/Pit")
        tag(a, TAG)
        tag(a, sp["tag"])
        try_set(a, "is_spatially_loaded", False)
    return n


def dress(name, shed, ready, frame, skins):
    if not eal.does_asset_exist(shed["map"]):
        if shed.get("rig_tag"):
            # (The baked maps' level comes from Tools/mapbaker/ue_build_baked.py, which runs before this.)
            warn("%s: no level %s yet (run Tools/mapbaker/ue_build_baked.py, then this again)" % (name, shed["map"]))
            return 0
        problem("%s: no level %s (build it first)" % (name, shed["map"]))
        return 0
    levels.load_level(shed["map"])
    level = actors_sub.get_all_level_actors()
    # Last run's props and lights out first.
    for a in list(level):
        if has_tag(a, TAG):
            actors_sub.destroy_actor(a)
    level = actors_sub.get_all_level_actors()
    origin, ayaw = anchor_of(shed, level)
    if origin is None:
        problem("%s: can't find its anchor %s in %s (or Data/Maps/Estate/sites.json)" % (name, shed["anchor"].get("sites_id") or shed["anchor"]["label"], shed["map"]))
        return 0
    removed = 0
    for a in list(level):
        if a.get_actor_label() in shed.get("remove", []):
            actors_sub.destroy_actor(a)
            removed += 1
    skinned = 0
    for a in actors_sub.get_all_level_actors():
        s = shed.get("skins", {}).get(a.get_actor_label())
        if s:
            c = a.get_component_by_class(unreal.StaticMeshComponent)
            if s in skins and c:
                c.set_material(0, skins[s])
                skinned += 1
            else:
                problem("%s: no skin %s for %s" % (name, s, a.get_actor_label()))
    extra_yaw, mirror = frame
    ca, sa = math.cos(math.radians(ayaw)), math.sin(math.radians(ayaw))

    def world(x, y, z):
        return unreal.Vector(origin.x + x * ca - y * sa, origin.y + x * sa + y * ca, origin.z + z)

    built = build_shell(name, shed, world, ayaw, origin.z, skins)
    pit = build_pit(name, shed, world, ayaw, origin.z, skins)
    painted = build_paint(name, shed, world, ayaw)

    placed = 0
    for it in shed["actors"]:
        if it.get("marker"):
            # A spot the game lays things at (e.g. DIShedSupplies: the fix area's bench things), its +y along it.
            a = actors_sub.spawn_actor_from_class(unreal.TargetPoint, world(*it["loc"]), unreal.Rotator(0.0, 0.0, it["yaw"] + ayaw))
            a.set_actor_label("Shed " + it["label"])
            a.set_folder_path("Shed/Spots")
            tag(a, TAG)
            for t in it.get("tags", []):
                tag(a, t)
            try_set(a, "is_spatially_loaded", False)
            placed += 1
            continue
        mesh = ready.get(it["prop"])
        if mesh is None:
            problem("%s: %s (%s) isn't imported" % (name, it["label"], it["prop"]))
            continue
        loc = list(it["loc"])
        if name == "yard" and it["prop"] == "hardstanding":
            loc[2] += YARD_PAD_TOP
        a = actors_sub.spawn_actor_from_object(mesh, world(*loc), unreal.Rotator(0.0, 0.0, it["yaw"] + ayaw + extra_yaw))
        if mirror:
            a.set_actor_scale3d(unreal.Vector(-1.0, 1.0, 1.0))
        a.set_actor_label("Shed " + it["label"])
        a.set_folder_path("Shed/" + ("Yard" if it["group"] == "yard" else "Inside"))
        tag(a, TAG)
        tag(a, "Prop:" + it["prop"])
        for t in it.get("tags", []):
            tag(a, t)   # (what the game finds it by: DINoticeboard)
        try_set(a, "is_spatially_loaded", False)   # World Partition: always loaded, so the next run finds it
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_editor_property("mobility", mobility_of(shed))
        if it["collide"] == "none":
            c.set_collision_profile_name("NoCollision")
        else:
            c.set_collision_profile_name("BlockAll")
        if it["cull"]:
            try_set(c, "ld_max_draw_distance", float(it["cull"]))
        if "DIShedLampFitting" in it.get("tags", []):
            # A lamp's own fitting: its spot hangs just under the lens, so the fitting casts no shadow (it
            # would shade its own light), and the switch dims its lens (Source/DeadIron/Shed/DIShedLights).
            try_set(c, "cast_shadow", False)
        placed += 1
    lit = 0
    for l in shed.get("lights", []):
        x, y, z = l["at"]
        a = actors_sub.spawn_actor_from_class(unreal.SpotLight, world(x, y, z), unreal.Rotator(0.0, -90.0, 0.0))
        a.set_actor_label("Shed light %d" % lit)
        a.set_folder_path("Shed/Lights")
        tag(a, TAG)
        tag(a, "DIShedLamp")   # (the shed's light switch turns these on and off: Source/DeadIron/Shed/DIShedLights)
        try_set(a, "is_spatially_loaded", False)
        lc = a.get_component_by_class(unreal.SpotLightComponent)
        try_set(lc, "mobility", unreal.ComponentMobility.MOVABLE)
        # (Q2) The hanging aluminium dome pendant as a real fitting: its IES profile for layout.json's lumens
        # (Tools/shed/check_lamps.py), 4,300 K, its 28 cm mouth (soft shadows), lighting the shed's dusty air.
        fit_fixture(lc, "dome_pendant", l.get("lumens", 6000.0))
        lit += 1
    rig = shed.get("rig_tag")
    if rig:
        # Everything placed goes with the yard rig: ADIBakedGround carries it to the map's own yard at load.
        rigged = 0
        for a in actors_sub.get_all_level_actors():
            if has_tag(a, TAG):
                tag(a, rig)
                root = a.get_editor_property("root_component")
                if root:
                    try_set(root, "mobility", unreal.ComponentMobility.MOVABLE)
                rigged += 1
        log("%s: %d actors tagged %s (carried to the map's yard at load)" % (name, rigged, rig))
    levels.save_current_level()
    # A World Partition level (the estate) keeps each actor in its own package: save those too.
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("%s: %d props, %d lights, %d shell blocks built, %d pit blocks, %d floor paint decals, %d blocks skinned, %d grey boxes taken out, saved %s" % (name, placed, lit, built, pit, painted, skinned, removed, shed["map"]))
    return placed


def main(args):
    if sms is None:
        # (-run=pythonscript, the commandlet, has no editor subsystems: every mesh would keep a box, 320 errors.)
        unreal.log_error("[DeadIron] shed: FAILED: no StaticMeshEditorSubsystem: run it with -ExecutePythonScript=\"<full path>\", not -run=pythonscript")
        return
    force = "all" in args
    failed = fetch_shed.fetch(say=log)
    if failed:
        problem("couldn't fetch from Poly Haven: " + ", ".join(failed))
    placed = json.load(open(os.path.join(SHED, "placed.json")))
    spec = json.load(open(os.path.join(TS, "materials.json")))
    mats = prop_materials(spec)
    skins = skin_materials()
    ready = import_props(placed, force, mats)
    frame = importer_frame(ready)
    total = 0
    for name, shed in placed["sheds"].items():
        total += dress(name, shed, ready, frame, skins)
    # Its air: a haze indoors (Tools/shed/ue_shed_air.py).
    import ue_shed_air
    if not ue_shed_air.build():
        problem("the shed's air (M_DIShedAir, NS_DIShedAir) didn't build")
    if problems:
        unreal.log_error("[DeadIron] shed: FAILED: %d problems (above); %d props placed" % (len(problems), total))
    else:
        log("PASS: %d props placed in %d sheds, %d kinds" % (total, len(placed["sheds"]), len(placed["props"])))


main(sys.argv[1:])
