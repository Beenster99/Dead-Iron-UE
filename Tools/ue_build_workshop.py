"""The workshop's materials and sounds (Source/DeadIron/Workshop, Docs/Workshop.md), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_workshop.py" -unattended
Run it after Tools/vehicles/ue_import_vehicles.py (it gives the imported part meshes their collision).

Safe to run again: each material is rebuilt from scratch. Nothing it makes is tracked in Git (/Content is
ignored); this script is their source.

  /Game/Workshop/Materials/M_DIVehiclePaint
        every paintable slot of a truck's part (DIWorkshopLook.cpp sets one instance a slot): Color,
        Metallic, Roughness as the part's paint is now (Dead Iron's own colour, bare blasted steel,
        primer, or a Torque Shed colour in its finish), and over it, in the same material on the same
        surface (no second layer, so no z-fighting): Grime, Bare (blasted steel's fine tooth), Patchy (a
        poor coat breaking up) and Primed (dulls the sheen to primer's flat); and the part's condition
        (Docs/Condition.md): Dead Iron's rust field (Tools/vehicle_look/rust.hlsl) with its cuts for
        surface rust, thick scale and holes (blend mode Masked: a hole is not drawn), and the paint
        chipped off round up to four dents.
  /Game/Workshop/Materials/M_WorkBrush
        the fine work mask's brush (Workshop/DIWorkPaint, Sim/Workshop/FinePaint): drawn over a part's
        mask each frame a jet is on it, a soft spot of blast, primer or paint about a millimetre a texel.
  /Game/Workshop/Surfaces/T_RustTex, T_RustHt, T_FlakeTex, T_GrainTex, T_PitTex
        the surfaces M_DIVehiclePaint lays on (Tools/workshop/make_surfaces.py): rust's colour and relief,
        old paint's flaking, blasted steel's grain, the pits rust left.
  /Game/Workshop/Materials/M_SprayCoat
        Torque Shed's own (torque-shed-ue Tools/ue_build_spray.py, copied unchanged): the coat going on
        as you spray or blast, an overlay on the part, read from the job's two atlases (DISprayJob.cpp).
  Collision on /Game/Vehicles/<Title>/SM_<Title>_<id>
        each part mesh with no simple collision gets one (a box; convex hulls for the big lumps), so a
        part taken off falls and rests as its shape says. The trucks themselves don't use it (their
        part meshes are drawn with no collision).
  /Game/Workshop/Sounds
        Data/Sounds/Workshop (Torque Shed's sandblaster and spray gun) and Dead Iron's tool sounds from
        Data/Sounds/DeadIron/Tools (ratchet, pump, clink, drop, hit), named with _ for -.
  /Game/Workshop/SM_WheelNut
        the wheel nut (Data/Workshop/WheelNut/wheel_nut.glb, Tools/workshop/make_wheel_nut.py), drawn
        on every wheel stud done up (DITeardownComponent::ShowNuts). No collision, Nanite off.
  /Game/Workshop/SM_BoltHead, SM_Bolt, SM_ScrewHead, SM_Screw
        the bolts and screws (Data/Workshop/Bolts, Tools/workshop/make_bolt_heads.py): heads drawn on every
        fixing done up (DITeardownComponent::ShowBolts), turning out as they are undone, and the whole bolt
        falling to the ground once out (Workshop/DIFallenBolt). Ends "bolts PASS: 4 models".
  /Game/Workshop/Materials/M_FitGlow
        the see-through highlight over a part you are on, and over the place a part you carry goes on
        (DIWorkshopHands: FitGlow).
"""

import glob
import os

import unreal

