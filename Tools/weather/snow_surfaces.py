"""The lying snow, the marks in it and in the mud, and the rain running off, put into the surfaces' own
materials (Docs/Weather.md "Lying snow"; the code is Tools/weather/snow_surface.hlsl).

add_snow(material, kind, displace) lays the snow between what a material worked out (its base colour,
roughness and normal) and its outputs; the material is then recompiled and saved by the caller. kind 0 is
the ground (marks and prints), 1 a building or a block (roofs, walls' tops), 2 a truck's paint. displace:
"nanite" gives the ground real depth by Nanite tessellation (Displacement, 120 cm full scale), "wpo" lifts
the vertices (the rut patch, not Nanite), None colours only.

Every material it touches gets Specular 0.47: the lying snow's post-process (M_DISnowCover) leaves those
pixels alone, since they draw their own snow.

apply_all() does it to every surface that should have it and exists (Tools/ue_build_weather.py runs it last);
the builders that make those materials call add_snow themselves, so rebuilding one keeps its snow.
"""
import os

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
HERE = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Tools", "weather")
WEATHER_MPC = "/Game/Weather/MPC_Weather"
TRACKS = "/Game/Weather/RT_DISnowTracks"
COVER = "/Game/Weather/RT_DISnowCover"
MARK = 0.47          # the Specular that tells M_DISnowCover a surface draws its own snow
FULL_CM = 120.0      # the displacement's full scale
DESC = "DI snow look"
DEPTH_DESC = "DI snow depth"

# (material, kind, displace): the surfaces that carry their own snow.
SURFACES = (
    ("/Game/Map/M_EstateGround", 0, "nanite"),
    ("/Game/Map/M_BakedGround", 0, "nanite"),
    ("/Game/Ground/M_GroundPatch", 0, "wpo"),
    ("/Game/Yard/Materials/M_GreyBox", 1, None),
    ("/Game/Shed/Materials/M_ShedSurface", 1, None),
    ("/Game/Workshop/Materials/M_DIVehiclePaint", 2, None),
    ("/Game/Workshop/Materials/M_DIVehicleSurface", 2, None),
)


def log(msg):
    unreal.log("[DeadIron] snow surfaces: " + msg)


