"""The estate's water material, M_EstateWater (MI_Burn, MI_Sea): built by Tools/map/ue_build_estate.py,
which calls build() here (the water thread's own, Docs/Water.md "The water's look").

Single Layer Water. On top of the map's first water (travelling waves, peat-brown burns, the spate's lift):
- the burns' waves run downstream at the burn's own current (TEXCOORD_1.x, m/s, baked by
  Tools/water/ford_water.py), two phases cross-faded so a varying speed never tears the pattern;
- foam on the fast water and the shallows (TEXCOORD_1.y depth), along the banks, and where things
  churn it (the ripples' foam);
- rain rings on the water when it rains (MPC_Weather Rain);
- THE RIPPLES: the reactive height field round the action (Source/DeadIron/Water/DIWaterRipples), a
  256 x 256 RGBA16F texture "Ripples" (height m, slope x, slope y, foam) over the square RippleX0,
  RippleY0 (Unreal cm, its -X -Y corner), RippleSize cm, RippleOn 0/1. Its slopes bend the normals
  everywhere; on the fords' dense stretches (TEXCOORD_2.x) its height also moves the surface (the bow
  wave and wake stand up), never on the plain ribbon or at a stretch's ends, so nothing opens a gap.
The ripples' actor gives the water meshes a dynamic instance and sets those five each frame.
"""
import os

import unreal

DEFAULT_RIPPLES = "/Engine/EngineResources/Black"

# A rain ring field: p in metres (world x y), t seconds, rain 0..1, flow m/s. Returns the slope (dh/dx, dh/dy).
# Real rain on still water: each drop makes a ring 2 to 3 crests deep that runs out at ~12 cm/s to about 13 cm
# and is gone in about a second, a few hundred drops a square metre a minute in heavy rain. Three layers
# of 40 cm cells, each cell one drop now and then (its ring kept inside its own cell, so no ring is cut off
# square at a cell edge) (more cells live the harder it rains), so the rings
# overlap as real ones do; strong enough to read through a burn's chop (the old ring, 0.08 high and a
# single 1.2 cm crest, was lost in it: build 30).
# (A Custom node's code is a function body: no functions of its own, so this is a block that reads rp, rt,
# rrain, rflow and leaves the slope in rg.)
RAIN_RINGS = """
float2 rg = 0;
if (rrain >= 0.01)
{
    [unroll] for (int L = 0; L < 3; ++L)
    {
        float2 q = (rp - rflow * rt) / 0.40 + float2(L * 0.37, L * 0.61);
        float2 ci = floor(q);
        float h1 = frac(sin(dot(ci + L * 17.0, float2(127.1, 311.7))) * 43758.5453);
        float h2 = frac(sin(dot(ci + L * 17.0, float2(269.5, 183.3))) * 43758.5453);
        float h3 = frac(sin(dot(ci + L * 17.0, float2(419.2, 371.9))) * 43758.5453);
        float life = 0.9 + 0.5 * h3;
        float age = frac(rt / life + h2);
        // Which cells drop this time round: more of them the harder it rains.
        float live = step(h1, 0.15 + 0.85 * rrain) * step(frac(floor(rt / life + h2) * 0.618 + h3), 0.25 + 0.75 * rrain);
        float2 c = ci + 0.4 + 0.2 * float2(h1, h3);
        float2 d = (q - c) * 0.40;          // m from the drop
        float r = length(d);
        float front = age * 0.13;           // the leading crest, m (it and the crest ahead stay inside the 16 cm the cell leaves)
        float x = (front - r) / 0.022;      // crests behind the front, 2.2 cm apart (wide enough to hold a pixel at 20 m)
        float env = exp(-max(x, 0.0) * 0.45) * step(0.0, x + 1.5) * (1.0 - age) * (1.0 - age);
        float wave = sin(x * 3.14159) * env;
        rg += live * wave * 0.45 * d / max(r, 1e-3);
    }
}
"""