MAT_DIR = "/Game/Workshop/Materials"
SOUND_DIR = "/Game/Workshop/Sounds"
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
# Water's marks (wet line, washing, caked mud, rain) from the wetness thread's Tools/wet (Docs/Wet.md).
import sys  # noqa: E402
sys.path.insert(0, os.path.join(PROJECT, "Tools", "wet"))
import wet_nodes  # noqa: E402
# Oil on her engine's pieces, fresh and grime (Docs/OilLeaks.md), over the water's marks.
sys.path.insert(0, os.path.join(PROJECT, "Tools", "oil"))
import oil_nodes  # noqa: E402

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] workshop: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        unreal.log_warning("[DeadIron] workshop: couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    """The first of names that the enum has (they're spelt differently across engine versions)."""
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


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


def new_material(name):
    """The material at MAT_DIR/name, emptied for rebuilding in place (so the part meshes' paint instances,
    Tools/ue_build_vehicle_materials.py, keep their parent), or new."""
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            mel.delete_all_material_expressions(m)
            if emptied(m):
                return m
            unreal.log_warning("[DeadIron] workshop: %s: emptying left nodes behind; making it afresh "
                               "(run Tools/ue_build_vehicle_materials.py after this to re-parent the paint instances)" % name)
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def finish(m):
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if not compiles(m):
        unreal.log_error("[DeadIron] workshop: %s doesn't compile (see LogMaterial / LogShaderCompilers above)" % m.get_name())
    return m


def custom(m, x, y, code, inputs, out=None):
    """A custom HLSL node; inputs is [(name, expression, output pin)]."""
    c = expr(m, unreal.MaterialExpressionCustom, x, y)
    try_set(c, "code", code)
    try_set(c, "output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n, _, _ in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    for n, e, pin in inputs:
        if pin == "RGBA" and not mel.connect_material_expressions(e, "RGBA", c, n):
            # No RGBA pin on this engine: rebuild the four channels as RGB appended with A.
            ap = expr(m, unreal.MaterialExpressionAppendVector, x - 150, y)
            mel.connect_material_expressions(e, "", ap, "A")
            mel.connect_material_expressions(e, "A", ap, "B")
            mel.connect_material_expressions(ap, "", c, n)
            continue
        mel.connect_material_expressions(e, pin, c, n)
    return c


def mask(m, x, y, src, r, g, b, a):
    e = expr(m, unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
    mel.connect_material_expressions(src, "", e, "")
    return e


def translucent(m, lighting):
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = None
    if lighting == "surface":
        mode = enum("TranslucencyLightingMode", "TLM_SURFACE_PER_PIXEL_LIGHTING", "TLM_SURFACE")
    elif lighting == "volume":
        mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)


def mask_default_texture():
    """A black, linear (not sRGB) texture for MaskA/MaskB to default to: the game's atlases are linear
    BGRA, so the parameters must sample as linear colour, and unset they show no coat."""
    path = MAT_DIR + "/T_SprayMaskNone"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    for src in ("/Engine/EngineResources/Black", "/Engine/EngineResources/BlackSquareTexture",
                "/Engine/EngineMaterials/BlackSquareTexture", "/Engine/EngineResources/WhiteSquareTexture"):
        if not unreal.EditorAssetLibrary.does_asset_exist(src):
            continue
        t = unreal.EditorAssetLibrary.duplicate_asset(src, path)
        if t:
            try_set(t, "srgb", False)
            unreal.EditorAssetLibrary.save_loaded_asset(t)
            log("mask default from %s" % src)
            return t
    log("no default texture for the coat's masks")
    return None



# --- M_SprayCoat (Torque Shed's, unchanged) ------------------------------------------------------

# Shared by the coat's three custom nodes (Mode 0: base colour and opacity; 1: glow and roughness;
# 2: metal). Functions live in a struct: a custom node's code is the body of one function.
COAT_HLSL = """
struct FSprayCoat
{
    float3 Dims; float Grid; float2 Atlas;

    float4 Tap(Texture2D T, SamplerState S, float2 xy, float z)
    {
        if (z < 0.0 || z > Dims.z - 1.0) return float4(0, 0, 0, 0);
        float tx = fmod(z, Grid), ty = floor(z / Grid);
        float2 p = float2(tx * Dims.x, ty * Dims.y) + clamp(xy, 0.5, Dims.xy - 0.5);
        return T.SampleLevel(S, p / Atlas, 0);
    }
    float4 Tri(Texture2D T, SamplerState S, float3 v)
    {
        float zc = v.z - 0.5;
        float z0 = floor(zc);
        return lerp(Tap(T, S, v.xy, z0), Tap(T, S, v.xy, z0 + 1.0), zc - z0);
    }
    float Hash(float3 p)
    {
        p = frac(p * 0.3183099 + 0.1);
        p *= 17.0;
        return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
    }
    float Noise(float3 p)
    {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(lerp(Hash(i), Hash(i + float3(1, 0, 0)), f.x), lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), f.x), f.y),
                    lerp(lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), f.x), lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
    }
};

FSprayCoat F;
F.Dims = Dims.xyz; F.Grid = max(Dims.w, 1.0); F.Atlas = max(AtlasSize.xy, float2(1, 1));

// Where this pixel is in the part's frame, which way it faces there, and the cubes round it.
float3 m = float3(dot(R0.xyz, P), dot(R1.xyz, P), dot(R2.xyz, P)) + Off.xyz;
float3 n = float3(dot(R0.xyz, N), dot(R1.xyz, N), dot(R2.xyz, N));
n = n / max(length(n), 1e-4);
float3 v = (m - Origin.xyz) / max(Voxel, 0.01);
float4 A = F.Tri(MaskA, MaskASampler, v);
float4 B = F.Tri(MaskB, MaskBSampler, v);

// Coats facing this way (each side's count weighted by how square on it faces), averaged over the
// cubes that have any (so a bare neighbour off the surface doesn't thin it), its edge softened.
float w = max(B.a, 1e-3);
float3 n2 = n * n;
float c = (n2.x * (n.x > 0 ? A.r : A.g) + n2.y * (n.y > 0 ? A.b : A.a) + n2.z * (n.z > 0 ? B.r : B.g)) / w * 8.0;
float dry = saturate(B.b / w);
float edge = saturate(B.a * 2.5);
c *= edge;

// A thin coat goes on in specks before it flows into a film; a full one (0.8 coats) hides what's under.
// Each droplet lands as a dot: a light pass leaves a scatter of them over the old surface, more
// passes fill in between, and only near a full film (0.8 coats) does it close up solid.
float thin = saturate(c / 0.8);
float speck = F.Noise(m * 4.0) * 0.6 + F.Noise(m * 11.0) * 0.4;
float cover = smoothstep(speck * 0.9, speck * 0.9 + 0.12, thin * 1.1);
cover = max(cover, smoothstep(0.85, 1.0, thin));
cover *= smoothstep(0.0, 0.04, thin);

// Too much: it sags in curtains down the part, heavier at each curtain's lip.
float3 up = UpInModel.xyz / max(length(UpInModel.xyz), 1e-4);
float3 side = normalize(cross(up, abs(up.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
float3 side2 = cross(up, side);
float across = dot(m, side) + dot(m, side2) * 0.7;
float h = dot(m, up);
float col = F.Hash(float3(floor(across / 0.9), 3.1, 7.7));
float sag = frac(h / (2.2 + col * 2.0) + col * 5.0);
float lip = smoothstep(0.65, 0.95, sag) * (1.0 - smoothstep(0.95, 1.0, sag));
float run = saturate((c - RunLevel) / max(RunLevel * 0.45, 0.1)) * smoothstep(0.25, 0.6, col + 0.2);

// The coat as it shows: wet and deep, dulled and dusty where it went on dry.
float wet = saturate(Wet);
float3 albedo = CoatColor.rgb;
albedo = lerp(albedo, albedo * 0.82, wet * 0.5);
albedo = lerp(albedo, albedo * 0.7, run * (0.35 + 0.65 * lip));
float3 dusty = albedo * 0.72 + 0.16;
albedo = lerp(albedo, dusty, dry * 0.75);
float rough = lerp(CoatRough, 0.03, wet * (1.0 - dry));
rough = lerp(rough, 0.04, run * 0.8);
rough = lerp(rough, max(CoatRough, 0.85), dry);
float opacity = cover;
if (ClearLayer > 0.5)
{
    // Lacquer: a glassy film over the colour, barely there where it's kept (stripes, effects).
    opacity = cover * (KeepUnder > 0.5 ? 0.18 : 0.6) + run * 0.25 + dry * cover * 0.35;
}
else opacity = saturate(cover + run * 0.3);

// What the missed bits show: the old surface flatted back for it, once the coat's begun.
float under = Begun > 0.5 ? UnderColor.a : 0.0;
float shown = saturate(opacity + under * (1.0 - opacity));
float3 base = lerp(UnderColor.rgb, albedo, saturate(opacity / max(shown, 1e-3)));
float r2 = lerp(UnderRough, rough, saturate(opacity / max(shown, 1e-3)));

// The scan: how it went, swept up the part in a band.
float3 glow = float3(0, 0, 0);
if (Scan > 0.001)
{
    float3 sc = float3(0.9, 0.08, 0.05);                                  // missed
    if (c > 0.15) sc = float3(1.0, 0.6, 0.05);                            // thin
    if (c > 0.72) sc = float3(0.1, 0.85, 0.2);                            // good
    if (dry > 0.45 && c > 0.15) sc = float3(0.1, 0.45, 1.0);              // dry
    if (c >= RunLevel) sc = float3(0.75, 0.15, 0.95);                     // runs
    float band = frac(h / 60.0 - ScanT * 0.6);
    float sweep = 0.55 + 0.45 * smoothstep(0.85, 1.0, band);
    glow = sc * sweep * Scan * 1.6;
    base = lerp(base, sc * 0.4, Scan * 0.6);
    shown = lerp(shown, 0.85, Scan);
}
// The flash as the coat's done.
glow += CoatColor.rgb * Flash * cover * 0.8 + Flash * cover * 0.15;

// The parts washer (Bench/DIPartsWasher; the person, 3 Dec 2026: "we need to see grime being removed"): the
// other way round. The overlay is the grime still on it, oily and dark, and the brush's strokes take it off in
// specks, then whole, where it has been scrubbed; the part's own look under it is drawn clean.
if (Wash > 0.5)
{
    float left = 1.0 - cover;
    float clot = F.Noise(m * 1.6) * 0.5 + F.Noise(m * 5.0) * 0.5;
    float dirt = saturate(WashGrime * 1.6) * smoothstep(0.15, 0.55, clot + 0.35) * left;
    float3 grime = lerp(float3(0.10, 0.08, 0.05), float3(0.22, 0.18, 0.12), F.Noise(m * 9.0));
    if (Mode < 0.5) return float4(grime, saturate(dirt * 0.95));
    if (Mode < 1.5) return float4(0, 0, 0, lerp(0.95, 0.45, clot));
    return float4(0, 0, 0, 0);
}
if (Mode < 0.5) return float4(base, shown);
if (Mode < 1.5) return float4(glow, saturate(r2));
float metal = lerp(CoatMetal * (1.0 - dry * 0.6), 0.0, ClearLayer);
return float4(metal * saturate(opacity / max(shown, 1e-3)), 0, 0, 0);
"""


def surfaces(m):
    """The surface textures (SURFACES) as texture-object parameters on m, as (name, node, "") inputs."""
    surf = surface_textures()
    ins = []
    for k, name in enumerate(SURFACES):
        t = expr(m, unreal.MaterialExpressionTextureObjectParameter, -2100, 940 + k * 120, parameter_name=name)
        if surf.get(name):
            try_set(t, "texture", surf[name])
        st = enum("MaterialSamplerType", "SAMPLERTYPE_COLOR" if SURFACES[name][1] else "SAMPLERTYPE_LINEAR_COLOR")
        if st is not None:
            try_set(t, "sampler_type", st)
        ins.append((name, t, ""))
    return ins


def coat_material():
    m = new_material("M_SprayCoat")
    translucent(m, "surface")
    try_set(m, "two_sided", False)
    try_set(m, "used_with_static_lighting", True)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)

    def vec(name, x, y, rgba):
        return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                    default_value=unreal.LinearColor(*rgba))

    def num(name, x, y, v):
        return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)

    none = mask_default_texture()

    def tex(name, x, y):
        t = expr(m, unreal.MaterialExpressionTextureObjectParameter, x, y, parameter_name=name)
        if none:
            try_set(t, "texture", none)
        st = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
        if st is not None:
            try_set(t, "sampler_type", st)
        return t

    pos = expr(m, unreal.MaterialExpressionLocalPosition, -1800, 0)
    nws = expr(m, unreal.MaterialExpressionVertexNormalWS, -2000, 100)
    nloc = expr(m, unreal.MaterialExpressionTransform, -1800, 100)
    src = enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_WORLD")
    dst = enum("MaterialVectorCoordTransform", "TRANSFORM_LOCAL")
    if src is not None:
        try_set(nloc, "transform_source_type", src)
    if dst is not None:
        try_set(nloc, "transform_type", dst)
    mel.connect_material_expressions(nws, "", nloc, "")
    shared = [
        ("P", pos, ""), ("N", nloc, ""),
        ("R0", vec("Row0", -1800, 250, (1, 0, 0, 0)), ""), ("R1", vec("Row1", -1800, 350, (0, 1, 0, 0)), ""),
        ("R2", vec("Row2", -1800, 450, (0, 0, 1, 0)), ""), ("Off", vec("RowOffset", -1800, 550, (0, 0, 0, 0)), ""),
        ("MaskA", tex("MaskA", -1800, 650), ""), ("MaskB", tex("MaskB", -1800, 800), ""),
        ("Origin", vec("MaskOrigin", -1800, 950, (0, 0, 0, 0)), ""), ("Dims", vec("MaskDims", -1800, 1050, (1, 1, 1, 1)), "RGBA"),
        ("AtlasSize", vec("AtlasSize", -1800, 1150, (1, 1, 0, 0)), ""), ("Voxel", num("Voxel", -1800, 1250, 2.0), ""),
        ("RunLevel", num("RunLevel", -1800, 1350, 4.0), ""), ("CoatColor", vec("CoatColor", -1800, 1450, (0.8, 0.1, 0.1, 1)), ""),
        ("CoatRough", num("CoatRough", -1800, 1550, 0.15), ""), ("CoatMetal", num("CoatMetal", -1800, 1650, 0.0), ""),
        ("ClearLayer", num("ClearLayer", -1800, 1750, 0.0), ""), ("KeepUnder", num("KeepUnder", -1800, 1850, 0.0), ""),
        ("UnderColor", vec("UnderColor", -1800, 1950, (0.5, 0.5, 0.5, 0)), "RGBA"), ("UnderRough", num("UnderRough", -1800, 2050, 0.85), ""),
        ("UpInModel", vec("UpInModel", -1800, 2150, (0, 0, 1, 0)), ""), ("Wet", num("Wet", -1800, 2250, 1.0), ""),
        ("Scan", num("Scan", -1800, 2350, 0.0), ""), ("ScanT", num("ScanT", -1800, 2450, 0.0), ""),
        ("Flash", num("Flash", -1800, 2550, 0.0), ""), ("Begun", num("Begun", -1800, 2650, 0.0), ""),
        ("Wash", num("Wash", -1800, 2750, 0.0), ""), ("WashGrime", num("WashGrime", -1800, 2850, 0.0), ""),
    ]
    outs = []
    for mode in range(3):
        k = expr(m, unreal.MaterialExpressionConstant, -1200, 2800 + mode * 100, r=float(mode))
        outs.append(custom(m, -900, mode * 400, COAT_HLSL, shared + [("Mode", k, "")]))
    look, glow, metal = outs
    mel.connect_material_property(mask(m, -500, 0, look, True, True, True, False), "", M.MP_BASE_COLOR)
    mel.connect_material_property(mask(m, -500, 100, look, False, False, False, True), "", M.MP_OPACITY)
    mel.connect_material_property(mask(m, -500, 400, glow, True, True, True, False), "", M.MP_EMISSIVE_COLOR)
    mel.connect_material_property(mask(m, -500, 500, glow, False, False, False, True), "", M.MP_ROUGHNESS)
    mel.connect_material_property(mask(m, -500, 800, metal, True, False, False, False), "", M.MP_METALLIC)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 900, r=0.5), "", M.MP_SPECULAR)
    return finish(m)



# --- M_DIVehiclePaint -----------------------------------------------------------------------------

