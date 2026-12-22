"""The trucks' bare surfaces and tyre squash (Docs/VehicleLook.md), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_vehicle_materials.py" -unattended
Run it after Tools/vehicles/ue_import_vehicles.py (it puts its materials on the imported part meshes), and
again after any re-import. Safe to run again: each material's graph is rebuilt in place (so the meshes and
instances that use it keep pointing at it). Nothing it makes is tracked in Git; this script is their source.

  /Game/Vehicles/Materials/M_DIVehicle_<Kind>
        Steel, BlackMetal, Brass, Rubber, Canvas, Wood, Glass, Lens: one procedural material for each
        kind of bare surface Dead Iron's trucks have (Tools/vehicle_look/bare.hlsl: no textures, laid in
        the part's own frame so the trucks' simple box UVs don't matter), with a bent normal for its
        detail. Rubber also squashes a tyre on a truck (Tools/vehicle_look/tyre_squash.hlsl on its World
        Position Offset, driven per wheel by ADITruck through custom primitive data 0-9).
  /Game/Vehicles/Materials/Bare/MI_DIBare_<tag>_<hash>
        an instance for each colour a surface has on some part (Dead Iron gives each part its own shade
        of steel, canvas or lens): Color, Metallic and Roughness from the part's .glb, Opacity for glass.
  Every /Game/Vehicles/<Title>/SM_<Title>_<part> mesh (every truck is the Blender rebuild): its bare slots (raw_steel, black_metal, brass,
        rubber, canvas, wood, glass, lamp_*) given those instances. The paint slots are left alone (the
        workshop's M_DIVehiclePaint draws them, Tools/ue_build_workshop.py).

Its log lines start "[DeadIron] vehicle look:"; the last says how many materials and slots it did.
"""

import json
import os
import struct

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
HERE = os.path.join(PROJECT, "Tools", "vehicle_look")
# Water's marks (wet line, washing, caked mud, rain) from the wetness thread's Tools/wet (Docs/Wet.md).
import sys  # noqa: E402
sys.path.insert(0, os.path.join(PROJECT, "Tools", "wet"))
import wet_nodes  # noqa: E402
# Oil on her engine's pieces, fresh and grime (Docs/OilLeaks.md), over the water's marks.
sys.path.insert(0, os.path.join(PROJECT, "Tools", "oil"))
import oil_nodes  # noqa: E402
DATA = os.path.join(PROJECT, "Data", "Vehicles")
MAT_DIR = "/Game/Vehicles/Materials"
INST_DIR = MAT_DIR + "/Bare"

# The bare kinds, in bare.hlsl's order.
KINDS = ["Steel", "BlackMetal", "Brass", "Rubber", "Canvas", "Wood", "Glass", "Lens"]
TAG_KIND = {"raw_steel": "Steel", "black_metal": "BlackMetal", "brass": "Brass", "rubber": "Rubber",
            "canvas": "Canvas", "wood": "Wood", "glass": "Glass",
            # The rebuild's bright work (Data/Vehicles/index.json chrome): the steel's material, polished.
            "chrome": "Steel",
            # A spark plug's porcelain (Tools/vehicles/plugs.py): the rubber's material in its own white.
            "ceramic": "Rubber",
            # The 1970s cab interiors (Docs/CabInteriors.md): bakelite knobs and rims, the red master key and
            # the white INOP stickers in the rubber's material in their own colours; aluminium plates the steel's.
            "bakelite": "Rubber", "knob_red": "Rubber", "label_white": "Rubber", "alu_plate": "Steel",
            # (hand wear: polished bakelite where it is held, yellowed stickers)
            "bakelite_worn": "Rubber", "label_faded": "Rubber",
            # Coloured, unpaintable trim (Data/Vehicles/index.json finish paint/bakelite, paintable false): the
            # Drover's crane markings and the Gunner GS's bridge disc and markers, the Drover's green knob.
            # A tag with no kind keeps the import's material: the checker in the game (0.20.1 props check).
            "paint_yellow": "Rubber", "knob_green": "Rubber"}
