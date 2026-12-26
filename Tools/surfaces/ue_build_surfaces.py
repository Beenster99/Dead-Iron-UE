"""The vehicle surface library in Unreal (Docs/Surfaces.md), built in the editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\surfaces\\ue_build_surfaces.py" -unattended
Safe to run again: textures are re-imported, each material's graph is rebuilt in place. Nothing it makes is
tracked in Git; Data/Surfaces (Tools/surfaces/make_library.py) and this script are their source.

  /Game/Vehicles/Surfaces/T_<set>_C, _N, _ARMH, T_masks_wear_M, T_masks_age_M, T_none_M
        the library's textures: colour sRGB, normals as normal maps (DirectX, as made), the rest linear
  /Game/Vehicles/Surfaces/M_DISurface
        a painted steel part, aged by age.hlsl (the same recipe as compose.py, which drew the previews):
        Cond 0 New .. 1 Wreck, PaintColor, PrimerColor, the part's WearMap (UV1: edge, cavity, low, dent;
        baked by the B1 recipe) and WorkMap (UV1: blasted, primed, painted; the workshop draws it).
        UV0 in metres (1 UV = 1 m), so every set lands at its true size on every part.
  /Game/Vehicles/Surfaces/MI_DISurface_New, _RoughRunner, _NonStarter, _Wreck
        the four arrival looks (Cond 0, 0.35, 0.6, 0.9) in the Scout's green
  /Game/Vehicles/Surfaces/M_DISurfaceSet and MI_DISurf_<set>
        any one set on its own, tinted where it takes a tint (rubber, wood, canvas, glass film, mill scale,
        bare steel, weld...): the bare surfaces of a rebuilt truck
  /Game/Vehicles/Surfaces/SM_DISurfaceTestPanel
        the previews' door panel (Data/Surfaces/TestPanel, Tools/surfaces/make_test_panel.py), for the
        capture run to stand in the shed and outdoors beside the Blender previews

Its log lines start "[DeadIron] surfaces:"; the last is "DI SURFACES DONE" with what it made.
"""
import json
import os

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
HERE = os.path.join(PROJECT, "Tools", "surfaces")
DATA = os.path.join(PROJECT, "Data", "Surfaces")
DIR = "/Game/Vehicles/Surfaces"

# The sets age.hlsl reads, in its order, with their short names there.
AGE_SETS = [("SB", "steel_blasted"), ("SP", "steel_pitted"), ("RL", "rust_light"), ("RH", "rust_heavy"),
            ("PR", "primer"), ("PG", "paint_gloss"), ("PO", "paint_old"), ("GR", "grime"), ("MD", "mud_dust")]