# One custom node, twice (Mode 0: base colour and roughness; 1: metal). Everything is laid in the part's
# own frame (LocalPosition, cm), so the rust stays put on a part that moves and a part loose and on the
# truck rusts in the same places.
PAINT_HLSL = """
struct FDIPaint
{
    float H(float3 p)
    {
        p = frac(p * 0.3183099 + 0.1);
        p *= 17.0;
        return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
    }
    float N(float3 x)
    {
        float3 i = floor(x);
        float3 f = frac(x);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(lerp(H(i), H(i + float3(1, 0, 0)), f.x), lerp(H(i + float3(0, 1, 0)), H(i + float3(1, 1, 0)), f.x), f.y),
                    lerp(lerp(H(i + float3(0, 0, 1)), H(i + float3(1, 0, 1)), f.x), lerp(H(i + float3(0, 1, 1)), H(i + float3(1, 1, 1)), f.x), f.y), f.z);
    }
    float Fbm(float3 p)
    {
        float a = 0.5, s = 0.0;
        for (int k = 0; k < 4; k++)
        {
            s += a * N(p);
            p = p * 2.03 + 1.7;
            a *= 0.5;
        }
        return s;
    }
    // Value noise's gradient (per unit of x), for the surface's bent normal.
    float3 G(float3 x)
    {
        float3 i = floor(x);
        float3 f = frac(x);
        float3 u = f * f * (3.0 - 2.0 * f);
        float3 du = 6.0 * f * (1.0 - f);
        float a = H(i), b = H(i + float3(1, 0, 0)), c = H(i + float3(0, 1, 0)), d = H(i + float3(1, 1, 0));
        float e = H(i + float3(0, 0, 1)), f1 = H(i + float3(1, 0, 1)), g = H(i + float3(0, 1, 1)), h = H(i + float3(1, 1, 1));
        float k1 = b - a, k2 = c - a, k3 = e - a, k4 = a - b - c + d, k5 = a - c - e + g, k6 = a - b - e + f1;
        float k7 = -a + b + c - d + e - f1 - g + h;
        return du * float3(k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z,
                           k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x,
                           k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);
    }
    // A tiling texture laid on from the three axes of the part's own frame, blended by which way the
    // surface faces (the workshop's surfaces, Tools/workshop/make_surfaces.py: no unwrap needed).
    float4 Tri(Texture2D T, SamplerState S, float3 q, float3 n, float Scale)
    {
        float3 w = pow(abs(n), 4.0);
        w /= (w.x + w.y + w.z + 1e-4);
        return Texture2DSample(T, S, q.yz * Scale) * w.x + Texture2DSample(T, S, q.xz * Scale) * w.y + Texture2DSample(T, S, q.xy * Scale) * w.z;
    }
    // Detail finer than a couple of pixels fades out (no shimmer at a distance).
    float Fade(float Px, float Freq) { return saturate(1.5 - Px * Freq * 3.0); }
    // One z slice of the work map's cubes (laid side by side in the atlas, as M_SprayCoat's masks).
    float4 WTap(Texture2D T, SamplerState S, float4 D, float2 At, float2 xy, float z)
    {
        if (z < 0.0 || z > D.z - 1.0) return float4(0, 0, 0, 0);
        float gr = max(D.w, 1.0);
        float tx = fmod(z, gr), ty = floor(z / gr);
        float2 q = float2(tx * D.x, ty * D.y) + clamp(xy, 0.5, D.xy - 0.5);
        return T.SampleLevel(S, q / max(At, float2(1, 1)), 0);
    }
};
FDIPaint F;
float3 p = P;
float rustN = F.Fbm(p * 0.035);
float fine = F.N(p * 0.6);
float grimeN = F.Fbm(p * 0.02 + 7.1);
float patchN = F.Fbm(p * 0.05 + 3.3);
// The workshop's surfaces (Data/Workshop/Surfaces): rust every 30 cm, its pits every 20, old paint's
// flaking every 45, blasted steel's grain every 6.
float3 nl0 = normalize(Nl);
float3 rustT = F.Tri(RustTex, RustTexSampler, p, nl0, 1.0 / 30.0).rgb;
float rustHt = F.Tri(RustHt, RustHtSampler, p, nl0, 1.0 / 30.0).r;
float flakeT = F.Tri(FlakeTex, FlakeTexSampler, p, nl0, 1.0 / 45.0).r;
float grainT = F.Tri(GrainTex, GrainTexSampler, p, nl0, 1.0 / 6.0).r;
float pitT = F.Tri(PitTex, PitTexSampler, p, nl0, 1.0 / 20.0).r;
float3 col = Color.rgb;
float rough = Roughness;
float metal = Metallic;
// A poor coat: thin in places, what's under showing dull through it.
float thin = saturate((Patchy * 1.2 - patchN) * 4.0);
col = lerp(col, col * 0.75 + 0.08, thin * 0.6);
rough = lerp(rough, 0.8, thin);
// Primer: flat, no metal.
rough = lerp(rough, max(rough, 0.9), Primed);
metal = lerp(metal, 0.0, Primed);
// The work done where it was done (Sim/Workshop/WorkMap, set by DIWorkshopLook): how bare (blasted),
// primed and freshly painted this pixel is, 0 .. 1, read from the part's work map in its own frame.
// The rust drawing (Tools/vehicle_look/rust.hlsl) reads bareHere, primedHere and paintedHere.
#define DI_WORK_MASK 1
float bareHere = 0.0, primedHere = 0.0, paintedHere = 0.0;
// The fine mask (Workshop/DIWorkPaint: about a millimetre a texel, laid over the part by its UV 3) where
// it has one; else the work map's cubes.
float3 lay = float3(0, 0, 0);
float wOn = 0.0;
if (FineOn > 0.5)
{
    lay = FineMask.SampleLevel(FineMaskSampler, UV3, 0).rgb + (grainT - 0.5) * 0.18;
    wOn = 1.0;
}
else if (WorkOn > 0.5)
{
    float3 wv = (p - WorkOrigin.xyz) / max(WorkVoxel, 0.01);
    float wz = wv.z - 0.5;
    float wz0 = floor(wz);
    float4 w = lerp(F.WTap(WorkMask, WorkMaskSampler, WorkDims, WorkAtlas.xy, wv.xy, wz0),
                    F.WTap(WorkMask, WorkMaskSampler, WorkDims, WorkAtlas.xy, wv.xy, wz0 + 1.0), wz - wz0);
    // (Divided by how much surface the cubes hold, so the edge of the part doesn't fade; a ragged edge
    // where the work stops.)
    lay = w.rgb / max(w.a, 0.05) + (fine - 0.5) * 0.25;
    wOn = step(0.02, w.a);
}
if (wOn > 0.0)
{
    bareHere = smoothstep(0.35, 0.75, lay.r) * wOn;
    primedHere = smoothstep(0.35, 0.75, lay.g) * wOn;
    paintedHere = smoothstep(0.35, 0.75, lay.b) * wOn;
    // (Like the clip: the work shows stroke by stroke.) A blast's feathered edge first: the old paint
    // scoured pale and dull where the stream only grazed it.
    float scour = smoothstep(0.1, 0.35, lay.r) * (1.0 - bareHere) * wOn;
    col = lerp(col, lerp(col, BareColor.rgb, 0.35) * 1.1, scour * 0.7);
    rough = lerp(rough, 0.9, scour);
    // Half-blasted steel keeps its rust down in the pits (the low places of the rust's own noise) until
    // the blast has gone over it enough: dark red-brown flecks in the bright steel.
    float pits = bareHere * saturate((0.97 - lay.r) * 3.0) * smoothstep(0.25, 0.6, pitT);
    // Bright, matt, toothy steel, its grain sparkling a little where the grit cut cleanest (the clip).
    col = lerp(col, BareColor.rgb * (0.82 + 0.36 * grainT), bareHere);
    col = lerp(col, float3(0.18, 0.07, 0.03), pits);
    // (Blasted steel: Sim/Workshop/Finish.h BareLook, a light, dull toothy grey. Fully metallic it drew
    // black where the shed had little to reflect, 0.7.1; at 0.7 still a dark grey-brown, build 21. SimTest/
    // Workshop checks these match.)
    rough = lerp(rough, 0.6, bareHere);
    metal = lerp(metal, 0.4, bareHere);
    rough = lerp(rough, 0.92, pits);
    metal = lerp(metal, 0.0, pits);
    // Primer and paint build pass by pass: a first light pass a speckled mist with what's under showing
    // through, then a solid coat.
    float primeMist = smoothstep(0.08, 0.35, lay.g) * (1.0 - primedHere) * wOn * step(0.45, fine + lay.g * 0.6);
    float paintMist = smoothstep(0.08, 0.35, lay.b) * (1.0 - paintedHere) * wOn * step(0.45, fine + lay.b * 0.6);
    col = lerp(col, PrimerColor.rgb, primeMist * 0.8);
    rough = lerp(rough, 0.9, primeMist);
    col = lerp(col, PaintColor.rgb, paintMist * 0.8);
    rough = lerp(rough, max(PaintRough, 0.6), paintMist);
    col = lerp(col, PrimerColor.rgb, primedHere);
    rough = lerp(rough, 0.92, primedHere);   // (dead matt grey: 0.13.0, the person)
    metal = lerp(metal, 0.0, primedHere);
    col = lerp(col, PaintColor.rgb, paintedHere);
    rough = lerp(rough, PaintRough, paintedHere);
    metal = lerp(metal, PaintMetal, paintedHere);
    // Fresh paint: deep, with a slight darkening where it's laid on thickest (more passes over it).
    col *= lerp(1.0, 0.94, paintedHere * saturate((lay.b - 0.9) * 4.0));
}
float worked = max(bareHere, max(primedHere, paintedHere));
// The part's finish as a whole counts too (a part blasted or primed all over before its map).
// (Not where the work has since blasted it: as M_DIVehicleSurface, 15 Dec 2026.)
float strippedHere = smoothstep(0.3, 0.6, lay.r - max(lay.g, lay.b)) * wOn;
bareHere = max(bareHere, Bare * (1.0 - primedHere) * (1.0 - paintedHere));
primedHere = max(primedHere, Primed * (1.0 - paintedHere) * (1.0 - strippedHere));
// Rust, scale, holes and chips (Docs/Condition.md): Dead Iron's rust field (FDIRust, Tools/vehicle_look/
// rust.hlsl, the same as the rules' Sim/Condition/RustField), in her design frame: lowest at panel
// edges and seams, the lower lips of upright panels, floors that hold water and low on her, so surface
// rust (under BloomCut), thick scale (ThickCut) and holes (HoleCut) start there and spread inward.
FDIRust R;
float3 U = P * 0.01;
// (The mesh's frame back to its glTF one: Workshop/DIPartShapes.cpp Swap, undone.)
float3 G = float3(U.x, U.z, U.y);
if (GltfMap > 0.5 && GltfMap < 1.5) G = float3(U.x, U.z, -U.y);
if (GltfMap > 1.5 && GltfMap < 2.5) G = float3(-U.x, U.z, U.y);
if (GltfMap > 2.5) G = float3(-U.x, U.z, -U.y);
float3 D = float3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z));
float upN = normalize(Nl).z;
float rf = R.RustDrawn(D, Box01.x, Box01.y, Box23.x, Box23.y, upN);
// (Old paint and its rust where nothing has been done; bare steel shows only its flash rust, once the
// whole part is bare (Bare): BloomCut is the part's rust as a whole, which stays as it was until a blast
// finishes, so steel just blasted mid-job drew the old rust over it, dark brown: build 21's pictures.)
float oldHere = saturate(1.0 - bareHere - primedHere - paintedHere);
float bloom = R.Bloom(rf, BloomCut, fine) * saturate(oldHere + bareHere * Bare);
float thick = R.Thick(rf, ThickCut) * oldHere;
float3 rustC = lerp(lerp(float3(0.20, 0.075, 0.03), float3(0.42, 0.17, 0.06), fine), rustT, 0.85);
bloom = saturate(bloom * (0.6 + 0.8 * rustHt));
// Old paint lifting and flaking where it has rusted under (the paint flake map, more of it the rustier
// the part), the rust showing through the flakes.
float flakeAmt = smoothstep(0.4, 0.6, flakeT) * saturate(Rust * 1.6 + bloom) * oldHere;
bloom = max(bloom, flakeAmt * 0.85);
// (Rust takes a little of what it grew on.)
col = lerp(col, lerp(rustC, col, 0.3), bloom);
col = lerp(col, rustC * R.CrustShade(D, rf, HoleCut), thick);
// Paint chipped off round a dent: bright steel, rusting the longer it has stood (ChipRust).
float chip = 0.0;
float chipRust = 0.0;
float c0 = R.ChipAt(P, Dent0, ChipA.x, fine);
float c1 = R.ChipAt(P, Dent1, ChipA.y, fine);
float c2 = R.ChipAt(P, Dent2, ChipA.z, fine);
float c3 = R.ChipAt(P, Dent3, ChipA.w, fine);
// And cracked open along each dent's crease (CreaseAt), its rust bleeding out into the paint round it.
float2 k0 = R.CreaseAt(P, CreaseA0, CreaseK0, CreaseB0, ChipA.x, fine);
float2 k1 = R.CreaseAt(P, CreaseA1, CreaseK1, CreaseB1, ChipA.y, fine);
float2 k2 = R.CreaseAt(P, CreaseA2, CreaseK2, CreaseB2, ChipA.z, fine);
float2 k3 = R.CreaseAt(P, CreaseA3, CreaseK3, CreaseB3, ChipA.w, fine);
c0 = max(c0, k0.x);
c1 = max(c1, k1.x);
c2 = max(c2, k2.x);
c3 = max(c3, k3.x);
chip = max(max(c0, c1), max(c2, c3));
chipRust = saturate((c0 * ChipRustA.x + c1 * ChipRustA.y + c2 * ChipRustA.z + c3 * ChipRustA.w) / max(c0 + c1 + c2 + c3, 0.001));
float stain = saturate(k0.y * ChipRustA.x + k1.y * ChipRustA.y + k2.y * ChipRustA.z + k3.y * ChipRustA.w) * oldHere;
col = lerp(col, lerp(col, rustC, 0.55), stain * (1.0 - chip));
float3 chipC = lerp(float3(0.56, 0.56, 0.55) * (0.9 + 0.2 * fine), rustC, chipRust);
col = lerp(col, chipC, chip);
float r = saturate(max(bloom, thick) + chip * chipRust);
rough = lerp(rough, 0.92, r);
metal = lerp(metal, 0.0, r);
rough = lerp(rough, 0.45, chip * (1.0 - chipRust));
metal = lerp(metal, 1.0, chip * (1.0 - chipRust));
// Rusted through: no metal left (only sheet metal; Holey is 0 on her frame, engine and wheels, which pit).
// (Filled holes close from their edge in: OpenCut is HoleCut lowered by how far it's filled, -1 when full.)
float solid = R.Solid(rf, OpenCut, Holey);
// Body filler where it had rusted through (Sim/Condition/Filler.h): pale and lumpy, smooth once sanded,
// gone under primer and paint with the rest of the panel.
float putty = (Holey > 0.5 && HoleCut > 0.0 && rf < HoleCut) ? solid : 0.0;
putty *= saturate(1.0 - primedHere - paintedHere);
// Spread, it is the mixed paste's khaki-pink grey (filler and its red hardener), lumpy and with a dull sheen; sanded, it
// goes pale, chalky and dead flat in patches that spread as the sanding goes on (the person, 14 Dec 2026: "The sander
// should change the colour of the filled parts").
float sandHere = saturate(Sanded * 1.35 - 0.35 * fine);
float3 wetPutty = float3(0.36, 0.31, 0.27) * (0.9 + 0.2 * fine);
float3 dryPutty = float3(0.64, 0.62, 0.57) * (0.95 + 0.1 * fine);
col = lerp(col, lerp(wetPutty, dryPutty, sandHere), putty);
rough = lerp(rough, lerp(0.7, 0.96, sandHere), putty);
metal = lerp(metal, 0.0, putty);
// Grime: darker, duller, more of it in the noise's high places.
float g = saturate(Grime * (0.5 + grimeN)) * 0.55 * (1.0 - worked);
col = lerp(col, col * 0.45 + float3(0.035, 0.03, 0.025), g);
rough = lerp(rough, 0.95, g * 0.7);
// Blasted steel's tooth: a fine speckle.
col *= lerp(1.0, 0.92 + 0.16 * fine, Bare);
if (Mode < 0.5) return float4(col, rough);
if (Mode < 1.5) return float4(metal, 0, 0, 0);
if (Mode > 2.5) return float4(solid, 0, 0, 0);
// Mode 2: the surface's bent normal, in the part's frame (Docs/VehicleLook.md). Heights in cm: pressed
// steel's long ripple, the paint's orange peel (less on primer, none on bare steel), blasted steel's
// tooth, rust's pitted scale; grime fills the fine detail in. Only the normal: the colour and the
// layers above are untouched, and it's one surface, so nothing to fight in depth.
float px = max(length(fwidth(p)), 1e-4);
float3 gr = 0.12 * 0.03 * F.G(p * 0.03) + 0.05 * 0.07 * F.G(p * 0.07 + 2.1);
float peel = 0.004 * (1.0 - 0.6 * Primed) * (1.0 - Bare) * (1.0 - 0.5 * thin) * F.Fade(px, 1.2);
gr += peel * 1.2 * F.G(p * 1.2 + 5.3);
gr += 0.006 * max(Bare, bareHere) * 3.0 * F.G(p * 3.0 + 1.9) * F.Fade(px, 3.0);
// (Blasted steel's peen, finer still, and rust's crust raised over its pits: the clip's relief.)
gr += 0.003 * bareHere * 9.0 * F.G(p * 9.0 + 6.1) * F.Fade(px, 9.0);
gr += 0.08 * r * (0.5 + rustHt) * 2.4 * F.G(p * 2.4 + 2.2) * F.Fade(px, 2.4);
gr += 0.05 * r * 0.7 * F.G(p * 0.7 + 8.8) * F.Fade(px, 0.7) + 0.02 * r * 1.6 * F.G(p * 1.6 + 4.4) * F.Fade(px, 1.6);
gr += 0.06 * putty * (1.0 - Sanded) * 0.9 * F.G(p * 0.9 + 3.7) * F.Fade(px, 0.9);
gr *= 1.0 - 0.6 * g;
float3 n = normalize(Nl);
float3 nb = normalize(n - (gr - n * dot(gr, n)));
return float4(nb, 0);
"""


