"""Water's marks on a truck's surfaces, as material nodes (Docs/Wet.md). Not run on its own: the truck
materials' builders call it (Tools/ue_build_vehicle_materials.py for the bare surfaces, Tools/ue_build_workshop.py
for M_DIVehiclePaint), so the nodes are rebuilt with the material each time (nothing separate to go stale).

Each part mesh of a truck gets its marks through custom primitive data, set by UDIWetSubsystem from the
host's FBodyWet (Source/DeadIron/Sim/Wet/BodyWet.h). With nothing set it all reads 0, so a loose part, a
part on the bench or a wheel off her looks exactly as before:

  10-13  WetPlane   her up in the part's own frame (unit), and her ground line's offset along it (cm)
  14     WetLine    cm above her ground line the water reached
  15     WetAmount  how wet below the line (1 just out of the water .. 0 dry)
  16     WetRain    wet all over from rain
  17-20  WetDirtLo  dirt in bands of 25 cm from her ground line up: below 0 washed cleaner than her
  21-24  WetDirtHi  own grime/dust, above 0 fresh mud caked on

(0-9 are the tyre squash's, Docs/VehicleLook.md; 25-34 the mud coat's, Tools/mud/mud_nodes.py.)

Usage, in a builder:
    import wet_nodes
    w = wet_nodes.Wet(m, x, y)                 # the inputs and the state (one custom node)
    grime = w.washed(grime_param)              # a grime or dust amount, less what the water took off
    look, metal = w.apply(look_float4, metal_scalar, porous)   # after the material's own look
    bent = w.bend(bent_float3)                 # the part-frame normal, flattened and bent by the mud
Then connect `look` (rgb colour, a roughness) and `metal` where the material's own went, and `bent` (sent
to the world) to the normal.
  35     WetWheel   1 on a wheel's mesh: the whole wheel wet (Tools/wet/tyre_wet.hlsl), mud all round it
"""

import os
import sys

import unreal

# The mud coat (Tools/mud/mud_nodes.py, Docs/Mud.md) is read here too: the APPLY node draws it with the band mud.
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mud"))
import mud_nodes  # noqa: E402

mel = unreal.MaterialEditingLibrary
HERE = os.path.dirname(os.path.abspath(__file__))

CPD_PLANE, CPD_LINE, CPD_WET, CPD_RAIN, CPD_LO, CPD_HI = 10, 14, 15, 16, 17, 21

# How much water darkens each kind of surface (the more porous or rough, the darker it goes wet).
POROUS = {"Steel": 0.5, "BlackMetal": 0.4, "Brass": 0.2, "Rubber": 0.6, "Canvas": 1.0, "Wood": 1.0,
          "Glass": 0.0, "Lens": 0.0, "Paint": 0.35}


def _read(name):
    with open(os.path.join(HERE, name), "r", encoding="utf-8") as f:
        return f.read()


def _section(text, name):
    """The part of wet.hlsl between '//== name' and the next '//==' line."""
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
        unreal.log_warning("[DeadIron] wet: %s.%s: %s" % (obj.get_name(), prop, e))


def _expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        _set(e, k, v)
    return e