# Their height ranges packed two to a float4, in that order: Hs0 = (SB lo, SB hi, SP lo, SP hi), ... Hs4 = MD.
LOOKS = {"New": 0.0, "RoughRunner": 0.35, "NonStarter": 0.6, "Wreck": 0.9}
SCOUT_GREEN = (0.0513, 0.1022, 0.0452)       # #3f5a3c, linear (compose.PAINT["lochaber_green"])
PRIMER_GREY = (0.1812, 0.1812, 0.1590)       # #76766f, linear (compose.PRIMER["grey"])

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] surfaces: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] surfaces: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        warn("couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


# --- textures ---------------------------------------------------------------------------------------

def library():
    """build/surfaces/library.json (the scanned sets, Tools/surfaces/fetch_scans.py) when it is there, else
    Data/Surfaces/library.json (all generated). The build's surface_scans step (Tools/release/builders.json)
    fetches and converts the scans first; a PC without them still builds, in the generated look."""
    merged = os.path.join(PROJECT, "build", "surfaces", "library.json")
    path = merged if os.path.exists(merged) else os.path.join(DATA, "library.json")
    with open(path) as f:
        lib = json.load(f)
    log("library %s: %d sets scanned (%s)" % (os.path.relpath(path, PROJECT), len(lib.get("scanned", [])),
                                               ", ".join(lib.get("scanned", [])) or "none: the generated look"))
    return lib


def source(fname):
    """A library file: from the repo root when library.json names it so (the merged one), else Data/Surfaces."""
    return os.path.join(PROJECT, fname) if fname.startswith(("build/", "Data/")) else os.path.join(DATA, fname)


def import_texture(fname, kind):
    """Data/Surfaces/<fname> as /Game/Vehicles/Surfaces/T_<stem>. kind: color (sRGB), normal, data (linear)."""
    name = "T_" + os.path.splitext(os.path.basename(fname))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", source(fname))
    t.set_editor_property("destination_path", DIR)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(DIR + "/" + name)
    if not tex:
        unreal.log_error("[DeadIron] surfaces: %s didn't import" % fname)
        return None
    if kind == "normal":
        try_set(tex, "srgb", False)
        cs = enum("TextureCompressionSettings", "TC_NORMALMAP")
        try_set(tex, "flip_green_channel", False)    # made DirectX, as Unreal wants
    elif kind == "data":
        try_set(tex, "srgb", False)
        cs = enum("TextureCompressionSettings", "TC_BC7", "TC_MASKS")
    else:
        try_set(tex, "srgb", True)
        cs = enum("TextureCompressionSettings", "TC_DEFAULT")
    if cs is not None:
        try_set(tex, "compression_settings", cs)
    mip = enum("TextureMipGenSettings", "TMGS_SHARPEN2", "TMGS_FROM_TEXTURE_GROUP")
    if mip is not None and kind != "normal":
        try_set(tex, "mip_gen_settings", mip)
    eal.save_loaded_asset(tex)
    return tex


def textures(lib):
    out = {}
    for name, meta in lib["sets"].items():
        f = meta["files"]
        out[name] = (import_texture(f["color"], "color"), import_texture(f["armh"], "data"),
                     import_texture(f["normal"], "normal"))
    for name, meta in lib["masks"].items():
        out[name] = import_texture(meta["files"]["mask"], "data")
    out["none"] = import_texture("none_M.png", "data")
    log("%d textures in %s" % (len(lib["sets"]) * 3 + len(lib["masks"]) + 1, DIR))
    return out


# --- materials --------------------------------------------------------------------------------------

def material(name):
    path = DIR + "/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            mel.delete_all_material_expressions(m)
            try:
                if mel.get_num_material_expressions(m) == 0:
                    return m
            except Exception:
                return m
        eal.delete_asset(path)
    return asset_tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())