def _sections():
    out, now = {}, None
    with open(os.path.join(HERE, "snow_surface.hlsl"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("//=="):
                now = line[4:].strip()
                out[now] = ""
            elif now:
                out[now] += line
    for k in ("STATE", "LOOK"):
        out[k] = out[k].replace("//@noise", out["NOISE"])
    return out


def _prop(name):
    return getattr(unreal.MaterialProperty, name, None)


def _input(m, prop):
    """What feeds a material output now: (node, output name), or (None, "")."""
    try:
        node = mel.get_material_property_input_node(m, prop)
    except Exception:  # noqa: BLE001
        return None, ""
    if node is None:
        return None, ""
    out = ""
    fn = getattr(mel, "get_material_property_input_node_output_name", None)
    if fn is not None:
        try:
            out = fn(m, prop) or ""
        except Exception:  # noqa: BLE001
            out = ""
    return node, out


def _try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception:  # noqa: BLE001
        return False


class _G:
    def __init__(self, m):
        self.m = m
        self.y = -3000

    def node(self, cls, x=-2600, **props):
        e = mel.create_material_expression(self.m, cls, x, self.y)
        self.y += 120
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            unreal.log_warning("[DeadIron] snow surfaces: couldn't link %s.%s to %s.%s in %s" % (
                a.get_name(), out, b.get_name(), pin, self.m.get_name()))

    def const(self, v):
        if isinstance(v, (tuple, list)):
            return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(v[0], v[1], v[2], 1.0))
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def mpc(self, coll, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=coll, parameter_name=name)

    def append(self, a, b):
        n = self.node(unreal.MaterialExpressionAppendVector)
        self.link(a, n, "A")
        self.link(b, n, "B")
        return n

    def custom(self, code, out_type, names, extra=()):
        c = self.node(unreal.MaterialExpressionCustom, -1800)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        c.set_editor_property("description", DESC)
        ins = []
        for n in names:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        c.set_editor_property("inputs", ins)
        if extra:
            outs = []
            for n, t in extra:
                co = unreal.CustomOutput()
                co.set_editor_property("output_name", n)
                co.set_editor_property("output_type", t)
                outs.append(co)
            c.set_editor_property("additional_outputs", outs)
        return c


def has_snow(m):
    node, _ = _input(m, unreal.MaterialProperty.MP_BASE_COLOR)
    try:
        return node is not None and isinstance(node, unreal.MaterialExpressionCustom) and node.get_editor_property("description") == DESC
    except Exception:  # noqa: BLE001
        return False


def add_snow(m, kind, displace=None):
    """Lays the snow into material m (see the module's notes). Returns True when it's there."""
    if m is None:
        return False
    if has_snow(m):
        return True
    coll = unreal.load_asset(WEATHER_MPC) if eal.does_asset_exist(WEATHER_MPC) else None
    tracks = unreal.load_asset(TRACKS) if eal.does_asset_exist(TRACKS) else None
    cover = unreal.load_asset(COVER) if eal.does_asset_exist(COVER) else None
    if coll is None or tracks is None or cover is None:
        unreal.log_warning("[DeadIron] snow surfaces: no MPC_Weather, RT_DISnowTracks or RT_DISnowCover (run Tools/ue_build_weather.py): %s has no snow of its own" % m.get_name())
        return False
    code = _sections()
    M = unreal.MaterialProperty
    F1, F3, F4 = (unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    base, base_out = _input(m, M.MP_BASE_COLOR)
    rough, rough_out = _input(m, M.MP_ROUGHNESS)
    nrm, nrm_out = _input(m, M.MP_NORMAL)
    wpo, wpo_out = _input(m, M.MP_WORLD_POSITION_OFFSET)
    g = _G(m)
    if base is None:
        base, base_out = g.const((0.5, 0.5, 0.5)), ""
    if rough is None:
        rough, rough_out = g.const(0.5), ""
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    eye = g.node(unreal.MaterialExpressionCameraPositionWS)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    bands = g.append(g.append(g.append(g.mpc(coll, "SnowB0"), g.mpc(coll, "SnowB1")), g.mpc(coll, "SnowB2")), g.mpc(coll, "SnowB3"))
    # (How hard it drifts, as the sim works it: DIWeather.cpp SnowWindOf, (the sway - 0.3) / 1.5.)
    sway = g.node(unreal.MaterialExpressionSubtract, const_b=0.3)
    g.link(g.mpc(coll, "Wind"), sway, "A")
    blow = g.node(unreal.MaterialExpressionDivide, const_b=1.5)
    g.link(sway, blow, "A")
    blow01 = g.node(unreal.MaterialExpressionSaturate)
    g.link(blow, blow01)
    wind = g.append(g.append(g.mpc(coll, "WindX"), g.mpc(coll, "WindY")), blow01)
    kind_c = g.const(kind)
    linear = getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_LINEAR_COLOR", None)
    t_tracks = g.node(unreal.MaterialExpressionTextureObject, texture=tracks)
    t_cover = g.node(unreal.MaterialExpressionTextureObject, texture=cover)
    for t in (t_tracks, t_cover):
        if linear is not None:
            _try_set(t, "sampler_type", linear)
    state = g.custom(code["STATE"], F4, ["WP", "Eye", "N", "Bands", "B4", "Wind", "Kind", "Tracks", "Cover"])
    for name, src in (("WP", wp), ("Eye", eye), ("N", vn), ("Bands", bands), ("B4", g.mpc(coll, "SnowB4")), ("Wind", wind),
                      ("Kind", kind_c), ("Tracks", t_tracks), ("Cover", t_cover)):
        g.link(src, state, name)
    look = g.custom(code["LOOK"], F3, ["State", "Base", "RoughIn", "WP", "Eye", "N", "Slush", "Fresh", "Wetness", "Rain", "Time",
                                        "Kind", "Tracks"],
                    extra=(("Rough", F1), ("NrmW", F3), ("Amt", F1)))
    g.link(state, look, "State")
    g.link(base, look, "Base", base_out)
    g.link(rough, look, "RoughIn", rough_out)
    for name, src in (("WP", wp), ("Eye", eye), ("N", vn), ("Slush", g.mpc(coll, "Slush")), ("Fresh", g.mpc(coll, "SnowFresh")),
                      ("Wetness", g.mpc(coll, "Wetness")), ("Rain", g.mpc(coll, "Rain")), ("Time", g.mpc(coll, "Time")),
                      ("Kind", kind_c), ("Tracks", t_tracks)):
        g.link(src, look, name)
    # The normal: the snow's, the prints' and the runoff's (world) over the material's own, by Amt.
    tangent = True
    try:
        tangent = bool(m.get_editor_property("tangent_space_normal"))
    except Exception:  # noqa: BLE001
        pass
    snow_n = look
    snow_n_out = "NrmW"
    if tangent:
        to_t = g.node(unreal.MaterialExpressionTransform,
                      transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                      transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        g.link(look, to_t, "", "NrmW")
        snow_n, snow_n_out = to_t, ""
    if nrm is None:
        nrm, nrm_out = (g.const((0.0, 0.0, 1.0)) if tangent else vn), ""
    mix = g.node(unreal.MaterialExpressionLinearInterpolate, -1400)
    g.link(nrm, mix, "A", nrm_out)
    g.link(snow_n, mix, "B", snow_n_out)
    g.link(look, mix, "Alpha", "Amt")
    mel.connect_material_property(look, "", M.MP_BASE_COLOR)
    mel.connect_material_property(look, "Rough", M.MP_ROUGHNESS)
    mel.connect_material_property(mix, "", M.MP_NORMAL)
    mel.connect_material_property(g.const(MARK), "", M.MP_SPECULAR)
    # Depth.
    depth = g.node(unreal.MaterialExpressionComponentMask, -1400, r=False, g=True, b=False, a=False)
    g.link(state, depth)
    if displace == "nanite":
        if _displace(g, m, depth):
            pass
        else:
            unreal.log_warning("[DeadIron] snow surfaces: %s: couldn't set Nanite tessellation (build the editor first): the snow's depth is drawn flat" % m.get_name())
    elif displace == "wpo":
        up = g.append(g.append(g.const(0.0), g.const(0.0)), depth)
        if wpo is not None:
            add = g.node(unreal.MaterialExpressionAdd, -1200)
            g.link(wpo, add, "A", wpo_out)
            g.link(up, add, "B")
            up = add
        mel.connect_material_property(up, "", M.MP_WORLD_POSITION_OFFSET)
    log("%s: snow of its own (kind %d%s)" % (m.get_name(), kind, ", " + displace if displace else ""))
    return True


def _nodes(m):
    for get in (lambda: mel.get_material_expressions(m),
                lambda: m.get_editor_only_data().get_editor_property("expression_collection").get_editor_property("expressions"),
                lambda: m.get_editor_property("expressions")):
        try:
            nodes = get()
            if nodes is not None:
                return [n for n in nodes if n is not None]
        except Exception:  # noqa: BLE001
            pass
    return []


def _tessellated(m):
    """Whether the snow's depth already drives the displacement (its node is marked)."""
    for n in _nodes(m):
        try:
            if n.get_editor_property("desc") == DEPTH_DESC:
                return True
        except Exception:  # noqa: BLE001
            pass
    return False


def _displace_again(m):
    """A material that has its snow but not yet its depth (built before the engine's switch could be reached)."""
    state = None
    for n in _nodes(m):
        try:
            if isinstance(n, unreal.MaterialExpressionCustom) and n.get_editor_property("description") == DESC \
                    and n.get_editor_property("output_type") == unreal.CustomMaterialOutputType.CMOT_FLOAT4:
                state = n
        except Exception:  # noqa: BLE001
            pass
    builder = getattr(unreal, "DIWeatherNiagaraBuilder", None)
    if state is None or builder is None:
        return False
    g = _G(m)
    depth = g.node(unreal.MaterialExpressionComponentMask, -1400, r=False, g=True, b=False, a=False)
    g.link(state, depth)
    return _displace(g, m, depth)


RUTS_FN = "MF_GroundRuts"


def _ruts_call(m):
    """The material's call of MF_GroundRuts (Tools/ue_build_ground.py), if it draws ruts, and whether it gives their depth."""
    for n in _nodes(m):
        try:
            if isinstance(n, unreal.MaterialExpressionMaterialFunctionCall):
                fn = n.get_editor_property("material_function")
                if fn is not None and fn.get_name() == RUTS_FN:
                    return n
        except Exception:  # noqa: BLE001
            pass
    return None


def _displace(g, m, snow_cm):
    """The ground's real depth by Nanite tessellation: the lying snow's depth (cm) and, where the material draws
    ruts, their depth too (deep mud, Docs/Ground.md: MF_GroundRuts' Depth, cm, down as well as up). Displacement
    is 0..1 about a middle of 0.5 over twice FULL_CM, so nothing is no offset, FULL_CM of snow is FULL_CM up, and
    a rut goes down to -FULL_CM. (Python can't reach the Displacement output or the tessellation switch: the
    game's editor code does it.)"""
    builder = getattr(unreal, "DIWeatherNiagaraBuilder", None)
    if builder is None:
        return False
    total = snow_cm
    ruts = _ruts_call(m)
    if ruts is not None:
        add = g.node(unreal.MaterialExpressionAdd, -1300)
        g.link(snow_cm, add, "A")
        g.link(ruts, add, "B", "Depth")
        total = add
    share = g.node(unreal.MaterialExpressionDivide, -1200, const_b=2.0 * FULL_CM)
    g.link(total, share, "A")
    mid = g.node(unreal.MaterialExpressionAdd, -1150, const_b=0.5)
    g.link(share, mid, "A")
    sat = g.node(unreal.MaterialExpressionSaturate, -1100, desc=DEPTH_DESC)
    g.link(mid, sat)
    ok = False
    if hasattr(builder, "set_ground_displacement"):
        ok = builder.set_ground_displacement(m, sat, 2.0 * FULL_CM, 0.5)
    if ok:
        log("%s: Nanite tessellation displaced by the snow's depth%s (+-%.0f cm)" % (m.get_name(), " and the ruts'" if ruts is not None else "", FULL_CM))
    return ok


def _refresh_code(m):
    """Puts snow_surface.hlsl's current STATE and LOOK into a material that has its snow. True if any changed."""
    code = _sections()
    changed = False
    for n in _nodes(m):
        try:
            if not isinstance(n, unreal.MaterialExpressionCustom) or n.get_editor_property("description") != DESC:
                continue
            want = code["STATE"] if n.get_editor_property("output_type") == unreal.CustomMaterialOutputType.CMOT_FLOAT4 else code["LOOK"]
            if n.get_editor_property("code") != want:
                n.set_editor_property("code", want)
                changed = True
        except Exception:  # noqa: BLE001
            pass
    return changed


def apply_all():
    """add_snow on every surface in SURFACES that exists; recompiled and saved. Returns (done, missing)."""
    done, missing = [], []
    for path, kind, displace in SURFACES:
        if not eal.does_asset_exist(path):
            missing.append(path)
            continue
        m = unreal.load_asset(path)
        if not isinstance(m, unreal.Material):
            missing.append(path)
            continue
        if has_snow(m):
            changed = _refresh_code(m)
            if displace == "nanite" and not _tessellated(m) and _displace_again(m):
                changed = True
            # (Its displacement faded out with distance: the person's outdoor frame-rate choice, 19 Dec,
            # Docs/Performance.md. Materials built before it get it here.)
            builder = getattr(unreal, "DIWeatherNiagaraBuilder", None)
            if displace == "nanite" and builder is not None and hasattr(builder, "fade_ground_displacement") \
                    and builder.fade_ground_displacement(m):
                log("%s: displacement fades out with distance" % m.get_name())
                changed = True
            if changed:
                log("%s: snow code brought up to date" % m.get_name())
                mel.recompile_material(m)
                eal.save_loaded_asset(m)
            done.append(path)
            continue
        if add_snow(m, kind, displace):
            mel.recompile_material(m)
            eal.save_loaded_asset(m)
            done.append(path)
        else:
            missing.append(path)
    log("%d surfaces carry their own snow%s" % (len(done), ("; not there: " + ", ".join(missing)) if missing else ""))
    return done, missing