# Glass's see-through: the .glb's alpha (0.35) reads too milky in Unreal's translucency (and the
# glass is two sided, so you look through two faces of it). 0.35 x 0.3 = about 0.1 a face.
GLASS_ALPHA = 0.3
# Scanned detail over a bare kind (Tools/vehicle_look/scan_detail.hlsl; quality plan Q3, 8 Dec 2026): the
# library set whose scan it lays on (Tools/surfaces/scans.json). Wood isn't here: the scan is of several planks,
# and its gaps would cross a truck's own bed planks; the steels have no scan (Docs/Surfaces.md 'Scanned sets').
SCAN_SETS = {"Rubber": "rubber_worn", "Canvas": "canvas_weave"}
# How much of it shows: a tyre's moulded rubber is finer than the scanned worn rubber's grain.
SCAN_AMOUNT = {"Rubber": 0.6, "Canvas": 1.0}
# Tags drawn in the rubber's material that aren't rubber: no rubber grain on them.
NO_SCAN_TAGS = ("ceramic", "bakelite", "knob_red", "knob_green", "label_white", "bakelite_worn", "label_faded",
                "paint_yellow")
SURF_DIR = "/Game/Vehicles/Surfaces"
GLASS_MIN = 0.04
DUST = {"Rubber": 0.45, "Glass": 0.1, "Lens": 0.2}