WATER = """
// (Unreal cm in WP; UV0 is the burn's own metres: x down it, y across it.)
float2 p = WP.xy / 100.0;
float2 wind = normalize(float2(WindX, WindY) + 1e-4);
float2 grad = 0;
float foam = 0;
float2 T_flow = float2(1.0, 0.0);
float spd_flow = 0.0;
// The rings fade only far off (each ring is a few centimetres: past ~40 m they are below a pixel).
float fineRain = 1.0 - saturate((Dist - 3000.0) / 3000.0);
// Far off the small waves blur together: their slopes fade and the water turns to a smooth sheen
// (no shimmer, and no tile to be seen repeating across a loch).
float nearK = 1.0 - 0.65 * saturate((Dist - 1500.0) / 9000.0);
float fineK = 1.0 - saturate((Dist - 600.0) / 2400.0);
if (Burn > 0.5)
{
    // Which way is downstream on the ground: the burn's x, worked out from how UV0 and the position
    // change across the pixel (so the waves and foam run with the water wherever it bends).
    float3 dpx = ddx(WP), dpy = ddy(WP);
    float2 dux = ddx(UV0), duy = ddy(UV0);
    float det = dux.x * duy.y - dux.y * duy.x;
    float2 T = abs(det) > 1e-12 ? (dpx.xy * duy.y - dpy.xy * dux.y) / det : float2(1.0, 0.0);
    T = normalize(T + 1e-6);
    float2 B = float2(-T.y, T.x);
    float spd = max(UV1.x, 0.08);
    T_flow = T;
    spd_flow = spd;
    // Choppier the faster it runs; a slow pool is nearly a mirror, the wind just roughening it. (Half
    // what build 20 had: its slopes bent the bed's picture past seeing and scattered the sky's
    // reflection over it, so from above the stones were lost, water:clear r 0.21.)
    float chop = (0.12 + 0.5 * saturate(spd / 1.2)) * (0.7 + 0.3 * Wind);
    // Rain beats the small waves down on slow water, so its rings read (fast riffles keep their chop).
    chop *= 1.0 - 0.45 * Rain * saturate(1.0 - spd / 0.8);
    float2 g = 0;
    float fm = 0;
    // Down the burn at its own current: two phases, each running 5 s then fading as the other comes in,
    // so a varying speed never tears the pattern.
    [unroll] for (int ph = 0; ph < 2; ++ph)
    {
        float t = frac(Time / 5.0 + 0.5 * ph);
        float w = 1.0 - abs(2.0 * t - 1.0);
        float run = spd * t * 5.0;
        float2 o = float2(ph * 0.37, ph * 0.61);
        float2 u1 = float2(UV0.x - run, UV0.y) / float2(1.9, 1.3) + o;
        float2 u2 = float2(UV0.x - run * 1.05, UV0.y) / 0.62 + o.yx;
        float2 u3 = float2(UV0.x - run * 1.1, UV0.y) / 0.23 + o;
        float2 n1 = Texture2DSample(NTex, NTexSampler, u1).xy * 2.0 - 1.0;
        float2 n2 = Texture2DSample(NTex, NTexSampler, float2(u2.x * 0.8 - u2.y * 0.6, u2.x * 0.6 + u2.y * 0.8)).xy * 2.0 - 1.0;
        float2 n3 = Texture2DSample(NTex, NTexSampler, u3.yx).yx * 2.0 - 1.0;
        g += w * (n1 * 0.9 + n2 * 0.7 + n3 * 0.55 * fineK);
        float2 f1 = float2(UV0.x - run, UV0.y) / float2(1.4, 0.9) + o;
        float2 f2 = float2(UV0.x - run * 1.08, UV0.y) / 0.45 + o.yx;
        fm += w * (0.6 * Texture2DSample(FTex, FTexSampler, f1).r + 0.4 * Texture2DSample(FTex, FTexSampler, f2).r);
    }
    g *= chop * nearK;
    // (The texture holds normals; grad is the height's slope, so it goes in turned round.)
    grad -= T * g.x + B * g.y;
    // Foam: only white water, where it runs fast and shallow over the stones (a riffle), a little more in
    // spate; lace and streaks carried down (the foam texture), never a sheet (build 8 had half the burn
    // under foam: it came in from 0.45 m/s and the whole flood).
    float fast = saturate((spd - 0.9) / 1.2) * saturate(1.0 - UV1.y / 0.3);
    float want = saturate(fast * 0.55 + Flood * 0.12);
    float th = 1.0 - want * 0.55;
    foam = smoothstep(th, th + 0.15, fm) * saturate(want * 4.0);
}
else
{
    // The sea and the lochs: three sizes of wave driven down the wind, at three angles to it.
    float2 g = 0;
    float drift = Time * (0.35 + 0.5 * Wind);
    float2 side = float2(-wind.y, wind.x);
    float2 a1 = float2(dot(p, wind), dot(p, side)) / 7.5 - float2(drift / 7.5, 0.0);
    float2 a2 = float2(dot(p, wind * 0.8 + side * 0.6), dot(p, side * 0.8 - wind * 0.6)) / 2.9 - float2(drift * 0.8 / 2.9, 0.0);
    float2 a3 = float2(dot(p, wind * 0.8 - side * 0.6), dot(p, side * 0.8 + wind * 0.6)) / 1.1 - float2(drift * 0.6 / 1.1, 0.0);
    g += (Texture2DSample(NTex, NTexSampler, a1).xy * 2.0 - 1.0) * 0.8;
    g += (Texture2DSample(NTex, NTexSampler, a2).yx * 2.0 - 1.0) * 0.6;
    g += (Texture2DSample(NTex, NTexSampler, a3).xy * 2.0 - 1.0) * 0.45 * fineK;
    g *= (0.35 + 0.9 * Wind) * nearK;
    grad -= wind * g.x + side * g.y;
    float wc = Texture2DSample(FTex, FTexSampler, a1 * 0.7).r;
    foam = smoothstep(0.75, 0.95, wc) * saturate(Wind - 0.6) * 0.6;
}
// Rain rings (build 30 feedback: rings showed in the ruts' puddles but not on the river). RAIN_RINGS is
// shared with the Water plugin's materials (rain_rings_function: MF_DIRainRings). Flow: the water's
// current here (m/s, world x y): a burn's rings drift downstream with it.
float2 flow = 0;
if (Burn > 0.5) flow = T_flow * spd_flow;
float2 rp = p; float rt = Time; float rrain = Rain; float2 rflow = flow;
#RAIN_RINGS#
grad += rg * fineRain;
// The ripples round the action.
float2 ru = (WP.xy - RO.xy) / max(RO.z, 1.0);
if (RO.w > 0.5 && all(ru > 0.0) && all(ru < 1.0))
{
    float4 s = Texture2DSampleLevel(Tex, TexSampler, ru, 0);
    float edge = saturate(min(min(ru.x, 1.0 - ru.x), min(ru.y, 1.0 - ru.y)) * 25.0);
    grad += s.yz * edge;
    foam = saturate(foam + s.w * edge);
}
grad = clamp(grad, -0.9, 0.9);
float3 nn = normalize(float3(-grad.x, -grad.y, 1.0));
return float4(nn.x, nn.y, foam, 0.0);
"""