# Dead Iron's rust field (Docs/Condition.md), the same as the rules' (Source/DeadIron/Sim/Condition):
# pasted ahead of PAINT_HLSL in the paint material's custom node.
RUST_HLSL = open(os.path.join(PROJECT, "Tools", "vehicle_look", "rust.hlsl")).read() + "\n"


def condition_inputs(m, num):
    """The paint material's inputs for a part's condition (Source/DeadIron/Condition/DIConditionLook.cpp
    sets them): its rust boxes (UV1, UV2: where rust starts), its pivot on her and the importer's axis
    swap (so the field is in her design frame), the rust field's cuts, whether this surface rusts
    through, and up to four dents' chips (centre and radius in the mesh frame, cm; how much paint came
    off; how rusty the bare metal has gone) and their creases (CreaseA/K/B: the fold's ends and kink in
    the mesh frame, cm, A's w its width), where the paint cracked open."""
    def vec(name, y, rgba):
        return expr(m, unreal.MaterialExpressionVectorParameter, -1600, y, parameter_name=name,
                    default_value=unreal.LinearColor(*rgba))

    def uv(i, y):
        return expr(m, unreal.MaterialExpressionTextureCoordinate, -1600, y, coordinate_index=i)

    return [
        ("Box01", uv(1, 1000), ""), ("Box23", uv(2, 1100), ""),
        ("Pivot", vec("Pivot", 1200, (0, 0, 0, 0)), ""), ("GltfMap", num("GltfMap", -1600, 1300, 0.0), ""),
        ("BloomCut", num("BloomCut", -1600, 1400, -1.0), ""), ("ThickCut", num("ThickCut", -1600, 1500, -1.0), ""),
        ("HoleCut", num("HoleCut", -1600, 1600, -1.0), ""), ("Holey", num("Holey", -1600, 1700, 0.0), ""),
        ("OpenCut", num("OpenCut", -1800, 1600, -1.0), ""), ("Sanded", num("Sanded", -1800, 1700, 0.0), ""),
        ("Dent0", vec("Dent0", 1800, (0, 0, 0, 0)), "RGBA"), ("Dent1", vec("Dent1", 1900, (0, 0, 0, 0)), "RGBA"),
        ("Dent2", vec("Dent2", 2000, (0, 0, 0, 0)), "RGBA"), ("Dent3", vec("Dent3", 2100, (0, 0, 0, 0)), "RGBA"),
        ("ChipA", vec("ChipA", 2200, (0, 0, 0, 0)), "RGBA"), ("ChipRustA", vec("ChipRustA", 2300, (0, 0, 0, 0)), "RGBA"),
    ] + [(f"Crease{e}{i}", vec(f"Crease{e}{i}", 2400 + 100 * (3 * i + j), (0, 0, 0, 0)), "RGBA")
         for i in range(4) for j, e in enumerate("AKB")]


SURF_DIR = "/Game/Workshop/Surfaces"
# (Data/Workshop/Surfaces, Tools/workshop/make_surfaces.py) name: (file, sRGB colour or linear data)
SURFACES = {"RustTex": ("rust_color.png", True), "RustHt": ("rust_height.png", False), "FlakeTex": ("paint_flake.png", False),
            "GrainTex": ("steel_grain.png", False), "PitTex": ("pits.png", False)}


def surface_textures():
    """The workshop's surface textures imported to /Game/Workshop/Surfaces as T_<name>: the rust's colour
    as sRGB colour, the rest as linear data (heights and masks), all tiling (wrap)."""
    out = {}
    for name, (fname, srgb) in SURFACES.items():
        src = os.path.join(PROJECT, "Data", "Workshop", "Surfaces", fname)
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", src)
        t.set_editor_property("destination_path", SURF_DIR)
        t.set_editor_property("destination_name", "T_" + name)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        asset_tools.import_asset_tasks([t])
        tex = unreal.load_asset(SURF_DIR + "/T_" + name)
        if not tex:
            unreal.log_error("[DeadIron] workshop: %s didn't import" % src)
            continue
        try_set(tex, "srgb", srgb)
        cs = enum("TextureCompressionSettings", "TC_DEFAULT")
        if cs is not None:
            try_set(tex, "compression_settings", cs)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        out[name] = tex
    log("%d surface textures in %s" % (len(out), SURF_DIR))
    return out