class Graph:
    def __init__(self, m):
        self.m = m
        self.y = 0

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.m, cls, x, y)
        for k, v in props.items():
            try_set(e, k, v)
        return e

    def link(self, a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            warn("%s: couldn't wire %s" % (self.m.get_name(), pin or "?"))

    def num(self, name, x, y, v):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)

    def vec(self, name, x, y, rgba):
        return self.node(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                         default_value=unreal.LinearColor(*rgba))

    def const4(self, x, y, v):
        return self.node(unreal.MaterialExpressionConstant4Vector, x, y, constant=unreal.LinearColor(*v))

    def const2(self, x, y, a, b):
        return self.node(unreal.MaterialExpressionConstant2Vector, x, y, r=a, g=b)

    def uv(self, index, scale, x, y):
        tc = self.node(unreal.MaterialExpressionTextureCoordinate, x, y, coordinate_index=index)
        if scale == 1.0:
            return tc
        mul = self.node(unreal.MaterialExpressionMultiply, x + 150, y, const_b=scale)
        self.link(tc, mul, "A")
        return mul

    def sample(self, name, tex, uv, kind, x, y):
        st = {"color": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
              "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}.get(
                  kind, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        e = self.node(unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name,
                      sampler_type=st, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if tex:
            try_set(e, "texture", tex)
        self.link(uv, e, "UVs")
        return e

    def rgb(self, src, x, y):
        e = self.node(unreal.MaterialExpressionComponentMask, x, y, r=True, g=True, b=True, a=False)
        self.link(src, e)
        return e

    def pick(self, src, ch, x, y):
        e = self.node(unreal.MaterialExpressionComponentMask, x, y, r=ch == "r", g=ch == "g", b=ch == "b", a=ch == "a")
        self.link(src, e)
        return e

    def custom(self, code, inputs, x, y, out=None):
        c = self.node(unreal.MaterialExpressionCustom, x, y)
        try_set(c, "code", code)
        try_set(c, "output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT4)
        ins = []
        for n, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        try_set(c, "inputs", ins)
        for n, e in inputs:
            # (A texture sample's first pin is its RGB: the four-channel maps go in by their RGBA pin.)
            four = isinstance(e, unreal.MaterialExpressionTextureSampleParameter2D)
            self.link(e, c, n, "RGBA" if four else "")
        return c


def finish(m):
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    try:
        ok = mel.get_statistics(m).get_editor_property("num_pixel_shader_instructions") > 0
    except Exception:
        ok = True
    if not ok:
        # (Logged, not raised: the textures and the set instances still matter to the game, M_DIVehicleSurface
        # is built from them by the workshop builder.)
        unreal.log_error("[DeadIron] surfaces: %s doesn't compile (see LogMaterial / LogShaderCompilers above)" % m.get_name())


def surface_material(lib, tex):
    """M_DISurface: a painted steel part aged by age.hlsl."""
    m = material("M_DISurface")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)     # rust-through holes
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_static_lighting", True)
    try_set(m, "two_sided", True)                                # a rusted-through sheet shows its back
    g = Graph(m)
    uv1 = g.uv(1, 1.0, -3200, 2600)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, -3200, 2800, coordinate_index=0)
    inputs = []
    hs = []
    y = -2400
    for short, name in AGE_SETS:
        meta = lib["sets"][name]
        uv = g.uv(0, 100.0 / meta["tile_cm"], -3200, y)
        c, a, n = tex[name]
        inputs += [(short + "c", g.rgb(g.sample("T_%s_C" % name, c, uv, "color", -2800, y), -2500, y)),
                   (short + "a", g.sample("T_%s_ARMH" % name, a, uv, "data", -2800, y + 160)),
                   (short + ("N" if short == "PO" else "n"),
                    g.rgb(g.sample("T_%s_N" % name, n, uv, "normal", -2800, y + 320), -2500, y + 320))]
        hs += meta["height_mm"]
        y += 500
    hs += [0.0, 0.0]
    pack = [g.const4(-2500, 2400 + i * 80, tuple(hs[i * 4:i * 4 + 4])) for i in range(4)]
    pack.append(g.const2(-2500, 2720, hs[16], hs[17]))
    mw_uv = g.uv(0, 100.0 / lib["masks"]["masks_wear"]["tile_cm"], -3200, 3000)
    ma_uv = g.uv(0, 100.0 / lib["masks"]["masks_age"]["tile_cm"], -3200, 3150)
    inputs += [("Hs%d" % i, p) for i, p in enumerate(pack)]
    # The same scans again at the size of a flake or a chip (as ue_build_workshop.py's oxide_uv and chip_uv).
    oxide_uv = g.uv(0, 4.35, -3200, 4100)
    chip_uv = g.uv(0, 2.71, -3200, 4420)
    inputs += [("Grain", g.rgb(g.sample("FineOxide", tex["rust_heavy"][0], oxide_uv, "color", -2800, 4100), -2500, 4100)),
               ("GrainN", g.rgb(g.sample("FineOxideN", tex["rust_heavy"][2], oxide_uv, "normal", -2800, 4260), -2500, 4260)),
               ("Fleck", g.sample("FineAge", tex["masks_age"], chip_uv, "data", -2800, 4420)),
               ("PeelN", g.rgb(g.sample("FinePeel", tex["paint_old"][2], chip_uv, "normal", -2800, 4580), -2500, 4580))]
    inputs += [("MW", g.sample("T_masks_wear_M", tex["masks_wear"], mw_uv, "data", -2800, 3000)),
               ("MA", g.sample("T_masks_age_M", tex["masks_age"], ma_uv, "data", -2800, 3150)),
               ("Wear", g.sample("WearMap", tex["none"], uv1, "data", -2800, 3300)),
               ("Cond", g.num("Cond", -2800, 3460, 0.0)),
               ("Paint", g.rgb(g.vec("PaintColor", -2800, 3560, SCOUT_GREEN + (1.0,)), -2500, 3560)),
               ("Primer", g.rgb(g.vec("PrimerColor", -2800, 3680, PRIMER_GREY + (1.0,)), -2500, 3680)),
               # (The workshop's finishes are off here: the library's own paint, as the previews draw it.)
               ("Fin", g.const4(-2500, 3740, (0.3, 0.0, 0.0, 0.0))),
               ("WFin", g.const4(-2500, 3770, (0.3, 0.0, 0.0, 0.0))),
               ("WPaint", g.rgb(g.const4(-2800, 3790, SCOUT_GREEN + (1.0,)), -2500, 3790)),
               ("Work", g.sample("WorkMap", tex["none"], uv1, "data", -2800, 3800)),
               ("UV", uv0), ("Relief", g.num("Relief", -2800, 3960, 1.0))]
    with open(os.path.join(HERE, "age.hlsl"), encoding="utf-8") as f:
        code = f.read()
    outs = []
    for mode in range(3):
        c = code.replace("UV, Relief, Mode);", "UV, Relief, %d);" % mode)
        outs.append(g.custom(c, inputs, -1800, mode * 500))
    look, bent, rest = outs
    mel.connect_material_property(g.rgb(look, -1400, 0), "", M.MP_BASE_COLOR)
    mel.connect_material_property(g.pick(look, "a", -1400, 100), "", M.MP_ROUGHNESS)
    mel.connect_material_property(g.rgb(bent, -1400, 500), "", M.MP_NORMAL)
    mel.connect_material_property(g.pick(bent, "a", -1400, 600), "", M.MP_METALLIC)
    mel.connect_material_property(g.pick(rest, "r", -1400, 1000), "", M.MP_OPACITY_MASK)
    mel.connect_material_property(g.pick(rest, "g", -1400, 1100), "", M.MP_AMBIENT_OCCLUSION)
    finish(m)
    return m


def set_material(tex_any):
    """M_DISurfaceSet: one set on its own (UV0 in metres), tinted by Tint, its tile size a parameter."""
    m = material("M_DISurfaceSet")
    try_set(m, "used_with_nanite", True)
    # (The estate's scenes, ue_foliage.scene_materials, draw its instances on instanced meshes: without this the
    # game draws them all in the grey default material.)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_static_lighting", True)
    g = Graph(m)
    tc = g.node(unreal.MaterialExpressionTextureCoordinate, -1600, 0, coordinate_index=0)
    per = g.node(unreal.MaterialExpressionDivide, -1400, 0)
    g.link(tc, per, "A")
    g.link(g.num("TilesPerMetreInv", -1600, 120, 0.25), per, "B")     # the tile, in metres
    c, a, n = tex_any
    col = g.sample("Color", c, per, "color", -1100, 0)
    armh = g.sample("ARMH", a, per, "data", -1100, 250)
    nrm = g.sample("Normal", n, per, "normal", -1100, 500)
    tint = g.vec("Tint", -1100, -200, (1, 1, 1, 1))
    mul = g.node(unreal.MaterialExpressionMultiply, -800, 0)
    g.link(g.rgb(col, -950, 0), mul, "A")
    g.link(g.rgb(tint, -950, -200), mul, "B")
    mel.connect_material_property(mul, "", M.MP_BASE_COLOR)
    mel.connect_material_property(g.pick(armh, "g", -800, 250), "", M.MP_ROUGHNESS)
    mel.connect_material_property(g.pick(armh, "b", -800, 330), "", M.MP_METALLIC)
    mel.connect_material_property(g.pick(armh, "r", -800, 410), "", M.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(nrm, "", M.MP_NORMAL)
    finish(m)
    return m


def instance(name, parent):
    path = DIR + "/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset(name, DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    return mi


def save(mi):
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)


# Default tints for the sets that take one (linear): Dead Iron's own shades stay with each part's instance.
SET_TINTS = {"paint_gloss": SCOUT_GREEN, "paint_old": SCOUT_GREEN, "primer": PRIMER_GREY,
             "canvas_weave": (0.32, 0.30, 0.20)}


def test_panel(looks):
    """The previews' door panel, imported with the four looks on four copies' worth of instances."""
    src = os.path.join(DATA, "TestPanel", "test_panel.glb")
    wear = os.path.join(DATA, "TestPanel", "test_panel_wear.png")
    if not os.path.exists(src):
        warn("no test panel at %s (python3 Tools/surfaces/make_test_panel.py)" % src)
        return None
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", DIR)
    t.set_editor_property("destination_name", "SM_DISurfaceTestPanel")
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    asset_tools.import_asset_tasks([t])
    wtex = import_texture("TestPanel/test_panel_wear.png", "data") if os.path.exists(wear) else None
    mesh = unreal.load_asset(DIR + "/SM_DISurfaceTestPanel")
    if wtex:
        for mi in looks.values():
            mel.set_material_instance_texture_parameter_value(mi, "WearMap", wtex)
            save(mi)
    if isinstance(mesh, unreal.StaticMesh):
        mesh.set_material(0, looks["NonStarter"])
        eal.save_loaded_asset(mesh)
    return mesh


def shader_errors_shown():
    """A material that doesn't compile prints only "Failed to compile Material ... Default Material will be
    used" in a commandlet (build 24): with the shader development mode on, the compiler's own errors (file,
    line, what) go to the log too."""
    for cmd in ("r.ShaderDevelopmentMode 1", "r.ShaderCompiler.EmitWarningsOnLoad 1"):
        try:
            unreal.SystemLibrary.execute_console_command(None, cmd)
        except Exception:
            pass


def main():
    shader_errors_shown()
    lib = library()
    if not eal.does_directory_exist(DIR):
        eal.make_directory(DIR)
    tex = textures(lib)
    m = surface_material(lib, tex)
    looks = {}
    for name, cond in LOOKS.items():
        mi = instance("MI_DISurface_" + name, m)
        mel.set_material_instance_scalar_parameter_value(mi, "Cond", cond)
        save(mi)
        looks[name] = mi
    ms = set_material(tex["steel_bare"])
    n = 0
    for name, meta in lib["sets"].items():
        mi = instance("MI_DISurf_" + name, ms)
        c, a, nm = tex[name]
        mel.set_material_instance_texture_parameter_value(mi, "Color", c)
        mel.set_material_instance_texture_parameter_value(mi, "ARMH", a)
        mel.set_material_instance_texture_parameter_value(mi, "Normal", nm)
        mel.set_material_instance_scalar_parameter_value(mi, "TilesPerMetreInv", meta["tile_cm"] / 100.0)
        tint = SET_TINTS.get(name, (1.0, 1.0, 1.0))
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        save(mi)
        n += 1
    panel = test_panel(looks)
    unreal.log("DI SURFACES DONE: %d textures, M_DISurface with %d looks, %d set instances, test panel %s"
               % (len(lib["sets"]) * 3 + len(lib["masks"]) + 1, len(looks), n, "yes" if panel else "no"))


main()