NORMAL_Z = "return float3(N.x, N.y, sqrt(saturate(1.0 - N.x * N.x - N.y * N.y)));"

# The surface's lift, cm: the spate on the burns, and the ripples' height on the fords' dense stretches.
# The spate is per class of water (Add wetness, washing and floods, Docs/Wet.md): MPC_Ground Spate =
# (the burns' rise m, the river's rise m, the burns' flood 0..1, the river's 0..1). Each vertex names its
# class in TEXCOORD_2.y: 0 sea (never rises), 1 a burn, 2 the river, 3 a loch (the mean of the two, as
# FEstateWater raises them). Without MPC_Ground Spate (HasSpate 0) the burns and river take the weather's
# one FloodRise.
LIFT = """
float cls = UV2.y;
float2 rise = HasSpate > 0.5 ? Spate.xy : float2(FloodRise, FloodRise);
float r = cls < 0.5 ? 0.0 : (cls < 1.5 ? rise.x : (cls < 2.5 ? rise.y : 0.5 * (rise.x + rise.y)));
// (The edges, where the design depth runs out on the banks, stay put: lifted, they stood the ribbon proud
// of low banks in build 8's rain. The water rises in the middle and meets the banks where it did.)
float z = r * 100.0 * saturate(UV1.y / 0.1);
float2 ru = (WP.xy - RO.xy) / max(RO.z, 1.0);
if (RO.w > 0.5 && UV2.x > 0.0 && all(ru > 0.0) && all(ru < 1.0))
{
    float h = Texture2DSampleLevel(Tex, TexSampler, ru, 0).x;
    float edge = saturate(min(min(ru.x, 1.0 - ru.x), min(ru.y, 1.0 - ru.y)) * 25.0);
    z += h * 100.0 * UV2.x * edge * saturate(UV1.y / 0.12);
}
return float3(0.0, 0.0, z);
"""