# The tyre's custom primitive data (ADITruck sets it per wheel; Docs/VehicleLook.md):
#   0-3 TyreDown (her down in the world, unit; w the radius, cm)   4-7 TyreAxle (the axle; w half the width)
#   8 Defl (cm)   9 Bulge (cm)
CPD_DOWN, CPD_AXLE, CPD_DEFL, CPD_BULGE = 0, 4, 8, 9

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] vehicle look: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] vehicle look: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        warn("couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    """The first of names that the enum has (they're spelt differently across engine versions)."""
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


def read(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return f.read()


def emptied(m):
    """True if the material has no expressions left. (UE 5.8 can leave nodes behind when a graph is
    emptied in place: on material functions it leaves FunctionInputs, which broke the estate ground.)"""
    try:
        return mel.get_num_material_expressions(m) == 0
    except Exception:
        return True


def compiles(m):
    """Whether the material compiled: a failed one draws the default checker in the game."""
    try:
        st = mel.get_statistics(m)
        return st.get_editor_property("num_pixel_shader_instructions") > 0
    except Exception:
        return True


def material(name):
    """The material at MAT_DIR/name, emptied for rebuilding (or new). If emptying leaves anything behind,
    it is deleted and made afresh (the instances are re-parented by instance() on every run)."""
    path = MAT_DIR + "/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            mel.delete_all_material_expressions(m)
            if emptied(m):
                return m
            warn("%s: emptying left %d nodes behind; making it afresh" % (name, mel.get_num_material_expressions(m)))
        eal.delete_asset(path)
    return asset_tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def custom(m, x, y, code, inputs, out):
    """A custom HLSL node; inputs is [(name, expression)]."""
    c = expr(m, unreal.MaterialExpressionCustom, x, y)
    try_set(c, "code", code)
    try_set(c, "output_type", out)
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    for n, e in inputs:
        if not mel.connect_material_expressions(e, "", c, n):
            warn("%s: couldn't wire %s" % (m.get_name(), n))
    return c


def mask(m, x, y, src, r, g, b, a):
    e = expr(m, unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
    mel.connect_material_expressions(src, "", e, "")
    return e


def transform(m, x, y, src, frm, to):
    """A vector from one space to another (directions and normals, not positions)."""
    t = expr(m, unreal.MaterialExpressionTransform, x, y)
    s = enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_" + frm)
    d = enum("MaterialVectorCoordTransform", "TRANSFORM_" + to)
    if s is not None:
        try_set(t, "transform_source_type", s)
    if d is not None:
        try_set(t, "transform_type", d)
    mel.connect_material_expressions(src, "", t, "")
    return t


def num(m, name, x, y, v):
    return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)


def vec(m, name, x, y, rgba):
    return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                default_value=unreal.LinearColor(*rgba))


# Rain on a windscreen (Tools/vehicle_look/screen_rain.hlsl): what Vehicle/DITruckCab sets on each pane's instance.
SCREEN_DROP_OPACITY = 0.12
SCREEN_WIPERS = 2


def screen_rain(m, pos, nloc, mode=0):
    """The drops on a pane and where its wipers last went: a custom node out of the pane's position and normal
    (its own frame) and the ScreenRain, ScreenFill and Wipe<n>P/D/S/C parameters. Out: (normal tilt, cover)."""
    def vec4(name, y):
        p = vec(m, name, -2400, y, (0, 0, 0, 0))
        ap = expr(m, unreal.MaterialExpressionAppendVector, -2200, y)
        mel.connect_material_expressions(mask(m, -2300, y, p, True, True, True, False), "", ap, "A")
        # (Its alpha by the parameter's own A pin: in UE 5.8 its default output is RGB only.)
        mel.connect_material_expressions(p, "A", ap, "B")
        return ap
    ins = [("P", pos), ("N", nloc), ("Rain", num(m, "ScreenRain", -2400, 3000, 0.0)), ("Fill", num(m, "ScreenFill", -2400, 3080, 6.0)),
           ("Mode", expr(m, unreal.MaterialExpressionConstant, -2400, 2840 + mode * 40, r=float(mode))),
           ("Snow", num(m, "ScreenSnow", -2400, 2920, 0.0)), ("Mist", num(m, "ScreenMist", -2400, 2960, 0.0))]
    y = 3160
    for w in range(SCREEN_WIPERS):
        for part in "PDSC":
            ins.append(("W%d%s" % (w, part), vec4("Wipe%d%s" % (w, part), y)))
            y += 90
    return custom(m, -1300, 3000 + mode * 300, read("screen_rain.hlsl"), ins, unreal.CustomMaterialOutputType.CMOT_FLOAT4)


# The cold on the glass (Docs/Weather.md "Snow"): snow white and matt where it lies, mist a milky grey.
SCREEN_COLD_HLSL = """
float3 col = lerp(Look.rgb, float3(0.72, 0.74, 0.76), saturate(Cold.y) * 0.55);
col = lerp(col, float3(0.88, 0.9, 0.93), saturate(Cold.x));
return float4(col, lerp(Look.a, 0.85, saturate(max(Cold.x, Cold.y * 0.5))));
"""


def tyre_squash(m):
    """Rubber's World Position Offset: tyre_squash.hlsl in the mesh's own frame (the wheel's hub is its
    pivot, so LocalPosition is the vertex less the hub), its down and axle brought in from the world and
    the offset sent back out."""
    def cpd(e, index):
        try_set(e, "use_custom_primitive_data", True)
        try_set(e, "primitive_data_index", index)
        return e

    down = cpd(vec(m, "TyreDown", -2200, 1800, (0, 0, 0, 0)), CPD_DOWN)
    axle = cpd(vec(m, "TyreAxle", -2200, 1950, (0, 0, 0, 0)), CPD_AXLE)
    defl = cpd(num(m, "TyreDefl", -2200, 2100, 0.0), CPD_DEFL)
    bulge = cpd(num(m, "TyreBulge", -2200, 2200, 0.0), CPD_BULGE)

    def local4(src, y):
        d = transform(m, -1900, y, mask(m, -2050, y, src, True, True, True, False), "WORLD", "LOCAL")
        ap = expr(m, unreal.MaterialExpressionAppendVector, -1700, y)
        mel.connect_material_expressions(d, "", ap, "A")
        # (Its alpha by the parameter's own A pin: in UE 5.8 its default output is RGB only, so a mask of it has no A.)
        mel.connect_material_expressions(src, "A", ap, "B")
        return ap

    pos = expr(m, unreal.MaterialExpressionLocalPosition, -1700, 1700)
    c = custom(m, -1400, 1800, read("tyre_squash.hlsl"),
               [("Rel", pos), ("TyreDown", local4(down, 1800)), ("TyreAxle", local4(axle, 1950)),
                ("Defl", defl), ("Bulge", bulge)],
               unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mel.connect_material_property(transform(m, -1100, 1800, c, "LOCAL", "WORLD"), "", M.MP_WORLD_POSITION_OFFSET)


def library_tiles():
    """{set: tile in metres} from the surface library (the scanned one when Tools/surfaces/fetch_scans.py made it)."""
    merged = os.path.join(PROJECT, "build", "surfaces", "library.json")
    path = merged if os.path.exists(merged) else os.path.join(PROJECT, "Data", "Surfaces", "library.json")
    with open(path) as f:
        lib = json.load(f)
    return {k: v["tile_cm"] / 100.0 for k, v in lib["sets"].items()}, set(lib.get("scanned", []))


def scan_detail(m, kind, pos, nloc, look, bent):
    """The scanned set's colour, roughness and relief over the bare look (Tools/vehicle_look/scan_detail.hlsl).
    Returns (look, bent) as the custom nodes gave them, unchanged when the library's textures aren't built."""
    name = SCAN_SETS[kind]
    tex = {}
    for suffix, st in (("C", "SAMPLERTYPE_COLOR"), ("ARMH", "SAMPLERTYPE_LINEAR_COLOR"), ("N", "SAMPLERTYPE_NORMAL")):
        path = "%s/T_%s_%s" % (SURF_DIR, name, suffix)
        t = unreal.load_asset(path) if eal.does_asset_exist(path) else None
        if not t:
            warn("M_DIVehicle_%s: no %s (run Tools/surfaces/ue_build_surfaces.py first): no scanned detail" % (kind, path))
            return look, bent
        tex[suffix] = (t, st)
    tiles, scanned = library_tiles()
    if name not in scanned:
        warn("M_DIVehicle_%s: %s is the generated set, not the scan (Tools/surfaces/fetch_scans.py didn't run)" % (kind, name))
    objs = {}
    for i, (suffix, (t, st)) in enumerate(tex.items()):
        o = expr(m, unreal.MaterialExpressionTextureObjectParameter, -2000, 1300 + i * 150,
                 parameter_name="Scan" + suffix, texture=t)
        stype = enum("MaterialSamplerType", st)
        if stype is not None:
            try_set(o, "sampler_type", stype)
        objs[suffix] = o
    code = read("scan_detail.hlsl")
    bent3 = mask(m, -1150, 1300, bent, True, True, True, False)
    shared = [("P", pos), ("N", nloc), ("Bent", bent3), ("C", objs["C"]), ("A", objs["ARMH"]), ("Nm", objs["N"]),
              ("Tile", num(m, "ScanTile", -2000, 1750, tiles.get(name, 0.5))),
              ("Amount", num(m, "ScanAmount", -2000, 1850, SCAN_AMOUNT[kind]))]
    outs = []
    for mode in range(2):
        mk = expr(m, unreal.MaterialExpressionConstant, -1600, 1950 + mode * 100, r=float(mode))
        outs.append(custom(m, -1100, 1300 + mode * 300, code, shared + [("Mode", mk)], unreal.CustomMaterialOutputType.CMOT_FLOAT4))
    ratio, sn = outs
    look2 = custom(m, -1000, 1300, "return float4(Look.rgb * R.rgb, saturate(Look.a * R.a));", [("Look", look), ("R", ratio)],
                   unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    bent2 = custom(m, -1000, 1600, "return float4(S.xyz, B.w);", [("S", sn), ("B", bent)], unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    log("M_DIVehicle_%s: scanned detail from %s (%.2f m a tile)" % (kind, name, tiles.get(name, 0.5)))
    return look2, bent2


def bare_material(kind):
    k = KINDS.index(kind)
    m = material("M_DIVehicle_" + kind)
    glass = kind == "Glass"
    if glass:
        try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        # Not per pixel lit: with MegaLights on that mode isn't, it makes one lamp of the coarse translucency volume's
        # light and mirrors it in the glass. This one takes the volume as diffuse only.
        mode = enum("TranslucencyLightingMode", "TLM_SURFACE", "TLM_SURFACE_PER_PIXEL_LIGHTING")
        if mode is not None:
            try_set(m, "translucency_lighting_mode", mode)
        try_set(m, "two_sided", True)
        # Not in the front layer (the person's choice, 9 Dec 2026, "Cheaper glass reflections"): the
        # front layer's Lumen reflections take the project's ray-traced hit lighting, and in the cab,
        # where you look out through glass, that cost 4.4 ms at 4K. Off it, the glass reflects the
        # sky (Lumen's probes are off for it: DefaultEngine.ini, Docs/Lighting.md). Everything else
        # keeps hit lighting; there is no front-layer-only lighting mode in the engine.
        try_set(m, "allow_front_layer_translucency", False)
    else:
        try_set(m, "blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    # (The detail's normal is worked out in the part's frame and sent to the world.)
    try_set(m, "tangent_space_normal", False)
    try_set(m, "used_with_static_lighting", True)
    # The winch cable uses this parent on spline meshes (ue_import_ropes).
    if kind == "Steel":
        m.set_editor_property("used_with_spline_meshes", True)
    # Code can draw these on instanced meshes too (Vehicle/DIShapeLook; the leaks' puddles did until 0.10.1):
    # a cooked game can't add the instanced usage itself and draws the engine's grey checker instead (the person, 0.10.0: "the pool was a black and grey checkerboard").
    try_set(m, "used_with_instanced_static_meshes", True)
    # The rebuilt trucks' opaque parts are Nanite (Docs/VehicleRebuild.md): a cooked game can't add the usage
    # either ("MI_DIBare_... missing usage flag Nanite! Default Material will be used", 0.11.0).
    try_set(m, "used_with_nanite", True)

    pos = expr(m, unreal.MaterialExpressionLocalPosition, -2200, 0)
    nws = expr(m, unreal.MaterialExpressionVertexNormalWS, -2400, 120)
    nloc = transform(m, -2200, 120, nws, "WORLD", "LOCAL")
    colour = mask(m, -2000, 240, vec(m, "Color", -2200, 240, (0.1, 0.1, 0.1, 1)), True, True, True, False)
    wet = wet_nodes.Wet(m, -2600, -1400)   # (Docs/Wet.md: the water washes dust off as it does grime)
    dust = wet.washed(num(m, "Dust", -2200, 560, DUST.get(kind, 0.3)))
    shared = [
        ("P", pos), ("N", nloc), ("Nw", nws), ("Color", colour),
        ("Metal", num(m, "Metallic", -2200, 360, 0.0)), ("Rough", num(m, "Roughness", -2200, 460, 0.7)),
        ("Dust", mask(m, -2000, 560, dust, True, False, False, False)), ("Lit", num(m, "Lit", -2200, 660, 0.0)),
        ("Alpha", num(m, "Opacity", -2200, 760, 0.1)),
        ("FinishRole", num(m, "FinishRole", -2200, 950, 0.0)),
        ("Kind", expr(m, unreal.MaterialExpressionConstant, -2200, 860, r=float(k))),
    ]
    code = read("bare.hlsl")
    outs = []
    for mode in range(3):
        mk = expr(m, unreal.MaterialExpressionConstant, -1600, 1000 + mode * 100, r=float(mode))
        outs.append(custom(m, -1300, mode * 450, code, shared + [("Mode", mk)], unreal.CustomMaterialOutputType.CMOT_FLOAT4))
    look, bent, glow = outs
    if kind in SCAN_SETS:
        look, bent = scan_detail(m, kind, pos, nloc, look, bent)
    # Glass: rain on a windscreen and the wipers clearing it (Tools/vehicle_look/screen_rain.hlsl, Docs/CabLightsWipers.md).
    rain = screen_rain(m, pos, nloc) if glass else None
    cold = screen_rain(m, pos, nloc, 1) if glass else None
    # The water's marks over the look (wet line, rain, caked mud), before it goes to the pins.
    look, metal = wet.apply(look, mask(m, -1000, 550, bent, False, False, False, True), wet_nodes.POROUS.get(kind, 0.5))
    if cold is not None:
        look = custom(m, -950, 650, SCREEN_COLD_HLSL, [("Look", look), ("Cold", cold)], unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    if not glass:
        look, metal = oil_nodes.apply(m, -1000, 2400, look, metal)
    mel.connect_material_property(mask(m, -900, 0, look, True, True, True, False), "", M.MP_BASE_COLOR)
    mel.connect_material_property(mask(m, -900, 100, look, False, False, False, True), "", M.MP_ROUGHNESS)
    # The mud's relief and its flat face over the surface's own detail (Tools/mud/mud_look.hlsl), then to the world.
    bent3 = mask(m, -900, 450, bent, True, True, True, False)
    if rain is not None:
        # (The drops tilt the glass's normal where they sit: the sky and the lamps catch on them.)
        tilted = expr(m, unreal.MaterialExpressionAdd, -820, 400)
        mel.connect_material_expressions(bent3, "", tilted, "A")
        mel.connect_material_expressions(mask(m, -900, 3150, rain, True, True, True, False), "", tilted, "B")
        bent3 = expr(m, unreal.MaterialExpressionNormalize, -760, 400)
        mel.connect_material_expressions(tilted, "", bent3, "")
    n = transform(m, -700, 450, wet.bend(bent3), "LOCAL", "WORLD")
    mel.connect_material_property(n, "", M.MP_NORMAL)
    mel.connect_material_property(metal, "", M.MP_METALLIC)
    if kind in ("Lens", "Glass"):
        mel.connect_material_property(mask(m, -900, 900, glow, True, True, True, False), "", M.MP_EMISSIVE_COLOR)
    if glass:
        spec = expr(m, unreal.MaterialExpressionConstant, -420, -200, r=0.16)
        mel.connect_material_property(spec, "", M.MP_SPECULAR)
        opacity = mask(m, -900, 1000, glow, False, False, False, True)
        if rain is not None:
            # (A drop is a little more solid than the clean glass round it, never milky: Docs/Glass.)
            more = expr(m, unreal.MaterialExpressionMultiply, -820, 1100, const_b=SCREEN_DROP_OPACITY)
            mel.connect_material_expressions(mask(m, -900, 3250, rain, False, False, False, True), "", more, "A")
            summed = expr(m, unreal.MaterialExpressionAdd, -760, 1000)
            mel.connect_material_expressions(opacity, "", summed, "A")
            mel.connect_material_expressions(more, "", summed, "B")
            opacity = summed
        if cold is not None:
            # (Snow on it is near solid; mist a veil.)
            veil = custom(m, -700, 1150, "return saturate(O + Cold.x * 0.9 + Cold.y * 0.35);", [("O", opacity), ("Cold", cold)],
                          unreal.CustomMaterialOutputType.CMOT_FLOAT1)
            opacity = veil
        mel.connect_material_property(opacity, "", M.MP_OPACITY)
    if kind == "Rubber":
        tyre_squash(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    if not compiles(m):
        raise RuntimeError("doesn't compile (see LogMaterial / LogShaderCompilers above)")
    return m


# --- the part meshes ------------------------------------------------------------------------------

def glb_materials(path):
    """A .glb's materials by name: (base colour RGBA, metallic, roughness)."""
    with open(path, "rb") as f:
        head = f.read(20)
        n = struct.unpack("<I", head[12:16])[0]
        doc = json.loads(f.read(n))
    out = {}
    for mat in doc.get("materials", []):
        pb = mat.get("pbrMetallicRoughness", {})
        out[mat.get("name", "")] = (tuple(pb.get("baseColorFactor", [1, 1, 1, 1])),
                                    float(pb.get("metallicFactor", 1.0)), float(pb.get("roughnessFactor", 1.0)))
    return out


# A rebuilt part's .glb (Blender, Tools/vehicles/rebuild/blender_kit.py) can carry a slot with Blender's own
# default colour, 0.8 grey and opaque, rather than the tag's: 0.11.0's rebuilt Scout drew its lamps, running
# board, spare wheel, steering wheel and door card flat white and its glass milky. Such a slot takes the old
# part's colour for the tag, else the fleet's usual one (the commonest across Data/Vehicles).
BLENDER_DEFAULT = (0.8, 0.8, 0.8, 1.0)
FLEET_LOOK = {
    "black_metal": ((0.01, 0.01, 0.01, 1.0), 0.6, 0.6),
    "brass": ((0.39, 0.24, 0.05, 1.0), 1.0, 0.4),
    "canvas": ((0.2, 0.18, 0.11, 1.0), 0.0, 0.95),
    "chrome": ((0.78, 0.78, 0.8, 1.0), 1.0, 0.12),
    "glass": ((0.4, 0.55, 0.62, 0.35), 0.0, 0.05),
    "lamp_amber": ((0.58, 0.23, 0.02, 1.0), 0.0, 0.1),
    "lamp_lens": ((0.81, 0.77, 0.58, 1.0), 0.0, 0.1),
    "lamp_red": ((0.27, 0.02, 0.02, 1.0), 0.0, 0.1),
    "paint": ((0.12, 0.14, 0.07, 1.0), 0.0, 0.75),
    "paint_engine": ((0.08, 0.11, 0.1, 1.0), 0.0, 0.6),
    "paint_frame": ((0.03, 0.03, 0.03, 1.0), 0.0, 0.7),
    "paint_trim": ((0.52, 0.32, 0.1, 1.0), 0.0, 0.6),
    "raw_steel": ((0.26, 0.28, 0.3, 1.0), 1.0, 0.55),
    "rubber": ((0.01, 0.01, 0.02, 1.0), 0.0, 0.9),
    "wood": ((0.25, 0.23, 0.18, 1.0), 0.0, 0.85),
    "bakelite": ((0.012, 0.011, 0.01, 1.0), 0.0, 0.35),
    "knob_red": ((0.42, 0.02, 0.015, 1.0), 0.0, 0.35),
    "alu_plate": ((0.6, 0.61, 0.62, 1.0), 1.0, 0.45),
    "label_white": ((0.82, 0.8, 0.7, 1.0), 0.0, 0.7),
    "bakelite_worn": ((0.045, 0.036, 0.03, 1.0), 0.0, 0.18),
    "label_faded": ((0.66, 0.6, 0.45, 1.0), 0.0, 0.8),
    "paint_yellow": ((0.62, 0.42, 0.02, 1.0), 0.0, 0.55),
    "knob_green": ((0.03, 0.28, 0.06, 1.0), 0.0, 0.35),
}


def rebuild_looks(glb, old_glb):
    """A rebuilt part's slots, with any left at Blender's default colour given the old part's (or the fleet's)."""
    looks = glb_materials(glb)
    old = glb_materials(old_glb) if old_glb and os.path.exists(old_glb) else {}
    for tag, (rgba, metal, rough) in list(looks.items()):
        if all(abs(a - b) < 0.005 for a, b in zip(rgba, BLENDER_DEFAULT)):
            if tag in old:
                looks[tag] = old[tag]
            elif tag in FLEET_LOOK:
                looks[tag] = FLEET_LOOK[tag]
    return looks


PAINT_TAGS = ("paint", "paint_frame", "paint_engine", "paint_trim")
PAINT = "/Game/Workshop/Materials/M_DIVehiclePaint"


def kind_of(tag):
    if tag in PAINT_TAGS:
        return "Paint"
    return "Lens" if tag.startswith("lamp_") else TAG_KIND.get(tag)


_instances = {}


def role_of(tag):
    return {"chrome":1, "alu_plate":2, "bakelite":3, "bakelite_worn":3,
            "knob_green":3, "knob_red":3, "ceramic":4, "label_white":5,
            "label_faded":5, "paint_yellow":6}.get(tag, 0)


def instance(tag, look, parents):
    """The instance of tag's material in this colour, metal and roughness (made once)."""
    rgba, metal, rough = look
    key = (tag, tuple(round(c, 3) for c in rgba), round(metal, 3), round(rough, 3))
    if key in _instances:
        return _instances[key]
    # (Named from the numbers themselves, to a thousandth, so a run again finds the same ones.)
    h = "".join("%03x" % int(round(v * 1000)) for v in (key[1][0], key[1][1], key[1][2], key[2], key[3]))
    kind = kind_of(tag)
    name = "MI_DI%s_%s_%s" % ("Paint" if kind == "Paint" else "Bare", tag, h)
    path = INST_DIR + "/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset(name, INST_DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parents[kind])
    mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgba[0], rgba[1], rgba[2], 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    mel.set_material_instance_scalar_parameter_value(mi, "FinishRole", role_of(tag))
    if kind in SCAN_SETS:
        mel.set_material_instance_scalar_parameter_value(mi, "ScanAmount", 0.0 if tag in NO_SCAN_TAGS else SCAN_AMOUNT[kind])
    if kind == "Glass":
        mel.set_material_instance_scalar_parameter_value(mi, "Opacity", max(GLASS_MIN, min(0.25, rgba[3] * GLASS_ALPHA)))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    _instances[key] = mi
    return mi


def title(s):
    return s[:1].upper() + s[1:]


def dress(mesh_path, glb, parents, old_glb=None):
    """Gives a part mesh's slots their instances; the number of slots it set. The paint slots get an
    instance of the workshop's M_DIVehiclePaint in the part's own colour (the workshop swaps in its own
    per part as it paints): Interchange's per-part paint materials don't survive the import's moves, and a
    mesh left pointing at them is a load error in the game."""
    mesh = unreal.load_asset(mesh_path) if eal.does_asset_exist(mesh_path) else None
    if not isinstance(mesh, unreal.StaticMesh):
        return 0
    looks = rebuild_looks(glb, old_glb)
    done = 0
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        tag = str(s.get_editor_property("material_slot_name"))
        kind = kind_of(tag)
        if not kind or kind not in parents or tag not in looks:
            continue
        mi = instance(tag, looks[tag], parents)
        if mesh.get_material(i) != mi:
            mesh.set_material(i, mi)
        done += 1
    if done:
        eal.save_loaded_asset(mesh)
    return done


def dress_all(parents, only=None):
    index = json.load(open(os.path.join(DATA, "index.json")))
    # (Every truck is the Blender rebuild: Docs/VehicleRebuild.md.)
    jobs_from = [(DATA, "/Game/Vehicles", k) for k in sorted(index["kinds"]) if only is None or k == only]
    slots = meshes = 0
    for data, root, kind in jobs_from:
        folder = os.path.join(data, kind)
        manifest = json.load(open(os.path.join(folder, "vehicle.json")))
        base = "%s/%s/SM_%s_" % (root, title(kind), title(kind))
        jobs = [(base + p["id"], os.path.join(folder, p["file"])) for p in manifest["parts"]]
        # The cab's levers are meshes of their own (SM_<Kind>_lever_<id>, Docs/Dash.md): dress them too.
        jobs += [(base + l["mesh"], os.path.join(folder, l["file"])) for l in manifest.get("levers", [])]
        # Upgrades that ride her wheels have a copy for each other wheel (SM_<Kind>_upg_<id>_w<n>, vehicle.json
        # onWheels): 0.6.0 drew 36 of them with no material.
        jobs += [(base + r["mesh"], os.path.join(folder, r["file"])) for p in manifest["parts"] for r in p.get("onWheels", [])]
        # A crane's or legs' moving pieces (vehicle.json "moving": column, boom, stage<n>, head, legL, footL...):
        # 0.7.0's first run left 178 of their slots with no material.
        jobs += [(base + r["mesh"], os.path.join(folder, r["file"])) for p in manifest["parts"] for r in p.get("moving", []) if "mesh" in r and "file" in r]
        jobs.append((base + "Assembled", os.path.join(folder, "%s_assembled.glb" % kind)))
        jobs = list(dict.fromkeys(jobs))
        for path, glb in jobs:
            if not os.path.exists(glb):
                continue
            try:
                # (A slot left at Blender's default takes the fleet's colour for its tag: rebuild_looks.)
                n = dress(path, glb, parents)
            except Exception as e:
                if only is not None:
                    raise
                warn("%s: %s" % (path, e))
                continue
            slots += n
            meshes += 1 if n else 0
    return meshes, slots


def build():
    parents = {}
    for kind in KINDS:
        try:
            parents[kind] = bare_material(kind)
            log("M_DIVehicle_%s built" % kind)
        except Exception as e:
            unreal.log_error("[DeadIron] vehicle look: M_DIVehicle_%s failed: %s" % (kind, e))
    if len(parents) < len(KINDS):
        unreal.log_error("[DeadIron] vehicle look: not every material built; the meshes are left as they were")
        return
    paint = unreal.load_asset(PAINT) if eal.does_asset_exist(PAINT) else None
    if isinstance(paint, unreal.Material):
        parents["Paint"] = paint
        if not compiles(paint):
            unreal.log_error("[DeadIron] vehicle look: M_DIVehiclePaint doesn't compile: the paint will draw as the default checker")
    else:
        warn("no %s (run Tools/ue_build_workshop.py first): the paint slots are left as they were" % PAINT)
    meshes, slots = dress_all(parents)
    missing = 0
    for path in eal.list_assets("/Game/Vehicles", recursive=True, include_folder=False):
        if path.split("/")[-1].startswith("SM_"):
            m = unreal.load_asset(path)
            if isinstance(m, unreal.StaticMesh):
                missing += sum(1 for i in range(len(m.get_editor_property("static_materials"))) if m.get_material(i) is None)
    if missing:
        warn("%d part mesh slots still have no material" % missing)
    log("DI LOOK DONE: %d materials, %d instances, %d slots on %d part meshes" % (len(parents), len(_instances), slots, meshes))
    if not slots:
        warn("no part meshes found: run Tools/vehicles/ue_import_vehicles.py first, then this again")


if __name__ == "__main__":
    build()
