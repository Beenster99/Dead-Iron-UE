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
import unreal

DEFAULT_RIPPLES = "/Engine/EngineResources/Black"

WATER = """
float2 p = WP.xy / 100.0;
float2 wind = normalize(float2(WindX, WindY) + 1e-4);
float2 grad = 0;
float foam = 0;
if (Burn > 0.5)
{
    // Down the burn at its own current: two phases, each running 6 s then fading as the other comes in.
    float spd = max(UV1.x, 0.08);
    [unroll] for (int ph = 0; ph < 2; ++ph)
    {
        float t = frac(Time / 6.0 + 0.5 * ph);
        float w = 1.0 - abs(2.0 * t - 1.0);
        float sx = UV0.x - spd * t * 6.0 + ph * 3.7;
        float lens[3] = {1.1, 0.55, 0.3};
        [unroll] for (int k = 0; k < 3; ++k)
        {
            float kk = 6.2831853 / lens[k];
            float ph2 = sx * kk + UV0.y * kk * 0.35 * (k - 1.0) + k * 1.7;
            float a = 0.01 * lens[k] * (0.6 + 0.6 * saturate(spd / 1.2)) * (0.7 + 0.3 * Wind);
            float dd = a * kk * cos(ph2);
            grad += w * float2(dd, dd * 0.35 * (k - 1.0));
        }
    }
    // Foam: fast water over stones, the shallows, the banks; broken up by a noise carried downstream.
    float2 q = float2(UV0.x - spd * Time, UV0.y) * float2(1.3, 2.6);
    float n = frac(sin(dot(floor(q), float2(12.9898, 78.233))) * 43758.5453);
    float n2 = frac(sin(dot(floor(q * 2.1 + 0.5), float2(39.346, 11.135))) * 24634.6345);
    float fast = saturate((spd - 0.5) * 0.9) * saturate(1.0 - UV1.y / 0.45);
    // (No foam line along the banks: the water just thins out to nothing over the stones there.)
    foam = saturate(fast * 0.8 * (0.35 + 0.65 * n * n2) + Flood * 0.25 * n);
}
else
{
    float2 dirs[4] = {wind, float2(wind.y, -wind.x) * 0.7 + wind * 0.7, float2(-wind.y, wind.x) * 0.6 + wind * 0.8, float2(0.8, 0.6)};
    float lens[4] = {4.0, 2.3, 1.3, 0.7};
    [unroll] for (int k = 0; k < 4; ++k)
    {
        float kk = 6.2831853 / lens[k];
        float c = sqrt(9.81 / kk);
        float2 d = normalize(dirs[k]);
        float a = 0.012 * lens[k] * (0.5 + 0.5 * Wind);
        grad += d * (a * kk * cos(dot(d, p) * kk - Time * c * kk));
    }
}
// Rain rings: a drop a while in each 40 cm square, its ring spreading and fading.
if (Rain > 0.01)
{
    [unroll] for (int L = 0; L < 2; ++L)
    {
        float2 cp = p / 0.4 + L * 0.5;
        float2 ci = floor(cp);
        float h1 = frac(sin(dot(ci, float2(127.1, 311.7))) * 43758.5453);
        float h2 = frac(sin(dot(ci, float2(269.5, 183.3))) * 43758.5453);
        float t = frac(Time * (0.9 + 0.6 * h1) + h2);
        float2 c0 = ci + 0.25 + 0.5 * float2(h1, h2);
        float2 d = cp - c0;
        float r = length(d) * 0.4;
        float rr = t * 0.16;
        float x = (r - rr) / 0.012;
        float ring = -2.0 * x * exp(-x * x) * (1.0 - t) * 0.08 * (h1 < Rain ? 1.0 : 0.0);
        grad += ring * d / max(length(d), 1e-3);
    }
}
// The ripples round the action.
float2 ru = (WP.xy - RO.xy) / max(RO.z, 1.0);
if (RO.w > 0.5 && all(ru > 0.0) && all(ru < 1.0))
{
    float4 s = Texture2DSampleLevel(Tex, TexSampler, ru, 0);
    float edge = saturate(min(min(ru.x, 1.0 - ru.x), min(ru.y, 1.0 - ru.y)) * 25.0);
    grad += s.yz * edge;
    foam = saturate(foam + s.w * edge);
}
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
float z = r * 100.0;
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
    water = est.enum("MaterialShadingModel.MSM_SINGLE_LAYER_WATER")
    if water is not None:
        est.try_set(m, "shading_model", water)
    m.set_editor_property("tangent_space_normal", False)
    g = g_cls(m)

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

    code = WATER if tex is not None else WATER.replace("Texture2DSampleLevel(Tex, TexSampler, ru, 0)", "float4(0, 0, 0, 0)")
    ins = ["WP", "UV0", "UV1", "Time", "Wind", "WindX", "WindY", "Burn", "Rain", "Flood", "RO"] + (["Tex"] if tex is not None else [])
    e = g.custom(code, ins, F4, "Water")
    for name, node in (("WP", wp), ("UV0", uv0), ("UV1", uv1), ("Time", time), ("Wind", mpc_or("Wind", 1.0)),
                       ("WindX", mpc_or("WindX", 0.71)), ("WindY", mpc_or("WindY", -0.71)), ("Burn", burn),
                       ("Rain", mpc_or("Rain", 0.0)), ("Flood", mpc_or("Flood", 0.0)), ("RO", ro)):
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
    colour = g.lerp(g.const((0.02, 0.05, 0.05)), g.const((0.06, 0.035, 0.015)), burn)
    mel.connect_material_property(g.lerp(colour, g.const((0.75, 0.72, 0.66)), foam), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(g.lerp(g.const(0.06), g.const(0.55), foam), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(g.const(0.0), "", unreal.MaterialProperty.MP_METALLIC)
    # CLEAR WATER (0.3.0-b5: the burns drew as an opaque brown ribbon). In Single Layer Water the
    # Opacity pin is how much of the base colour's own lit surface covers the water; left unwired it is
    # 1, a solid painted surface. Only the foam is surface: the rest is the water itself, its colour from
    # absorbing and scattering the light through its real depth, so the stony bed shows through, amber
    # in the shallows, dark in the pools.
    mel.connect_material_property(g.mul(foam, g.const(0.85)), "", unreal.MaterialProperty.MP_OPACITY)
    # Soft banks: the burn's depth (TEXCOORD_1.y) runs out at its edges; there its glint fades too, so
    # the ground's own shapes never show as a hard shining line (the sea keeps its full glint).
    edge = g.custom("return lerp(0.5, 0.5 * smoothstep(0.0, 0.08, UV1.y), Burn);", ["UV1", "Burn"],
                    unreal.CustomMaterialOutputType.CMOT_FLOAT1, "EdgeGlint")
    g.link(uv1, edge, "UV1")
    g.link(burn, edge, "Burn")
    mel.connect_material_property(edge, "", unreal.MaterialProperty.MP_SPECULAR)
    try:
        so = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 0)
        g.link(g.lerp(g.const((0.05, 0.09, 0.08)), g.const((0.06, 0.04, 0.02)), burn), so, "ScatteringCoefficients")
        g.link(g.lerp(g.const((0.35, 0.12, 0.07)), g.const((1.6, 2.2, 3.2)), burn), so, "AbsorptionCoefficients")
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
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    insts = {}
    for name, b in (("MI_Burn", 1.0), ("MI_Sea", 0.0)):
        mi = est.fresh(name, est.MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", m)
        mel.set_material_instance_scalar_parameter_value(mi, "Burn", b)
        eal.save_loaded_asset(mi)
        insts[name] = mi
    est.log("water: M_EstateWater with the ripples%s, flow, foam and rain rings, spate from %s" % (
        "" if tex is not None else " (NOT: no default texture)", "MPC_Ground Spate" if has_spate else "MPC_Weather FloodRise"))
    return insts