GROUND_MPC = "/Game/Ground/MPC_Ground"

# The water's own textures (Tools/water/make_water_textures.py, kept in Data/Water).
TEXTURES = (("T_WaterNormal", True), ("T_WaterFoam", False))


def rain_rings_function(est):
    """MF_DIRainRings in est.MAT_DIR: the same rain rings for the Water plugin's materials (the on-screen pass
    wires it into MI_DIWater_* parents' normals: Docs/Water.md). Inputs P (world metres, x y), Time, Rain,
    Flow (m/s, x y); output the slope (dh/dx, dh/dy)."""
    mf = est.fresh("MF_DIRainRings", est.MAT_DIR, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    g = est.Graph(mf, function=True)
    e = g.custom("float2 rp = P; float rt = Time; float rrain = Rain; float2 rflow = Flow;\n" + RAIN_RINGS + "return rg;",
                 ["P", "Time", "Rain", "Flow"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "RainRings")
    for k, (name, typ) in enumerate((("P", "FUNCTION_INPUT_VECTOR2"), ("Time", "FUNCTION_INPUT_SCALAR"),
                                     ("Rain", "FUNCTION_INPUT_SCALAR"), ("Flow", "FUNCTION_INPUT_VECTOR2"))):
        i = g.node(unreal.MaterialExpressionFunctionInput, -1000, input_name=name, sort_priority=k)
        try:
            i.set_editor_property("input_type", getattr(unreal.FunctionInputType, typ))
        except Exception:  # noqa: BLE001
            pass
        g.link(i, e, name)
    o = g.node(unreal.MaterialExpressionFunctionOutput, -200, output_name="Slope")
    g.link(e, o)
    unreal.MaterialEditingLibrary.update_material_function(mf)
    est.eal.save_loaded_asset(mf)
    return mf


def water_textures(est):
    """{name: texture} imported from Data/Water into the map's material folder; missing ones are warned of."""
    out = {}
    folder = os.path.join(est.project(), "Data", "Water")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, normal in TEXTURES:
        path = os.path.join(folder, name + ".png")
        if not os.path.exists(path):
            est.warn("no %s: run Tools/water/make_water_textures.py" % path)
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", path)
        t.set_editor_property("destination_path", est.MAT_DIR)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", False)
        tools.import_asset_tasks([t])
        tex = unreal.load_asset(est.MAT_DIR + "/" + name)
        if not tex:
            est.warn("couldn't import " + path)
            continue
        tex.set_editor_property("srgb", False)
        if normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            est.try_set(tex, "flip_green_channel", True)   # (made OpenGL's way, green up)
        else:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        eal = est.eal
        eal.save_loaded_asset(tex)
        out[name] = tex
    return out


def ground_spate(g, est):
    """(node, found): MPC_Ground's Spate vector, or a zero constant if the ground's collection has none yet."""
    try:
        if est.eal.does_asset_exist(GROUND_MPC):
            mpc = unreal.load_asset(GROUND_MPC)
            names = [str(v.get_editor_property("parameter_name")) for v in mpc.get_editor_property("vector_parameters")]
            if "Spate" in names:
                return g.collection(mpc, "Spate"), True
    except Exception as e:  # noqa: BLE001
        est.warn("MPC_Ground Spate not read: %s" % e)
    est.warn("no MPC_Ground Spate: the water's spate lift follows MPC_Weather FloodRise")
    return g.const((0.0, 0.0, 0.0)), False


def build(est, mpc, mpc_names):
    """M_EstateWater and its instances MI_Burn, MI_Sea, in est.MAT_DIR. est: the ue_build_estate module."""
    g_cls, mel, eal = est.Graph, est.mel, est.eal
    F3, F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4
    m = est.fresh("M_EstateWater", est.MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("tangent_space_normal", False)
    g = g_cls(m)
    # The single layer water output first, and the shading model set only once the graph is whole (just
    # before the last compile): setting a property compiles the material there and then, and a Single
    # Layer Water material compiled without that output fails ("SingleLayerWater materials requires the
    # use of SingleLayerWaterMaterial output node", builds 20 and 22).
    try:
        so = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 0)
    except Exception as e0:  # noqa: BLE001
        so = None
        est.warn("single layer water output not made: %s" % e0)

    def mpc_or(name, v):
        return g.collection(mpc, name) if mpc is not None and name in mpc_names else g.const(v)

    burn = g.scalar_param("Burn", 0.0)
    ro = g.node(unreal.MaterialExpressionAppendVector)
    xy = g.node(unreal.MaterialExpressionAppendVector)
    g.link(g.scalar_param("RippleX0", 0.0), xy, "A")
    g.link(g.scalar_param("RippleY0", 0.0), xy, "B")
    zw = g.node(unreal.MaterialExpressionAppendVector)
    g.link(g.scalar_param("RippleSize", 3200.0), zw, "A")
    g.link(g.scalar_param("RippleOn", 0.0), zw, "B")
    g.link(xy, ro, "A")
    g.link(zw, ro, "B")
    tex = None
    if eal.does_asset_exist(DEFAULT_RIPPLES):
        tex = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Ripples",
                     texture=unreal.load_asset(DEFAULT_RIPPLES))
        try:
            tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        except Exception as e:  # noqa: BLE001
            est.warn("ripples sampler type not set: %s" % e)
    else:
        est.warn("no %s: the water is built without its ripples" % DEFAULT_RIPPLES)

    wp = g.node(unreal.MaterialExpressionWorldPosition)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
    time = g.node(unreal.MaterialExpressionTime)

    texs = water_textures(est)
    if len(texs) < len(TEXTURES):
        raise RuntimeError("the water's textures are missing (Data/Water): %s" % ", ".join(n for n, _ in TEXTURES if n not in texs))
    code = WATER.replace("#RAIN_RINGS#", RAIN_RINGS)
    code = code if tex is not None else code.replace("Texture2DSampleLevel(Tex, TexSampler, ru, 0)", "float4(0, 0, 0, 0)")
    ins = ["WP", "UV0", "UV1", "Time", "Wind", "WindX", "WindY", "Burn", "Rain", "Flood", "RO", "Dist", "NTex", "FTex"] + (["Tex"] if tex is not None else [])
    e = g.custom(code, ins, F4, "Water")
    for name, node in (("WP", wp), ("UV0", uv0), ("UV1", uv1), ("Time", time), ("Wind", mpc_or("Wind", 1.0)),
                       ("WindX", mpc_or("WindX", 0.71)), ("WindY", mpc_or("WindY", -0.71)), ("Burn", burn),
                       ("Rain", mpc_or("Rain", 0.0)), ("Flood", mpc_or("Flood", 0.0)), ("RO", ro),
                       ("Dist", g.node(unreal.MaterialExpressionPixelDepth)),
                       ("NTex", g.node(unreal.MaterialExpressionTextureObject, texture=texs["T_WaterNormal"])),
                       ("FTex", g.node(unreal.MaterialExpressionTextureObject, texture=texs["T_WaterFoam"]))):
        g.link(node, e, name)
    if tex is not None:
        g.link(tex, e, "Tex")
    nz = g.custom(NORMAL_Z, ["N"], F3, "Normal")
    g.link(e, nz, "N")
    mel.connect_material_property(nz, "", unreal.MaterialProperty.MP_NORMAL)
    foam = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(e, foam)

    # Peaty brown in the burns, the sea's grey-green, whitened by foam; the single layer water's own
    # scattering and absorption do the depth (shallow peat water amber, deep pools near black).
    # The lit surface is only ever foam (Opacity is the foam below), so its colour is the foam's: a creamy
    # off-white over peat, whiter at sea. (Build 8 blended a dark brown into it, so thin foam drew as
    # orange flakes.) The water's own colour is its absorption and scattering, from its real depth.
    froth = g.lerp(g.const((0.8, 0.8, 0.78)), g.const((0.78, 0.74, 0.66)), burn)
    mel.connect_material_property(froth, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # Water itself is near a mirror (its waves do the roughening), a touch rougher in rain; foam is matt.
    wet = g.lerp(g.const(0.035), g.const(0.085), mpc_or("Rain", 0.0))
    mel.connect_material_property(g.lerp(wet, g.const(0.6), foam), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(g.const(0.0), "", unreal.MaterialProperty.MP_METALLIC)
    # CLEAR WATER (0.3.0-b5: the burns drew as an opaque brown ribbon). In Single Layer Water the
    # Opacity pin is how much of the base colour's own lit surface covers the water; left unwired it is
    # 1, a solid painted surface. Only the foam is surface: the rest is the water itself, its colour from
    # absorbing and scattering the light through its real depth, so the stony bed shows through, amber
    # in the shallows, dark in the pools.
    mel.connect_material_property(g.mul(foam, g.const(0.9)), "", unreal.MaterialProperty.MP_OPACITY)
    # Soft banks: the burn's depth (TEXCOORD_1.y) runs out at its edges; there its glint fades too, so
    # the ground's own shapes never show as a hard shining line (the sea keeps its full glint).
    edge = g.custom("return lerp(0.255, 0.255 * smoothstep(0.0, 0.08, UV1.y), Burn);", ["UV1", "Burn"],
                    unreal.CustomMaterialOutputType.CMOT_FLOAT1, "EdgeGlint")
    g.link(uv1, edge, "UV1")
    g.link(burn, edge, "Burn")
    mel.connect_material_property(edge, "", unreal.MaterialProperty.MP_SPECULAR)
    try:
        if so is None:
            raise RuntimeError("no single layer water output")
        # (Written per metre, and handed over per CENTIMETRE, as Single Layer Water takes them (Unreal's
        # own unit, as the Water plugin's materials scale theirs by 0.01): given per metre they were a
        # hundred times too strong, and build 9's 30 cm burn drew as solid dark brown with no bed.
        # A peaty burn is clear tea: next to no silt to scatter (and what there is scatters every colour
        # about alike, so the water itself is never painted a colour), strongly absorbing blue, so a
        # hand's depth is pale amber over the stones and a pool a metre deep goes whisky brown. The sea and
        # lochs absorb the red first, grey-green with a little scattering.)
        per_cm = g.const(0.01)
        g.link(g.mul(g.lerp(g.const((0.02, 0.045, 0.04)), g.const((0.008, 0.007, 0.006)), burn), per_cm), so, "ScatteringCoefficients")
        g.link(g.mul(g.lerp(g.const((0.45, 0.09, 0.07)), g.const((0.8, 1.7, 3.6)), burn), per_cm), so, "AbsorptionCoefficients")
    except Exception as e2:  # noqa: BLE001
        est.warn("single layer water output not set: %s" % e2)

    lcode = LIFT if tex is not None else LIFT.replace("Texture2DSampleLevel(Tex, TexSampler, ru, 0).x", "0.0")
    spate, has_spate = ground_spate(g, est)
    lift = g.custom(lcode, ["WP", "UV1", "UV2", "FloodRise", "Spate", "HasSpate", "RO"] + (["Tex"] if tex is not None else []), F3, "Lift")
    for name, node in (("WP", wp), ("UV1", uv1), ("UV2", uv2), ("FloodRise", mpc_or("FloodRise", 0.0)), ("Spate", spate),
                       ("HasSpate", g.const(1.0 if has_spate else 0.0)), ("RO", ro)):
        g.link(node, lift, name)
    if tex is not None:
        g.link(tex, lift, "Tex")
    mel.connect_material_property(lift, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    water = est.enum("MaterialShadingModel.MSM_SINGLE_LAYER_WATER")
    if water is not None:
        est.try_set(m, "shading_model", water)
    else:
        est.warn("no MSM_SINGLE_LAYER_WATER: the water is built opaque")
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    insts = {}
    for name, b in (("MI_Burn", 1.0), ("MI_Sea", 0.0)):
        mi = est.fresh(name, est.MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", m)
        mel.set_material_instance_scalar_parameter_value(mi, "Burn", b)
        eal.save_loaded_asset(mi)
        insts[name] = mi
    est.log("water: M_EstateWater with the ripples%s, wave and foam textures, flow, rain rings, spate from %s" % (
        "" if tex is not None else " (NOT: no default texture)", "MPC_Ground Spate" if has_spate else "MPC_Weather FloodRise"))
    # The same rain rings for the Water plugin's sea, lochs and rivers (Tools/water/ue_build_water_bodies.py).
    try:
        rain_rings_function(est)
    except Exception as e:  # noqa: BLE001
        est.warn("MF_DIRainRings not built: %s" % e)
    return insts