def paint_material():
    m = new_material("M_DIVehiclePaint")
    try_set(m, "used_with_static_lighting", True)
    try_set(m, "used_with_nanite", True)

    def num(name, x, y, v):
        return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)

    def vec(name, x, y, rgba):
        return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                    default_value=unreal.LinearColor(*rgba))

    none = mask_default_texture()

    def tex(name, x, y):
        t = expr(m, unreal.MaterialExpressionTextureObjectParameter, x, y, parameter_name=name)
        if none:
            try_set(t, "texture", none)
        st = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
        if st is not None:
            try_set(t, "sampler_type", st)
        return t

    # (The normal's detail is worked out in the part's frame and sent to the world.)
    try_set(m, "tangent_space_normal", False)
    pos = expr(m, unreal.MaterialExpressionLocalPosition, -1400, 0)
    nloc = expr(m, unreal.MaterialExpressionTransform, -1400, -120)
    src = enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_WORLD")
    dst = enum("MaterialVectorCoordTransform", "TRANSFORM_LOCAL")
    if src is not None:
        try_set(nloc, "transform_source_type", src)
    if dst is not None:
        try_set(nloc, "transform_type", dst)
    mel.connect_material_expressions(expr(m, unreal.MaterialExpressionVertexNormalWS, -1600, -120), "", nloc, "")
    # The water's marks (Docs/Wet.md): grime washed off below the water, then the wet and mud over the look.
    wet = wet_nodes.Wet(m, -2200, -1400)
    shared = [
        ("P", pos, ""), ("Nl", nloc, ""),
        ("Color", expr(m, unreal.MaterialExpressionVectorParameter, -1400, 120, parameter_name="Color",
                       default_value=unreal.LinearColor(0.3, 0.32, 0.25, 1)), ""),
        ("Metallic", num("Metallic", -1400, 240, 0.0), ""), ("Roughness", num("Roughness", -1400, 340, 0.7), ""),
        ("Rust", num("Rust", -1400, 440, 0.0), ""), ("Grime", mask(m, -1200, 540, wet.washed(num("Grime", -1400, 540, 0.0)), True, False, False, False), ""),
        ("Bare", num("Bare", -1400, 640, 0.0), ""), ("Patchy", num("Patchy", -1400, 740, 0.0), ""),
        ("Primed", num("Primed", -1400, 840, 0.0), ""),
        # The work map (DIWorkshopLook): where it was blasted, primed and painted, and the new paint's look.
        ("WorkMask", tex("WorkMask", -1700, 940), ""), ("WorkOrigin", vec("WorkOrigin", -1700, 1090, (0, 0, 0, 0)), ""),
        ("WorkDims", vec("WorkDims", -1700, 1190, (1, 1, 1, 1)), "RGBA"), ("WorkAtlas", vec("WorkAtlas", -1700, 1290, (1, 1, 0, 0)), ""),
        ("WorkVoxel", num("WorkVoxel", -1700, 1390, 3.0), ""), ("WorkOn", num("WorkOn", -1700, 1490, 0.0), ""),
        ("PaintColor", vec("PaintColor", -1700, 1590, (0.6, 0.1, 0.1, 1)), ""), ("PaintRough", num("PaintRough", -1700, 1690, 0.2), ""),
        ("PaintMetal", num("PaintMetal", -1700, 1790, 0.0), ""), ("BareColor", vec("BareColor", -1700, 1890, (0.55, 0.55, 0.56, 1)), ""),
        ("PrimerColor", vec("PrimerColor", -1700, 1990, (0.45, 0.46, 0.45, 1)), ""),
        # The fine mask (Workshop/DIWorkPaint sets it on a part being worked): r bare, g primer, b paint,
        # laid over the part by its UV 3 (Tools/vehicles/ue_import_vehicles.py fine_uvs).
        ("FineMask", tex("FineMask", -1900, 940), ""), ("FineOn", num("FineOn", -1900, 1090, 0.0), ""),
        ("UV3", expr(m, unreal.MaterialExpressionTextureCoordinate, -1900, 1190, coordinate_index=3), ""),
    ] + surfaces(m) + condition_inputs(m, num)
    outs = []
    for mode in range(4):
        k = expr(m, unreal.MaterialExpressionConstant, -1000, 1000 + mode * 100, r=float(mode))
        outs.append(custom(m, -700, mode * 400, RUST_HLSL + PAINT_HLSL, shared + [("Mode", k, "")]))
    look, metal, bent, solid = outs
    # Holes (Docs/Condition.md): where sheet metal has rusted through, nothing is drawn.
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "opacity_mask_clip_value", 0.5)
    mel.connect_material_property(mask(m, -400, 1200, solid, True, False, False, False), "", M.MP_OPACITY_MASK)
    look, metal = wet.apply(look, mask(m, -500, 400, metal, True, False, False, False), wet_nodes.POROUS["Paint"])
    look, metal = oil_nodes.apply(m, -500, 2400, look, metal)
    mel.connect_material_property(mask(m, -400, 0, look, True, True, True, False), "", M.MP_BASE_COLOR)
    mel.connect_material_property(mask(m, -400, 100, look, False, False, False, True), "", M.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", M.MP_METALLIC)
    nw = expr(m, unreal.MaterialExpressionTransform, -200, 800)
    src = enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_LOCAL")
    dst = enum("MaterialVectorCoordTransform", "TRANSFORM_WORLD")
    if src is not None:
        try_set(nw, "transform_source_type", src)
    if dst is not None:
        try_set(nw, "transform_type", dst)
    # The mud's relief and its flat face over the paint's own detail (Tools/mud/mud_look.hlsl).
    mel.connect_material_expressions(wet.bend(mask(m, -400, 800, bent, True, True, True, False)), "", nw, "")
    mel.connect_material_property(nw, "", M.MP_NORMAL)
    return finish(m)


# --- M_DIVehicleSurface: the surface library on the rebuilt trucks --------------------------------------
# The trucks (all of them the Blender rebuild now: Docs/VehicleRebuild.md, /Game/Vehicles) wear the surface library
# (Docs/Surfaces.md: Data/Surfaces, imported to /Game/Vehicles/Surfaces by Tools/surfaces/ue_build_surfaces.py)
# aged by its own recipe (Tools/surfaces/age.hlsl, the one the person judged in the previews), in place of
# M_DIVehiclePaint's procedural look. It takes every parameter M_DIVehiclePaint takes, so DIWorkshopLook,
# DIConditionLook and DIWorkPaint drive it unchanged, and the game's rules still say where: one custom node
# (GAME_HLSL below, with Dead Iron's rust field) turns them into what age.hlsl reads:
#   Wear  edge (the piece's edges from its rust box, a crease, a chip), cavity, low (its lower lip, a floor
#         water lies on, low on her, and wherever the rules' rust field has rust), dent;
#   Work  blasted, primed, painted (its fine mask or work map, as M_DIVehiclePaint reads them); Cond;
#   and the holes (the rules' rust-through: age.hlsl's own holes are not drawn, so what you see is what the
#   welder finds) and the body filler in them.
# UV0 on a rebuilt part is in metres (box projected), so every texture lands at its true size.
SURF_LIB_DIR = "/Game/Vehicles/Surfaces"
SURF_AGE_SETS = [("SB", "steel_blasted"), ("SP", "steel_pitted"), ("RL", "rust_light"), ("RH", "rust_heavy"),
                 ("PR", "primer"), ("PG", "paint_gloss"), ("PO", "paint_old"), ("GR", "grime"), ("MD", "mud_dust")]

VSURF_GAME_HLSL = """
struct FDIVSurf
{
    float4 WTap(Texture2D T, SamplerState S, float4 D, float2 At, float2 xy, float z)
    {
        if (z < 0.0 || z > D.z - 1.0) return float4(0, 0, 0, 0);
        float gr = max(D.w, 1.0);
        float tx = fmod(z, gr), ty = floor(z / gr);
        float2 q = float2(tx * D.x, ty * D.y) + clamp(xy, 0.5, D.xy - 0.5);
        return T.SampleLevel(S, q / max(At, float2(1, 1)), 0);
    }
    float DentIn(float3 q, float4 Dent)
    {
        if (Dent.w <= 0.0) return 0.0;
        return smoothstep(1.0, 0.35, length(q - Dent.xyz) / Dent.w);
    }
};
FDIVSurf V;
FDIRust R;
float3 p = P;
float3 nl0 = normalize(Nl);
// The work done where it was done (as M_DIVehiclePaint reads it): blasted, primed, painted, 0 .. 1.
float3 lay = float3(0, 0, 0);
float wOn = 0.0;
// (A millimetre grain, so the work comes up in specks with a ragged edge, never as an even wash: build 26.)
float3 gq = floor(p * 8.0);
float grn = frac(sin(dot(gq, float3(12.9898, 78.233, 37.719))) * 43758.5453) - 0.5;
if (FineOn > 0.5)
{
    lay = FineMask.SampleLevel(FineMaskSampler, UV3, 0).rgb + grn * 0.22;
    wOn = 1.0;
}
else if (WorkOn > 0.5)
{
    float3 wv = (p - WorkOrigin.xyz) / max(WorkVoxel, 0.01);
    float wz = wv.z - 0.5;
    float wz0 = floor(wz);
    float4 w = lerp(V.WTap(WorkMask, WorkMaskSampler, WorkDims, WorkAtlas.xy, wv.xy, wz0),
                    V.WTap(WorkMask, WorkMaskSampler, WorkDims, WorkAtlas.xy, wv.xy, wz0 + 1.0), wz - wz0);
    lay = w.rgb / max(w.a, 0.05) + grn * 0.3;
    wOn = step(0.02, w.a);
}
float bareHere = smoothstep(0.3, 0.6, lay.r) * wOn;
float primedHere = smoothstep(0.3, 0.6, lay.g) * wOn;
float paintedHere = smoothstep(0.3, 0.6, lay.b) * wOn;
// (A part painted all over: fresh paint everywhere, DIWorkshopLook's Refinished; primed all over, primer. Not where
// the work has since blasted it: the brush strips primer and paint where it blasts, and the whole part's finish only
// changes when the job finishes, so blasting a painted or primed part showed nothing until then. 0.17.0, the person:
// "it also didnt work on a painted piece of wing", 15 Dec 2026.)
float strippedHere = smoothstep(0.3, 0.6, lay.r - max(lay.g, lay.b)) * wOn;
paintedHere = max(paintedHere, Refinished * (1.0 - Primed) * (1.0 - strippedHere));
bareHere = max(bareHere, Bare * (1.0 - primedHere) * (1.0 - paintedHere));
primedHere = max(primedHere, Primed * (1.0 - paintedHere) * (1.0 - strippedHere));
// The rules' rust field in her design frame (as M_DIVehiclePaint).
float3 U = P * 0.01;
float3 G = float3(U.x, U.z, U.y);
if (GltfMap > 0.5 && GltfMap < 1.5) G = float3(U.x, U.z, -U.y);
if (GltfMap > 1.5 && GltfMap < 2.5) G = float3(-U.x, U.z, U.y);
if (GltfMap > 2.5) G = float3(-U.x, U.z, -U.y);
float3 D = float3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z));
float upN = nl0.z;
float b0 = Box01.x, b1 = Box01.y, b2 = Box23.x, b3 = Box23.y;
float rf = R.RustDrawn(D, b0, b1, b2, b3, upN);
float3 baked = float3(0.0, 0.0, 0.0);
// (Texture2DSample: filtered in the raster pass so thin edges don't sparkle far off, level 0 in ray tracing,
// where a raw Sample won't compile: closest-hit shaders, 8 Dec 2026.)
if (WearOn > 0.5) baked = Texture2DSample(WearBake, WearBakeSampler, UV3).rgb;
// Drawn rust leans on the bake's creep (B: near a real edge, seam or inside corner): it starts there and
// spreads in, and a panel's open middle holds its paint longest; the rules' own field (holes) is untouched.
// (Build 30 Scout shots: the box-led field alone put round spots all over the panels, 8 Dec 2026.)
float rfD = WearOn > 0.5 ? rf + (0.45 - baked.z) * 0.09 : rf;
float bloom = R.Bloom(rfD, BloomCut, 0.5);
float thick = R.Thick(rfD, ThickCut);
float solid = R.Solid(rf, OpenCut, Holey);
float putty = (Holey > 0.5 && HoleCut > 0.0 && rf < HoleCut) ? solid : 0.0;
putty *= saturate(1.0 - primedHere - paintedHere);
// The wear map age.hlsl wants: the part's baked one where it has it (Tools/vehicles/wear/bake_wear.py:
// R within about 1.2 cm of a real outside edge, G near an inside corner), else from the piece's rust box
// (m to its edges, Docs/Condition.md).
float edge = 0.0, low = 0.0, cavity = 0.0;
if (b0 + b1 > 0.0001)
{
    float lying = b2 < -0.5 ? 1.0 : 0.0;
    float loB = lying > 0.5 ? -1.0 - b2 : b2;
    float e = min(min(b0, b1), min(loB, b3));
    edge = 1.0 - smoothstep(0.0, 0.015, e);
    cavity = (1.0 - smoothstep(0.0, 0.03, e)) * 0.25 * lying;
    float lip = (1.0 - lying) * (1.0 - smoothstep(0.0, 0.12, b0));
    float pool = (lying > 0.5 && upN > 0.7) ? 0.25 + 0.5 * (1.0 - smoothstep(0.0, 0.12, e)) : 0.0;
    low = max(lip, pool);
}
if (WearOn > 0.5)
{
    // (The bake knows the real edges and corners: a box's edges are only where the piece's box ends.)
    edge = baked.x;
    cavity = baked.y;
    low = max(low, baked.y * 0.35);
}
low = max(low, (1.0 - smoothstep(0.35, 1.2, D.y)) * 0.35);
// Where the rules have rust, the recipe cuts down to it: bloom as water lying, scale deeper still.
low = max(low, max(bloom * 0.8, thick));
edge = max(edge, thick * 0.6);
// Dents: the hollow, the paint chipped round it and cracked open along its crease (rust.hlsl).
float c0 = R.ChipAt(P, Dent0, ChipA.x, 0.5), c1 = R.ChipAt(P, Dent1, ChipA.y, 0.5);
float c2 = R.ChipAt(P, Dent2, ChipA.z, 0.5), c3 = R.ChipAt(P, Dent3, ChipA.w, 0.5);
float2 k0 = R.CreaseAt(P, CreaseA0, CreaseK0, CreaseB0, ChipA.x, 0.5);
float2 k1 = R.CreaseAt(P, CreaseA1, CreaseK1, CreaseB1, ChipA.y, 0.5);
float2 k2 = R.CreaseAt(P, CreaseA2, CreaseK2, CreaseB2, ChipA.z, 0.5);
float2 k3 = R.CreaseAt(P, CreaseA3, CreaseK3, CreaseB3, ChipA.w, 0.5);
float chip = max(max(max(c0, c1), max(c2, c3)), max(max(k0.x, k1.x), max(k2.x, k3.x)));
float dent = max(max(V.DentIn(P, Dent0), V.DentIn(P, Dent1)), max(V.DentIn(P, Dent2), V.DentIn(P, Dent3)));
edge = max(edge, chip);
// How old it is on the library's scale (Docs/Surfaces.md: New 0, Rough runner 0.35, Non starter 0.6,
// Wreck 0.9) from the part's age as its rust shows it (Sim/Condition Starting: rust = age * 0.6; the board's
// ages New 0, Rough 0.6, Won't run 0.85, Wreck 0.97, Data/Shop/prices.json). Once blasted its rust is gone
// but a part that had rusted through stays old underneath (pitted where the rust was).
float a = saturate(Rust / 0.6);
float cond = a < 0.6 ? a * (0.35 / 0.6) : (a < 0.85 ? 0.35 + (a - 0.6) * (0.25 / 0.25) : 0.6 + (a - 0.85) * (0.3 / 0.12));
// A single perforation should not age an entire door like a wreck.
float nearRot = HoleCut > 0.0 ? 1.0 - smoothstep(0.0, 0.22, rf - HoleCut) : 0.0;
cond = min(max(cond, 0.9 * nearRot), 0.95);
if (Mode < 0.5) return float4(saturate(edge), saturate(cavity), saturate(low), saturate(dent));
if (Mode < 1.5) return float4(bareHere, primedHere, paintedHere, cond);
// Colour the surviving lip only. The red channel still uses the original opening.
float lip = (Holey > 0.5 && OpenCut > 0.0) ? solid * (1.0 - smoothstep(0.0, 0.028, rf - OpenCut)) : 0.0;
float untouched = 1.0 - saturate(max(bareHere, max(primedHere, paintedHere)));
return float4(solid, putty, lip * untouched * (1.0 - putty) * saturate(Rust * 4.0), 0.0);
"""

# Body filler over the library's look where a hole has been filled (as M_DIVehiclePaint).
VSURF_PUTTY_HLSL = """
// (As M_DIVehiclePaint: khaki-pink paste spread, pale chalky grey sanded, in patches as it goes; the look's own
// roughness stands in for the noise.)
float sandHere = saturate(Sanded * 1.35 - 0.35 * Look.a);
float3 col = lerp(Look.rgb, lerp(float3(0.36, 0.31, 0.27), float3(0.64, 0.62, 0.57), sandHere), Putty);
float rough = lerp(Look.a, lerp(0.7, 0.96, sandHere), Putty);
col = lerp(col, float3(0.075,0.026,0.011) + 0.14 * Look.rgb, Lip);
rough = lerp(rough, 0.90, Lip);
return float4(col, rough);
"""


def vehicle_surface_material():
    """M_DIVehicleSurface (see above). Needs Tools/surfaces/ue_build_surfaces.py run first (its textures)."""
    import json
    # (The scanned sets' library when Tools/surfaces/ue_build_surfaces.py made it: their tiles are the scans' own.)
    merged = os.path.join(PROJECT, "build", "surfaces", "library.json")
    with open(merged if os.path.exists(merged) else os.path.join(PROJECT, "Data", "Surfaces", "library.json")) as f:
        lib = json.load(f)

    def libtex(name):
        t = unreal.load_asset("%s/%s" % (SURF_LIB_DIR, name))
        if not t:
            raise RuntimeError("no %s/%s: run Tools/surfaces/ue_build_surfaces.py first" % (SURF_LIB_DIR, name))
        return t

    m = new_material("M_DIVehicleSurface")
    try_set(m, "used_with_static_lighting", True)
    try_set(m, "used_with_nanite", True)
    try_set(m, "tangent_space_normal", False)

    def num(name, x, y, v):
        return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)

    def vec(name, x, y, rgba):
        return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                    default_value=unreal.LinearColor(*rgba))

    none = mask_default_texture()

    def tex(name, x, y):
        t = expr(m, unreal.MaterialExpressionTextureObjectParameter, x, y, parameter_name=name)
        if none:
            try_set(t, "texture", none)
        st = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
        if st is not None:
            try_set(t, "sampler_type", st)
        return t

    def sample(name, t, uv, kind, x, y):
        st = {"color": "SAMPLERTYPE_COLOR", "normal": "SAMPLERTYPE_NORMAL"}.get(kind, "SAMPLERTYPE_LINEAR_COLOR")
        e = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name,
                 sampler_type=getattr(unreal.MaterialSamplerType, st),
                 sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        try_set(e, "texture", t)
        mel.connect_material_expressions(uv, "", e, "UVs")
        return e

    def uv0(scale, x, y):
        tc = expr(m, unreal.MaterialExpressionTextureCoordinate, x, y, coordinate_index=0)
        mul = expr(m, unreal.MaterialExpressionMultiply, x + 150, y, const_b=scale)
        mel.connect_material_expressions(tc, "", mul, "A")
        return mul

    pos = expr(m, unreal.MaterialExpressionLocalPosition, -3400, -600)
    nloc = expr(m, unreal.MaterialExpressionTransform, -3400, -720)
    try_set(nloc, "transform_source_type", enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_WORLD"))
    try_set(nloc, "transform_type", enum("MaterialVectorCoordTransform", "TRANSFORM_LOCAL"))
    mel.connect_material_expressions(expr(m, unreal.MaterialExpressionVertexNormalWS, -3600, -720), "", nloc, "")
    wet = wet_nodes.Wet(m, -2200, -2400)
    color = vec("Color", -3400, -480, (0.3, 0.32, 0.25, 1))
    primer = vec("PrimerColor", -3400, -360, (0.45, 0.46, 0.45, 1))
    # (Every parameter M_DIVehiclePaint has, so the game sets this one the same way.)
    game = [
        ("P", pos, ""), ("Nl", nloc, ""),
        ("Rust", num("Rust", -3400, -240, 0.0), ""), ("Bare", num("Bare", -3400, -140, 0.0), ""),
        ("Primed", num("Primed", -3400, -40, 0.0), ""),
        ("Refinished", num("Refinished", -3400, 60, 0.0), ""),
        ("WorkMask", tex("WorkMask", -3700, 60), ""), ("WorkOrigin", vec("WorkOrigin", -3700, 210, (0, 0, 0, 0)), ""),
        ("WorkDims", vec("WorkDims", -3700, 310, (1, 1, 1, 1)), "RGBA"), ("WorkAtlas", vec("WorkAtlas", -3700, 410, (1, 1, 0, 0)), ""),
        ("WorkVoxel", num("WorkVoxel", -3700, 510, 3.0), ""), ("WorkOn", num("WorkOn", -3700, 610, 0.0), ""),
        ("FineMask", tex("FineMask", -3900, 60), ""), ("FineOn", num("FineOn", -3900, 210, 0.0), ""),
        ("UV3", expr(m, unreal.MaterialExpressionTextureCoordinate, -3900, 310, coordinate_index=3), ""),
        # The part's baked wear map on UV 3 (Tools/vehicles/wear/bake_wear.py; DIWorkshopLook sets it).
        ("WearBake", tex("WearBake", -3900, 410), ""), ("WearOn", num("WearOn", -3900, 560, 0.0), ""),
    ] + condition_inputs(m, num)
    # (Parameters the game sets that this look takes from the library instead: kept so nothing warns.)
    # (Finish and WorkFinish carry the finish's roughness and metal: DIWorkshopLook::Apply.)
    for k, (name, v) in enumerate((("Metallic", 0.0), ("Roughness", 0.7), ("Grime", 0.0), ("Patchy", 0.0),
                                   ("PaintRough", 0.2), ("PaintMetal", 0.0))):
        num(name, -4200, -600 + k * 100, v)
    wpaint = vec("PaintColor", -4200, 0, (0.6, 0.1, 0.1, 1))
    vec("BareColor", -4200, 100, (0.55, 0.55, 0.56, 1))
    outs = []
    for mode in range(3):
        k = expr(m, unreal.MaterialExpressionConstant, -3000, 2000 + mode * 100, r=float(mode))
        outs.append(custom(m, -2800, 1200 + mode * 400, RUST_HLSL + VSURF_GAME_HLSL, game + [("Mode", k, "")]))
    wear, work4, rest = outs

    # The library's sets, each at its own tile (UV0 is in metres). (A sample's first pin is its RGB: the
    # four-channel ones go in by their RGBA pin.)
    ins = []
    hs = []
    y = -2400
    for short, name in SURF_AGE_SETS:
        meta = lib["sets"][name]
        uv = uv0(100.0 / meta["tile_cm"], -2400, y)
        ins += [(short + "c", mask(m, -1900, y, sample("T_%s_C" % name, libtex("T_%s_C" % name), uv, "color", -2100, y), True, True, True, False), ""),
                (short + "a", sample("T_%s_ARMH" % name, libtex("T_%s_ARMH" % name), uv, "data", -2100, y + 160), "RGBA"),
                (short + ("N" if short == "PO" else "n"),
                 mask(m, -1900, y + 320, sample("T_%s_N" % name, libtex("T_%s_N" % name), uv, "normal", -2100, y + 320), True, True, True, False), "")]
        hs += meta["height_mm"]
        y += 500
    hs += [0.0, 0.0]
    for i in range(4):
        ins.append(("Hs%d" % i, expr(m, unreal.MaterialExpressionConstant4Vector, -1900, 2400 + i * 80,
                                      constant=unreal.LinearColor(*hs[i * 4:i * 4 + 4])), ""))
    ins.append(("Hs4", expr(m, unreal.MaterialExpressionConstant2Vector, -1900, 2720, r=hs[16], g=hs[17]), ""))
    mw = uv0(100.0 / lib["masks"]["masks_wear"]["tile_cm"], -2400, 3000)
    ma = uv0(100.0 / lib["masks"]["masks_age"]["tile_cm"], -2400, 3150)
    # Sample the existing scans again at the size of a flake or a chip.
    oxide_uv = uv0(4.35, -2800, 3910)
    chip_uv = uv0(2.71, -2800, 4250)
    ins += [("Grain", mask(m, -2000, 3910, sample("FineOxide",libtex("T_rust_heavy_C"),oxide_uv,"color",-2250,3910),True,True,True,False),""),
            ("GrainN", mask(m, -2000, 4070, sample("FineOxideN",libtex("T_rust_heavy_N"),oxide_uv,"normal",-2250,4070),True,True,True,False),""),
            ("Fleck", sample("FineAge",libtex("T_masks_age_M"),chip_uv,"data",-2250,4250),"RGBA"),
            ("PeelN", mask(m, -2000, 4420, sample("FinePeel",libtex("T_paint_old_N"),chip_uv,"normal",-2250,4420),True,True,True,False),"")]
    ins += [("MW", sample("T_masks_wear_M", libtex("T_masks_wear_M"), mw, "data", -2100, 3000), "RGBA"),
            ("MA", sample("T_masks_age_M", libtex("T_masks_age_M"), ma, "data", -2100, 3150), "RGBA"),
            ("Wear", wear, ""),
            ("Cond", mask(m, -2400, 3300, work4, False, False, False, True), ""),
            ("Paint", mask(m, -2400, 3400, color, True, True, True, False), ""),
            ("Primer", mask(m, -2400, 3500, primer, True, True, True, False), ""),
            # The finish (matte, gloss, metal flake..: DIWorkshopLook::Apply) of a part painted all over, and
            # of the paint the workshop has laid on it (its colour too, PaintColor), so matte reads matte.
            ("Fin", vec("Finish", -2400, 3520, (0.3, 0.0, 0.0, 0.0)), "RGBA"),
            ("WFin", vec("WorkFinish", -2400, 3540, (0.3, 0.0, 0.0, 0.0)), "RGBA"),
            ("WPaint", mask(m, -2400, 3560, wpaint, True, True, True, False), ""),
            ("Work", work4, ""),
            ("UV", expr(m, unreal.MaterialExpressionTextureCoordinate, -2400, 3600, coordinate_index=0), ""),
            ("Relief", num("Relief", -2400, 3700, 1.0), "")]
    with open(os.path.join(PROJECT, "Tools", "surfaces", "age.hlsl"), encoding="utf-8") as f:
        age = f.read()
    looks = []
    for mode in range(3):
        code = age.replace("UV, Relief, Mode);", "UV, Relief, %d);" % mode)
        if code == age:
            raise RuntimeError("age.hlsl's last line changed: can't set its Mode")
        looks.append(custom(m, -1400, mode * 500, code, ins))
    look, bent, aorest = looks
    look = custom(m, -1100, 0, VSURF_PUTTY_HLSL,
                  [("Look", look, ""), ("Putty", mask(m, -1300, 200, rest, False, True, False, False), ""),
                   ("Lip", mask(m, -1300, 300, rest, False, False, True, False), ""),
                   ("Sanded", dict((n, e) for n, e, _ in game)["Sanded"], "")])
    # Holes: the rules' rust-through only (what the welder finds).
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "opacity_mask_clip_value", 0.5)
    mel.connect_material_property(mask(m, -400, 1200, rest, True, False, False, False), "", M.MP_OPACITY_MASK)
    mel.connect_material_property(mask(m, -400, 1300, aorest, False, True, False, False), "", M.MP_AMBIENT_OCCLUSION)
    # Then the water, mud and oil's marks over it, as on every truck material.
    # Blasted steel at metal 0.4, as M_DIVehiclePaint's (PR #470): fully metal, the library's matte grey steel
    # took the shed's colours and read as a beige haze in build 26 ("the surface isn't changing at all").
    bare_metal = custom(m, -1100, 600, "float bare = saturate(Work.x - max(Work.y, Work.z));\nreturn min(Metal, lerp(1.0, 0.4, bare));",
                        [("Metal", mask(m, -1300, 600, bent, False, False, False, True), ""), ("Work", work4, "")],
                        out=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    look, metal = wet.apply(look, bare_metal, wet_nodes.POROUS["Paint"])
    look, metal = oil_nodes.apply(m, -700, 2400, look, metal)
    mel.connect_material_property(mask(m, -400, 0, look, True, True, True, False), "", M.MP_BASE_COLOR)
    mel.connect_material_property(mask(m, -400, 100, look, False, False, False, True), "", M.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", M.MP_METALLIC)
    # The library's normal (tangent space, UV0's frame) into the part's frame for the mud's relief, then the world.
    nt = expr(m, unreal.MaterialExpressionTransform, -900, 800)
    try_set(nt, "transform_source_type", enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_TANGENT"))
    try_set(nt, "transform_type", enum("MaterialVectorCoordTransform", "TRANSFORM_LOCAL"))
    mel.connect_material_expressions(mask(m, -1100, 800, bent, True, True, True, False), "", nt, "")
    nw = expr(m, unreal.MaterialExpressionTransform, -200, 800)
    try_set(nw, "transform_source_type", enum("MaterialVectorCoordTransformSource", "TRANSFORMSOURCE_LOCAL"))
    try_set(nw, "transform_type", enum("MaterialVectorCoordTransform", "TRANSFORM_WORLD"))
    mel.connect_material_expressions(wet.bend(nt), "", nw, "")
    mel.connect_material_property(nw, "", M.MP_NORMAL)
    finish(m)
    if not compiles(m):
        # (The game falls back to M_DIVehiclePaint when there is none, rather than draw the default checker.)
        unreal.EditorAssetLibrary.delete_asset(m.get_path_name().split(".")[0])
        raise RuntimeError("M_DIVehicleSurface doesn't compile: deleted, the rebuilt trucks wear M_DIVehiclePaint")
    return m


# --- part collision -------------------------------------------------------------------------------

# --- M_WorkBrush: the fine mask's brush (Workshop/DIWorkPaint, Sim/Workshop/FinePaint) ----------------------
# Drawn over the whole mask (DrawMaterialToRenderTarget) each frame a jet is on the part: for each texel,
# the point of the part it covers (PosTex: xyz cm in the part's frame, w 1 on it) and its facing (NrmTex),
# the mask as it was (Prev), out comes the mask as it is now (r bare, g primer, b paint). Mode 0: a frame of
# the jet; 1: the mask made from the work map's cubes (a part first seen); 2: whole layers taken from the
# work map (a part finished at 80 % shows done). The same sums as FinePaint::Amount and Lay; SimTest/Workshop
# checks these numbers are FinePaint's.
BRUSH_HLSL = """
float4 pn = PosTex.SampleLevel(PosTexSampler, UV, 0);
float3 nn = NrmTex.SampleLevel(NrmTexSampler, UV, 0).xyz * 2.0 - 1.0;
float3 prev = Prev.SampleLevel(PrevSampler, UV, 0).rgb;
if (pn.w < 0.5) return prev;
// (Stored about the part's middle, so half floats keep a millimetre.)
pn.xyz += PosCentre.xyz;
float3 at = float3(0, 0, 0);
if (Mode > 0.5)
{
    float3 wv = (pn.xyz - WorkOrigin.xyz) / max(WorkVoxel, 0.01);
    float gr = max(WorkDims.w, 1.0);
    float z = clamp(floor(wv.z), 0.0, WorkDims.z - 1.0);
    float2 q = float2(fmod(z, gr) * WorkDims.x, floor(z / gr) * WorkDims.y) + clamp(wv.xy, 0.5, WorkDims.xy - 0.5);
    float4 w = WorkMask.SampleLevel(WorkMaskSampler, q / max(WorkAtlas.xy, float2(1, 1)), 0);
    at = w.a > 0.02 ? w.rgb / w.a : float3(0, 0, 0);
}
if (Mode > 1.5)
{
    // (The layers that just filled the part, all over it, even where the 2 cm map has no point: Take
    // says which.)
    if (Take.r > 0.5) prev = float3(1, 0, 0);
    if (Take.g > 0.5) prev.g = 1.0;
    if (Take.b > 0.5) prev.b = 1.0;
    return prev;
}
if (Mode > 0.5) return saturate(at);
float3 d = pn.xyz - Nozzle.xyz;
float along = dot(d, Dir.xyz);
float facing = -dot(normalize(nn), Dir.xyz);
if (along <= 1.0 || along > 280.0 || facing <= 0.05) return prev;
float3 across = d - Dir.xyz * along;
float sigma = max(0.5, along * Tan);
float r2 = dot(across, across) / (sigma * sigma);
if (r2 > 9.0) return prev;
float spot = exp(-0.5 * r2);
float3 hq = floor(pn.xyz * 10.0) + Seed;
float grain = frac(sin(dot(hq, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float edge = min(1.0, r2 / 4.0);
float k = min(1.0, Rate * Dt * spot * (1.0 - edge * 0.8 * (1.0 - grain)) * sqrt(facing));
if (Act < 0.5)
{
    prev.g = max(0.0, prev.g - k * STRIP);
    prev.b = max(0.0, prev.b - k * STRIP);
    prev.r = min(1.0, prev.r + k);
}
else if (Act < 1.5) prev.g = min(1.0, prev.g + k);
else prev.b = min(1.0, prev.b + k);
return prev;
"""
# FinePaint's numbers (Sim/Workshop/FinePaint.h), for SimTest to compare.
BLAST_TAN = 0.07
GUN_TAN = 0.16
BLAST_RATE = 9.0
GUN_RATE = 2.2
STRIP_RATE = 2.0


def brush_material():
    m = new_material("M_WorkBrush")
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    def num(name, y, v):
        return expr(m, unreal.MaterialExpressionScalarParameter, -900, y, parameter_name=name, default_value=v)

    def vec(name, y, rgba):
        return expr(m, unreal.MaterialExpressionVectorParameter, -900, y, parameter_name=name, default_value=unreal.LinearColor(*rgba))

    none = mask_default_texture()

    def tex(name, y):
        t = expr(m, unreal.MaterialExpressionTextureObjectParameter, -900, y, parameter_name=name)
        if none:
            try_set(t, "texture", none)
        st = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
        if st is not None:
            try_set(t, "sampler_type", st)
        return t

    ins = [("UV", expr(m, unreal.MaterialExpressionTextureCoordinate, -900, -200, coordinate_index=0), ""),
           ("PosTex", tex("PosTex", 0), ""), ("NrmTex", tex("NrmTex", 120), ""), ("Prev", tex("Prev", 240), ""),
           ("WorkMask", tex("WorkMask", 360), ""),
           ("WorkOrigin", vec("WorkOrigin", 480, (0, 0, 0, 0)), ""), ("WorkDims", vec("WorkDims", 580, (1, 1, 1, 1)), "RGBA"),
           ("WorkAtlas", vec("WorkAtlas", 680, (1, 1, 0, 0)), ""), ("WorkVoxel", num("WorkVoxel", 780, 3.0), ""),
           ("Nozzle", vec("Nozzle", 880, (0, 0, 0, 0)), ""), ("Dir", vec("Dir", 980, (1, 0, 0, 0)), ""),
           ("Tan", num("Tan", 1080, BLAST_TAN), ""), ("Rate", num("Rate", 1180, BLAST_RATE), ""), ("Dt", num("Dt", 1280, 0.0), ""),
           ("Act", num("Act", 1380, 0.0), ""), ("Mode", num("Mode", 1480, 0.0), ""), ("Seed", num("Seed", 1580, 0.0), ""),
           ("Take", vec("Take", 1680, (0, 0, 0, 0)), ""), ("PosCentre", vec("PosCentre", 1780, (0, 0, 0, 0)), "")]
    code = BRUSH_HLSL.replace("STRIP", "%.1f" % STRIP_RATE)
    c = custom(m, -400, 0, code, ins, unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mel.connect_material_property(c, "", M.MP_EMISSIVE_COLOR)
    return finish(m)


def part_collision():
    """A simple collision for each truck part mesh that has none: a box for a panel, convex hulls for
    a lump (an engine, a gearbox, an axle) so it sits on the floor as it would."""
    sub = None
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:
        sub = None
    lib = sub or unreal.EditorStaticMeshLibrary
    done = 0
    for path in unreal.EditorAssetLibrary.list_assets("/Game/Vehicles", recursive=True, include_folder=False):
        name = path.split("/")[-1].split(".")[0]
        if not name.startswith("SM_"):
            continue
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        try:
            if lib.get_simple_collision_count(mesh) > 0:
                continue
        except Exception:
            pass
        box = mesh.get_bounding_box()
        size = box.max - box.min
        dims = sorted([abs(size.x), abs(size.y), abs(size.z)])
        thin = dims[0] < 0.2 * dims[2]
        ok = False
        if not thin and dims[0] > 25:
            try:
                ok = lib.set_convex_decomposition_collisions(mesh, 6, 16, 100000)
            except Exception:
                ok = False
        if not ok:
            lib.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        done += 1
    log("collision added to %d part meshes" % done)


# --- sounds ---------------------------------------------------------------------------------------

LOOPS = ("blast_0", "spray_gun_0", "air_hiss_0", "oil_squirt_0", "washer_motor_0", "washer_jet_0", "washer_splash_0",
         "gen_small_run_0", "gen_field_run_0", "gen_rattle_0", "door_motor_0", "door_rattle_0", "hoist_lift_0", "hoist_travel_0",
         "comp_run_0", "impact_run_0", "weld_arc_0", "sand_0", "fill_spread_0")
DEAD_IRON_TOOLS = ("ratchet-A_*", "clink-A_*", "pump-C_*", "hit-A_*", "hit-D_*", "drop-C")


def sounds():
    files = sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "Workshop", "*.wav")))
    for pat in DEAD_IRON_TOOLS:
        files += sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "DeadIron", "Tools", pat + ".wav")))
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", SOUND_DIR)
        t.set_editor_property("destination_name", os.path.splitext(os.path.basename(f))[0].replace("-", "_"))
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    asset_tools.import_asset_tasks(tasks)
    for name in LOOPS:
        s = unreal.load_asset(SOUND_DIR + "/" + name)
        if s:
            try_set(s, "looping", True)
            unreal.EditorAssetLibrary.save_loaded_asset(s)
    log("%d sounds imported to %s" % (len(tasks), SOUND_DIR))