def _custom(m, x, y, code, inputs, desc):
    c = _expr(m, unreal.MaterialExpressionCustom, x, y)
    _set(c, "code", code)
    _set(c, "description", desc)
    _set(c, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    _set(c, "inputs", ins)
    for n, e in inputs:
        if not mel.connect_material_expressions(e, "", c, n):
            unreal.log_warning("[DeadIron] wet: %s: couldn't wire %s" % (m.get_name(), n))
    return c


def _mask(m, x, y, src, r, g, b, a):
    e = _expr(m, unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
    mel.connect_material_expressions(src, "", e, "")
    return e


class Wet:
    def __init__(self, m, x, y):
        self.m, self.x, self.y = m, x, y
        self.code = _read("wet.hlsl")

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
            return cpd(_expr(m, unreal.MaterialExpressionScalarParameter, x - 400, y + dy, parameter_name=name,
                             default_value=0.0), i)

        self.pos = _expr(m, unreal.MaterialExpressionLocalPosition, x - 400, y - 100)
        self.nws = _expr(m, unreal.MaterialExpressionVertexNormalWS, x - 400, y - 200)
        plane = vec("WetPlane", CPD_PLANE, 0)
        line, wet, rain = num("WetLine", CPD_LINE, 150), num("WetAmount", CPD_WET, 250), num("WetRain", CPD_RAIN, 350)
        lo, hi = vec("WetDirtLo", CPD_LO, 450), vec("WetDirtHi", CPD_HI, 600)
        # A wheel (35): wet all round, not to a level line (Tools/wet/tyre_wet.hlsl).
        whl = mud_nodes.wheel_flag(m, x - 400, y + 750)
        tyre = _custom(m, x - 200, y + 750, _read("tyre_wet.hlsl"),
                       [("P", self.pos), ("Plane", plane), ("Line", line), ("Wet", wet), ("Rain", rain), ("Whl", whl)],
                       "Wet: a wheel's wet (-1 not a wheel)")
        _set(tyre, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        ins = [("P", self.pos), ("Nw", self.nws), ("Plane", plane), ("Line", line), ("Wet", wet), ("Rain", rain),
               ("Lo", lo), ("Hi", hi), ("Tyre", tyre)]
        self.state = _custom(m, x, y, _section(self.code, "STATE"), ins, "Wet: state (wet, dirt, rain beads, height)")
        # The mud flung onto her (its own coat); without the coat's atlas, none.
        parts = {}
        self.coat, self.coat_on = mud_nodes.coat(m, x, y + 900, self.pos, plane, parts)
        if self.coat is None:
            self.coat = _expr(m, unreal.MaterialExpressionConstant4Vector, x, y + 900, constant=unreal.LinearColor(0, 0, 0, 0))
            self.coat_on = _expr(m, unreal.MaterialExpressionConstant, x, y + 1000, r=0.0)
            zero = _expr(m, unreal.MaterialExpressionConstant4Vector, x, y + 1100, constant=unreal.LinearColor(0, 0, 0, 0))
            nl = _expr(m, unreal.MaterialExpressionTransform, x - 200, y + 1100,
                       transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                       transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
            mel.connect_material_expressions(self.nws, "", nl, "")
            parts = {"Cx": zero, "Cy": zero, "Nl": nl}
        # The mud's look over all of it (Tools/mud/mud_look.hlsl): band mud, the coat and the flicks.
        wet_x = _mask(m, x + 250, y + 1200, self.state, True, False, False, False)
        self.look = mud_nodes.Look(m, x, y + 1200, self.pos, parts["Nl"], plane, parts["Cx"], parts["Cy"], lo, hi,
                                   self.coat, self.coat_on, wet_x, whl)

    def washed(self, amount):
        """A grime or dust amount less what the water has washed off (Dirt below 0)."""
        return _custom(self.m, self.x + 250, self.y - 300, _section(self.code, "WASHED"),
                       [("Amount", amount), ("S", self.state)], "Wet: washed grime")

    def apply(self, look, metal, porous):
        """The marks over a look (rgb colour, a roughness) and its metalness: (look, metal) out."""
        p = _expr(self.m, unreal.MaterialExpressionConstant, self.x + 200, self.y + 300, r=float(porous))
        mud = self.look.mud(0)
        tint = self.look.tint(mud)
        outs = []
        for mode in range(2):
            k = _expr(self.m, unreal.MaterialExpressionConstant, self.x + 200, self.y + 400 + mode * 80, r=float(mode))
            outs.append(_custom(self.m, self.x + 450, self.y + mode * 250, _section(self.code, "APPLY"),
                                [("Look", look), ("Metal", metal), ("S", self.state), ("P", self.pos),
                                 ("Porous", p), ("Mode", k), ("Mud", mud), ("Tint", tint)], "Wet: marks"))
        return outs[0], _mask(self.m, self.x + 700, self.y + 250, outs[1], True, False, False, False)

    def bend(self, bent):
        """The surface's bent normal (float3, the part's frame) flattened under mud and bent by its relief."""
        return _mask(self.m, self.x + 800, self.y + 1600, self.look.mud(1, bent), True, True, True, False)
