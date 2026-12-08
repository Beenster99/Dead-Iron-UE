"""The mud coat's material nodes (Docs/Mud.md). Not run on its own: Tools/wet/wet_nodes.py calls coat() for
every truck material it builds (the bare surfaces' M_DIVehicle_* and the paint's M_DIVehiclePaint), and
hands what it reads to the wet marks' APPLY node (Tools/wet/wet.hlsl), which draws the mud over the look.

Each part mesh of a truck tells its material where it is on her coat through custom primitive data, set by
UDIMudSubsystem (Source/DeadIron/Mud/DIMudSubsystem.h). Unset (a loose part, the bench) it all reads 0: no coat.

  25-28  MudCoatX    her x (across) as a covector of the part's frame, 0..1 across her coat box
  29-32  MudCoatZ    her z (along) likewise
  33     MudCoatTile her tile of /Game/Mud/RT_MudCoat, 1..16 (0: none)
  34     MudCoatH    her coat box's height, cm
  (10-13 WetPlane, her up and ground line, is the wet marks' own: Tools/wet/wet_nodes.py.)

Usage (from wet_nodes):
    import mud_nodes
    coat, on = mud_nodes.coat(m, x, y, local_position, wet_plane_float4)
    # coat: the atlas's texel (R thick, G wet, B lumpy), on: 1 where she has a coat
"""

import os

import unreal

mel = unreal.MaterialEditingLibrary
HERE = os.path.dirname(os.path.abspath(__file__))

ATLAS_DIR = "/Game/Mud"
ATLAS_NAME = "RT_MudCoat"
ATLAS_SIZE = 2048  # 16 tiles of 512 (UDIMudSubsystem::AtlasSize)
CPD_X, CPD_Z, CPD_TILE, CPD_H = 25, 29, 33, 34


def _set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as e:  # noqa: BLE001 - engine versions differ
        unreal.log_warning("[DeadIron] mud: %s.%s: %s" % (obj.get_name(), prop, e))


def _expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        _set(e, k, v)
    return e


def _section(text, name):
    out, on = [], False
    for line in text.splitlines():
        if line.startswith("//=="):
            on = line[4:].strip() == name
            continue
        if on:
            out.append(line)
    return "\n".join(out) + "\n"


def atlas():
    """/Game/Mud/RT_MudCoat, made if it isn't there (2048 square, RGBA8, clamped, cleared to nothing, writable by Niagara)."""
    path = ATLAS_DIR + "/" + ATLAS_NAME
    rt = None
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        rt = unreal.load_asset(path)
    if rt is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        rt = tools.create_asset(ATLAS_NAME, ATLAS_DIR, unreal.TextureRenderTarget2D, unreal.TextureRenderTargetFactoryNew())
    if rt is None:
        unreal.log_error("[DeadIron] mud: couldn't make " + path)
        return None
    _set(rt, "size_x", ATLAS_SIZE)
    _set(rt, "size_y", ATLAS_SIZE)
    _set(rt, "render_target_format", unreal.TextureRenderTargetFormat.RTF_RGBA8)
    _set(rt, "clear_color", unreal.LinearColor(0, 0, 0, 0))
    _set(rt, "address_x", unreal.TextureAddress.TA_CLAMP)
    _set(rt, "address_y", unreal.TextureAddress.TA_CLAMP)
    _set(rt, "auto_generate_mips", False)
    # The Niagara system NS_DIMudFling writes the coats into it (its Render Target 2D data interface): a UAV.
    _set(rt, "supports_uav", True)
    unreal.EditorAssetLibrary.save_loaded_asset(rt)
    return rt