def import_small(src, dest, name, what):
    """A small glTF model (Tools/workshop: the wheel nut, the bolts and screws) imported as dest/name, with
    no collision and Nanite off (they are tiny and drawn many times over)."""
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    asset_tools.import_asset_tasks([t])
    path = dest + "/" + name
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        # (Interchange makes a folder of assets for a glb: <dest>/<file>/StaticMeshes/...)
        stem = os.path.splitext(os.path.basename(src))[0]
        found = [a for a in (unreal.load_asset(p) for p in unreal.EditorAssetLibrary.list_assets(dest + "/" + stem, recursive=True, include_folder=False))
                 if isinstance(a, unreal.StaticMesh)]
        if len(found) != 1:
            raise RuntimeError("no static mesh from " + src)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
        unreal.EditorAssetLibrary.rename_asset(found[0].get_path_name().split(".")[0], path)
        mesh = unreal.load_asset(path)
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, ns, True)
    except Exception as e:
        log("%s: couldn't turn Nanite off (%s)" % (what, e))
    # (Drawn as instances: the glb's own materials need the instanced usage, or the game draws the default
    # material on them. 0.17.0 logged it for wheel_nut/Materials/zinc_plated_steel.)
    for sm in mesh.get_editor_property("static_materials") or []:
        mi = sm.get_editor_property("material_interface")
        base = mi.get_base_material() if mi else None
        if base and not base.get_editor_property("used_with_instanced_static_meshes"):
            try_set(base, "used_with_instanced_static_meshes", True)
            unreal.MaterialEditingLibrary.recompile_material(base)
            unreal.EditorAssetLibrary.save_loaded_asset(base)
            log("%s: %s now used with instanced meshes" % (what, base.get_path_name()))
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    b = mesh.get_bounding_box()
    log("%s -> %s: %.1f x %.1f x %.1f cm" % (what, path, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z))
    return mesh


