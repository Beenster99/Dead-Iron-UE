"""Oil on her engine's pieces, as material nodes (Docs/OilLeaks.md). Not run on its own: the truck materials'
builders call it after the water's marks (Tools/ue_build_vehicle_materials.py for the bare surfaces,
Tools/ue_build_workshop.py for M_DIVehiclePaint), so the nodes are rebuilt with the material each time.

Leak/DIOilLook sets these on each engine piece's dynamic material instances (they are plain parameters, not
custom primitive data: 0-34 are all taken). With nothing set OilOn is 0 and the look is as it came in, so
every other part, and a clean engine, look exactly as before.

  OilOn          1 while the piece has oil on it
  OilA0..3       a run's stretch: its top (xyz, cm, the piece's own frame) and its width (w, cm)
  OilB0..3       its foot (xyz)
  OilFresh       how far down each stretch fresh oil reaches (0..1, from its top), x..w for stretches 0..3
  OilGrime       how far old grime does
  OilBand0..1    a band round a joint: its height (x, cm), half its depth (y), fresh (z), grime (w)
  OilSpotOn      1 while oil the can sprayed is on it (Leak/DIOilSpots; any part with these nodes)
  OilSpotA0..3   a sprayed spot: where the jet met it (xyz, cm, the part's own frame), its half width (w, cm)
  OilSpotB0..3   the foot of its run (xyz), the film's gloss 0..1 (w)
  OilSpotDark    how dark each spot has soaked the surface (x..w for spots 0..3)

Usage, in a builder:
    import oil_nodes
    look, metal = oil_nodes.apply(m, x, y, look_float4, metal_scalar)
"""

import os

import unreal

mel = unreal.MaterialEditingLibrary
HERE = os.path.dirname(os.path.abspath(__file__))


def _section(name):
    with open(os.path.join(HERE, "oil.hlsl"), "r", encoding="utf-8") as f:
        text = f.read()
    out, on = [], False
    for line in text.splitlines():
        if line.startswith("//=="):
            on = line[4:].strip() == name
            continue
        if on:
            out.append(line)
    return "\n".join(out) + "\n"


def _set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as e:  # noqa: BLE001 - engine versions differ
        unreal.log_warning("[DeadIron] oil: %s.%s: %s" % (obj.get_name(), prop, e))


def _expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        _set(e, k, v)
    return e


def _vec(m, name, x, y):
    p = _expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(0, 0, 0, 0))
    _set(p, "group", "Oil")
    # UE 5.8: a VectorParameter's default output is RGB only; append its A for a float4.
    four = _expr(m, unreal.MaterialExpressionAppendVector, x + 150, y)
    mel.connect_material_expressions(p, "", four, "A")
    mel.connect_material_expressions(p, "A", four, "B")
    return four


def apply(m, x, y, look, metal):
    """The oil over a look (rgb colour, a roughness) and its metalness: (look, metal) out."""
    pos = _expr(m, unreal.MaterialExpressionLocalPosition, x - 400, y - 100)
    on = _expr(m, unreal.MaterialExpressionScalarParameter, x - 400, y, parameter_name="OilOn", default_value=0.0)
    _set(on, "group", "Oil")
    ins = [("Look", look), ("Metal", metal), ("P", pos), ("OilOn", on)]
    dy = 100
    for k in range(4):
        ins.append(("A%d" % k, _vec(m, "OilA%d" % k, x - 400, y + dy)))
        dy += 100
        ins.append(("B%d" % k, _vec(m, "OilB%d" % k, x - 400, y + dy)))
        dy += 100
    ins.append(("F", _vec(m, "OilFresh", x - 400, y + dy)))
    ins.append(("G", _vec(m, "OilGrime", x - 400, y + dy + 100)))
    ins.append(("Band0", _vec(m, "OilBand0", x - 400, y + dy + 200)))
    ins.append(("Band1", _vec(m, "OilBand1", x - 400, y + dy + 300)))
    # Oil sprayed on it by the can (Leak/DIOilSpots): its own switch, so the leaks' OilOn never clears it.
    spot = _expr(m, unreal.MaterialExpressionScalarParameter, x - 700, y, parameter_name="OilSpotOn", default_value=0.0)
    _set(spot, "group", "Oil")
    ins.append(("SpotOn", spot))
    for k in range(4):
        ins.append(("SA%d" % k, _vec(m, "OilSpotA%d" % k, x - 700, y + 100 + k * 200)))
        ins.append(("SB%d" % k, _vec(m, "OilSpotB%d" % k, x - 700, y + 200 + k * 200)))
    ins.append(("SDark", _vec(m, "OilSpotDark", x - 700, y + 900)))
    outs = []
    code = _section("APPLY")
    for mode in range(2):
        k = _expr(m, unreal.MaterialExpressionConstant, x - 100, y + 1800 + mode * 80, r=float(mode))
        c = _expr(m, unreal.MaterialExpressionCustom, x, y + mode * 250)
        _set(c, "code", code)
        _set(c, "description", "Oil: fresh and grime")
        _set(c, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
        cis = []
        for n, _ in ins + [("Mode", k)]:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            cis.append(ci)
        _set(c, "inputs", cis)
        for n, e in ins + [("Mode", k)]:
            if not mel.connect_material_expressions(e, "", c, n):
                unreal.log_warning("[DeadIron] oil: %s: couldn't wire %s" % (m.get_name(), n))
        outs.append(c)
    metal_out = _expr(m, unreal.MaterialExpressionComponentMask, x + 250, y + 250, r=True, g=False, b=False, a=False)
    mel.connect_material_expressions(outs[1], "", metal_out, "")
    return outs[0], metal_out