def coat(m, x, y, pos, plane, parts=None):
    """The coat's texel for this pixel and whether she has one: (float4 node, scalar node), or (None, None).
    With a dict as parts, also leaves its covector nodes there ("Cx", "Cy") for the look."""
    rt = atlas()
    if rt is None:
        return None, None
    with open(os.path.join(HERE, "coat.hlsl"), "r", encoding="utf-8") as f:
        code = _section(f.read(), "COAT")

    def cpd(e, index):
        _set(e, "use_custom_primitive_data", True)
        _set(e, "primitive_data_index", index)
        return e

    def vec(name, i, dy):
        p = cpd(_expr(m, unreal.MaterialExpressionVectorParameter, x - 400, y + dy, parameter_name=name,
                      default_value=unreal.LinearColor(0, 0, 0, 0)), i)
        # UE 5.8: a VectorParameter's default output is RGB only; append its A for a float4.
        four = _expr(m, unreal.MaterialExpressionAppendVector, x - 250, y + dy)
        mel.connect_material_expressions(p, "", four, "A")
        mel.connect_material_expressions(p, "A", four, "B")
        return four

    def num(name, i, dy):
        return cpd(_expr(m, unreal.MaterialExpressionScalarParameter, x - 400, y + dy, parameter_name=name, default_value=0.0), i)

    nws = _expr(m, unreal.MaterialExpressionVertexNormalWS, x - 650, y - 150)
    nl = _expr(m, unreal.MaterialExpressionTransform, x - 400, y - 150,
               transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
               transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    mel.connect_material_expressions(nws, "", nl, "")

    c = _expr(m, unreal.MaterialExpressionCustom, x, y)
    _set(c, "code", code)
    _set(c, "description", "Mud: where on her coat (atlas uv, on, face)")
    _set(c, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = [("P", pos), ("Nl", nl), ("Cx", vec("MudCoatX", CPD_X, 0)), ("Cy", vec("MudCoatZ", CPD_Z, 150)),
              ("Plane", plane), ("Tile", num("MudCoatTile", CPD_TILE, 300)), ("H", num("MudCoatH", CPD_H, 400))]
    if parts is not None:
        parts["Cx"], parts["Cy"], parts["Nl"] = inputs[2][1], inputs[3][1], nl
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    _set(c, "inputs", ins)
    for n, e in inputs:
        if not mel.connect_material_expressions(e, "", c, n):
            unreal.log_warning("[DeadIron] mud: %s: couldn't wire %s" % (m.get_name(), n))

    uv = _expr(m, unreal.MaterialExpressionComponentMask, x + 250, y, r=True, g=True, b=False, a=False)
    mel.connect_material_expressions(c, "", uv, "")
    on = _expr(m, unreal.MaterialExpressionComponentMask, x + 250, y + 150, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(c, "", on, "")
    tex = _expr(m, unreal.MaterialExpressionTextureSampleParameter2D, x + 450, y, parameter_name="MudCoat", texture=rt,
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    mel.connect_material_expressions(uv, "", tex, "UVs")
    # The texel as RGBA (R thick, G wet, B lumpy, A any mud).
    rgba = _expr(m, unreal.MaterialExpressionAppendVector, x + 700, y)
    mel.connect_material_expressions(tex, "RGB", rgba, "A")
    mel.connect_material_expressions(tex, "A", rgba, "B")
    return rgba, on


# ---- The look (Tools/mud/mud_look.hlsl, mud_tint.hlsl; Docs/Mud.md "The look") -------------------------------

CPD_WHEEL, CPD_ARCH, CPD_BOX = 35, 0, 4
# 35     WetWheel   1 on a wheel's mesh (UDIWetSubsystem): the whole wheel wet, mud all round it
# 0-3    MudArch    her wheels along her coat box (front, middle or -1, rear; 0..1) and their radius, cm
# 4-7    MudBox     her coat box's length and width (cm), her hubs' height above her ground line (cm), and where on
#                   her the part is: 1000 x (0 outside, 1 her cab, 2 her engine bay) + her wheels' outside (cm)
#        (UDIMudSubsystem::PlaceParts, on her parts but never her wheels, whose 0-9 are the tyre squash's:
#        the squash moves nothing while its 8-9 read 0, as they do on every other part.)
#        (Unreal draws custom primitive data 0-35 only: 0.8.0's 36-43 read nothing, so it had no streaks
#        round the arches. Tools/ci/cpd_lint.py checks every index.)


def _read(name):
    with open(os.path.join(HERE, name), "r", encoding="utf-8") as f:
        return f.read()


def _custom(m, x, y, code, inputs, desc, out=None):
    c = _expr(m, unreal.MaterialExpressionCustom, x, y)
    _set(c, "code", code)
    _set(c, "description", desc)
    _set(c, "output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    _set(c, "inputs", ins)
    for n, e in inputs:
        if not mel.connect_material_expressions(e, "", c, n):
            unreal.log_warning("[DeadIron] mud: %s: couldn't wire %s" % (m.get_name(), n))
    return c


def _cpd_vec(m, x, y, name, index):
    p = _expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(0, 0, 0, 0))
    _set(p, "use_custom_primitive_data", True)
    _set(p, "primitive_data_index", index)
    # UE 5.8: a VectorParameter's default output is RGB only; append its A for a float4.
    four = _expr(m, unreal.MaterialExpressionAppendVector, x + 150, y)
    mel.connect_material_expressions(p, "", four, "A")
    mel.connect_material_expressions(p, "A", four, "B")
    return four


def wheel_flag(m, x, y):
    """The WetWheel scalar (35): 1 on a wheel's mesh."""
    e = _expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name="WetWheel", default_value=0.0)
    _set(e, "use_custom_primitive_data", True)
    _set(e, "primitive_data_index", CPD_WHEEL)
    return e


class Look:
    """The MUD node's inputs, made once per material; mud(mode, bent) makes a MUD node, tint(mud) its colour."""

    def __init__(self, m, x, y, pos, nl, plane, cx, cy, lo, hi, coat, coat_on, wet, whl):
        self.m, self.x, self.y = m, x, y
        self.code = _read("mud_look.hlsl")
        self.tint_code = _read("mud_tint.hlsl")
        self.nl = nl
        self.ins = [("P", pos), ("Nl", nl), None, ("Plane", plane), ("Cx", cx), ("Cy", cy), ("Lo", lo), ("Hi", hi),
                    ("Coat", coat), ("CoatOn", coat_on), ("Wet", wet), ("Whl", whl),
                    ("Arch", _cpd_vec(m, x - 400, y + 1400, "MudArch", CPD_ARCH)),
                    ("Box", _cpd_vec(m, x - 400, y + 1550, "MudBox", CPD_BOX))]

    def mud(self, mode, bent=None):
        k = _expr(self.m, unreal.MaterialExpressionConstant, self.x, self.y + 1700 + mode * 80, r=float(mode))
        ins = list(self.ins)
        ins[2] = ("Bent", bent if bent is not None else self.nl)
        return _custom(self.m, self.x + 250, self.y + 1300 + mode * 300, self.code, ins + [("Mode", k)],
                       "Mud: the look (cover, wet, thick, tone)" if mode == 0 else "Mud: relief (bent normal)")

    def tint(self, mud):
        return _custom(self.m, self.x + 500, self.y + 1300, self.tint_code, [("Mud", mud)], "Mud: colour, roughness")