def wheel_nut():
    import_small(os.path.join(PROJECT, "Data", "Workshop", "WheelNut", "wheel_nut.glb"), "/Game/Workshop", "SM_WheelNut", "wheel nut")


# The bolts and screws (Tools/workshop/make_bolt_heads.py): heads drawn on every part's fixings done up, and
# the whole bolt or screw once it is out, falling to the ground (DITeardownComponent, DIFallenBolt).
BOLTS = (("bolt_head", "SM_BoltHead"), ("bolt", "SM_Bolt"), ("screw_head", "SM_ScrewHead"), ("screw", "SM_Screw"))


def bolts():
    for stem, name in BOLTS:
        import_small(os.path.join(PROJECT, "Data", "Workshop", "Bolts", stem + ".glb"), "/Game/Workshop", name, stem.replace("_", " "))
    log("bolts PASS: %d models" % len(BOLTS))


# --- M_FitGlow ----------------------------------------------------------------------------------------

GLOW_SCREEN = 0.7   # the glow's rim as a share of the screen's white (its face 0.55 of that)


def screen_scale(m, x, y):
    """Multiplied into emissive, makes it read the same on screen whatever the eye's adaptation (1 = the
    screen's white): EyeAdaptationInverse, else 1 / EyeAdaptation (as Tools/lights/ue_import_lights.py)."""
    if hasattr(unreal, "MaterialExpressionEyeAdaptationInverse"):
        return expr(m, unreal.MaterialExpressionEyeAdaptationInverse, x, y)
    eye = expr(m, unreal.MaterialExpressionEyeAdaptation, x - 200, y)
    div = expr(m, unreal.MaterialExpressionDivide, x, y, const_a=1.0)
    mel.connect_material_expressions(eye, "", div, "B")
    return div


def fit_glow_material():
    """M_FitGlow: the highlight drawn over a part (Workshop/DIWorkshopHands: the part you are on with the
    torque wrench or screwdriver, one ready to lift off, and the place a part you carry goes on). Unlit,
    translucent, two-sided, seen through whatever is in front of it (as Dead Iron's glow), its rim brighter
    than its face, pulsing gently when Pulse is 1. Parameters Colour, Opacity, Pulse."""
    m = new_material("M_FitGlow")
    translucent(m, None)
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try_set(m, "two_sided", True)
    try_set(m, "disable_depth_test", True)
    # (Drawn over the rebuilt trucks' Nanite parts too: without the usage a cooked game drew the default
    # material instead, "M_FitGlow missing usage flag Nanite", 0.11.0.)
    try_set(m, "used_with_nanite", True)
    col = expr(m, unreal.MaterialExpressionVectorParameter, -900, -200, parameter_name="Colour", default_value=unreal.LinearColor(0.95, 0.83, 0.42, 1.0))
    opa = expr(m, unreal.MaterialExpressionScalarParameter, -900, 100, parameter_name="Opacity", default_value=0.3)
    pulse = expr(m, unreal.MaterialExpressionScalarParameter, -900, 300, parameter_name="Pulse", default_value=0.0)
    # Pulse: 1 + Pulse * 0.35 * sin(time * 5).
    tm = expr(m, unreal.MaterialExpressionTime, -1100, 450)
    tsc = expr(m, unreal.MaterialExpressionMultiply, -950, 450, const_b=5.0)
    mel.connect_material_expressions(tm, "", tsc, "A")
    sn = expr(m, unreal.MaterialExpressionSine, -800, 450, period=6.2831853)
    mel.connect_material_expressions(tsc, "", sn, "")
    amp = expr(m, unreal.MaterialExpressionMultiply, -650, 350, const_b=0.35)
    mel.connect_material_expressions(pulse, "", amp, "A")
    wob = expr(m, unreal.MaterialExpressionMultiply, -500, 400)
    mel.connect_material_expressions(amp, "", wob, "A")
    mel.connect_material_expressions(sn, "", wob, "B")
    beat = expr(m, unreal.MaterialExpressionAdd, -350, 400, const_a=1.0)
    mel.connect_material_expressions(wob, "", beat, "B")
    # Rim: the faces seen side-on brighter (Fresnel), 0.55 .. 1.
    fres = expr(m, unreal.MaterialExpressionFresnel, -900, 600, exponent=2.0)
    rim = expr(m, unreal.MaterialExpressionLinearInterpolate, -650, 600, const_a=0.55, const_b=1.0)
    mel.connect_material_expressions(fres, "", rim, "Alpha")
    shade = expr(m, unreal.MaterialExpressionMultiply, -350, 600)
    mel.connect_material_expressions(rim, "", shade, "A")
    mel.connect_material_expressions(beat, "", shade, "B")
    # Brightness in the SCREEN's white, not in nits: x EyeAdaptationInverse, so the glow reads the same in
    # a dim shed (the eye opened right up) as in the sun. A fixed 2.5 nits went to blown white, the whole
    # parts book and telephone, once the lighting went physical (0.21.0, the person: "whats happenned to
    # the parts book!?"). GLOW_SCREEN of the screen's white at the rim, under it on the face.
    glow = expr(m, unreal.MaterialExpressionMultiply, -200, -100, const_b=GLOW_SCREEN)
    mel.connect_material_expressions(col, "", glow, "A")
    lit0 = expr(m, unreal.MaterialExpressionMultiply, -50, -50)
    mel.connect_material_expressions(glow, "", lit0, "A")
    mel.connect_material_expressions(shade, "", lit0, "B")
    lit = expr(m, unreal.MaterialExpressionMultiply, 100, -50)
    mel.connect_material_expressions(lit0, "", lit, "A")
    mel.connect_material_expressions(screen_scale(m, -50, -250), "", lit, "B")
    op = expr(m, unreal.MaterialExpressionMultiply, -200, 150)
    mel.connect_material_expressions(opa, "", op, "A")
    mel.connect_material_expressions(shade, "", op, "B")
    opc = expr(m, unreal.MaterialExpressionSaturate, -50, 150)
    mel.connect_material_expressions(op, "", opc, "")
    mel.connect_material_property(lit, "", M.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opc, "", M.MP_OPACITY)
    finish(m)
    log("M_FitGlow -> %s/M_FitGlow" % MAT_DIR)


def build():
    # (The shader compiler's own errors in the log, not only "Failed to compile Material": build 24.)
    for cmd in ("r.ShaderDevelopmentMode 1",):
        try:
            unreal.SystemLibrary.execute_console_command(None, cmd)
        except Exception:
            pass
    for name, fn in (("paint", paint_material), ("surface (rebuilt trucks)", vehicle_surface_material), ("work brush", brush_material), ("spray coat", coat_material), ("part collision", part_collision), ("sounds", sounds), ("wheel nut", wheel_nut),
                     ("bolts", bolts), ("fit glow", fit_glow_material)):
        try:
            fn()
            log("%s done" % name)
        except Exception as e:
            unreal.log_error("[DeadIron] workshop: %s failed: %s" % (name, e))


if __name__ == "__main__":
    build()
