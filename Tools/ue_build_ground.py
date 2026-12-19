"""Build the ground's rut materials in the Unreal editor (Docs/Ground.md, "Drawing the ruts").

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_ground.py" -unattended

Safe to run again: it makes the assets afresh. Nothing it makes is tracked in Git (/Content is
ignored); this script is their source.

  /Game/Ground/MPC_Ground          PatchBox (middle x, y; half width; hole's half width, all cm),
                                   PatchGrid (cell cm, texels, fade cm, drop cm) and RutWindow (the
                                   rut picture's middle x, y; fade from, to, cm), set each frame by
                                   ARutPatch (Source/DeadIron/Ground/RutPatch.cpp)
  /Game/Ground/MF_GroundRuts       the mud look, for the BASE ground's material and the patch's: takes
                                   the ground's BaseColor and Roughness, a RutTex texture object (on the
                                   base ground a texture parameter named "RutTex", set through
                                   UGroundMemorySubsystem::AddGroundMaterial) and Painted (1 on the base
                                   ground); gives them back with ruts darkened, turf torn, water standing.
  /Game/Ground/MF_GroundPatchHole  for the BASE ground's material: a World Position Offset that drops
                                   its vertices inside the patch's hole out of the way, so the patch
                                   and the base never share a plane (no z-fighting). Add its output to
                                   the base material's World Position Offset.
  /Game/Ground/M_MudClod          the flung mud's fallback material (Docs/Mud.md; Tools/ue_build_mud.py makes its own).
  /Game/Ground/M_GroundPatch       the patch: heights from the survey and change textures by World
                                   Position Offset, the change faded out toward the rim, world-space
                                   normals from the textures (sharp rut walls), the map's
                                   MF_GroundSurface (if made) under MF_GroundRuts. Textures ChangeTex and SurveyTex are set by ARutPatch.

Units: centimetres; the textures hold metres. Sim grid: 12.5 cm; texel (i, j) of the survey is the
point (i, j) x 12.5 cm, of the change the point (i + 0.5, j + 0.5) x 12.5 cm (the dig map's own).
"""
import unreal

DIR = "/Game/Ground"
BLACK = "/Engine/EngineResources/Black.Black"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary


def make(cls, **props):
    """An engine struct with its properties set one by one (UE 5.8's Python takes no keywords when
    making one: CollectionVectorParameter(parameter_name=...) raises "takes at most 0 arguments")."""
    value = cls()
    for key, v in props.items():
        value.set_editor_property(key, v)
    return value


def log(msg):
    unreal.log("[DeadIron] " + msg)


def fresh(name, cls, factory):
    path = DIR + "/" + name
    if cls is unreal.MaterialParameterCollection and assets.does_asset_exist(path):
        # Materials elsewhere reference the collection, so it can't be deleted and made again: reuse it.
        return unreal.load_asset(path)
    if cls is unreal.MaterialFunction and assets.does_asset_exist(path):
        # Emptied and filled again, never deleted: the map's materials (M_EstateGround, M_BakedGround,
        # M_ProvingGround...) call these functions, and a call to a function made afresh comes out unwired
        # (0.4.0: the estate drew base colour 0 and roughness 0, a pale mirror, after this script ran last).
        f = unreal.load_asset(path)
        mel.delete_all_material_expressions_in_function(f)
        # (UE 5.8 leaves some FunctionInputs behind; each run then added another set, and a caller's second
        # 'RutTex' came out unwired: 0.5.1's estate drew the default checker. Delete what's left one by one.)
        for e in list(mel.get_material_function_expressions(f)):
            mel.delete_material_expression_in_function(f, e)
        return f
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return asset_tools.create_asset(name, DIR, cls, factory)


def custom(owner, code, inputs, out_type, x, y, in_function=False, desc=""):
    """A Custom HLSL node with named inputs."""
    if in_function:
        node = mel.create_material_expression_in_function(owner, unreal.MaterialExpressionCustom, x, y)
    else:
        node = mel.create_material_expression(owner, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("description", desc)
    node.set_editor_property("output_type", out_type)
    node.set_editor_property("inputs", [make(unreal.CustomInput, input_name=n) for n in inputs])
    return node


def collection_param(owner, mpc, name, x, y, in_function=False):
    make = mel.create_material_expression_in_function if in_function else mel.create_material_expression
    node = make(owner, unreal.MaterialExpressionCollectionParameter, x, y)
    node.set_editor_property("collection", mpc)
    node.set_editor_property("parameter_name", name)
    return node


def world_pos(owner, x, y, in_function=False):
    make = mel.create_material_expression_in_function if in_function else mel.create_material_expression
    node = make(owner, unreal.MaterialExpressionWorldPosition, x, y)
    # Where the vertex is before any offset (the flat grid, or the base ground as built).
    try:
        node.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    except Exception as e:  # noqa: BLE001 - engine versions name it differently
        unreal.log_warning("[DeadIron] world position offsets setting: %s" % e)
    return node


# ---- The collection ---------------------------------------------------------------------------

def keep_vectors(mpc, wanted):
    """MPC_Ground's vectors (name, (r, g, b, a)), left exactly as they are when they're all there with those
    defaults: nothing written, nothing saved. Materials find a collection's parameter by its id, and writing
    the whole list back made new ids every run, so the materials built before it (M_GroundPatch, and
    M_EstateWater's Spate, as ue_build_estate runs this script again after the water) lost their nodes'
    parameters: 0.10.0 build 17 "CollectionParameter has invalid parameter None" while the estate built.
    Missing ones are appended, defaults set on the parameters themselves, and any others kept."""
    params = list(mpc.get_editor_property("vector_parameters") or [])
    have = {str(p.get_editor_property("parameter_name")): k for k, p in enumerate(params)}
    changed = []
    for name, rgba in wanted:
        colour = unreal.LinearColor(*rgba)
        k = have.get(name)
        if k is None:
            params.append(make(unreal.CollectionVectorParameter, parameter_name=name, default_value=colour))
            changed.append(name + " (new)")
            continue
        now = params[k].get_editor_property("default_value")
        if max(abs(now.r - colour.r), abs(now.g - colour.g), abs(now.b - colour.b), abs(now.a - colour.a)) > 1e-6:
            params[k].set_editor_property("default_value", colour)
            changed.append(name)
    if changed:
        mpc.set_editor_property("vector_parameters", params)
        assets.save_loaded_asset(mpc)
        unreal.log("[DeadIron] MPC_Ground: changed %s" % ", ".join(changed))
    else:
        unreal.log("[DeadIron] MPC_Ground: unchanged (%d vectors), not written" % len(params))


mpc = fresh("MPC_Ground", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
keep_vectors(mpc, [
    ("PatchBox", (0, 0, 0, -1)),
    ("PatchGrid", (12.5, 2048, 300, 150)),
    # The rut picture's middle (cm) and where it fades out (cm from the middle); 0 0 0 0: nothing yet.
    ("RutWindow", (0, 0, 0, 0)),
    # Wetness thread (Source/DeadIron/Wet, Docs/Wet.md), set by UDIWetSubsystem on every machine:
    # Puddles: how full the ruts are (0..1, Sim/Wet/Puddle.h Fill), the rain now (rings), seconds (their
    # clock), the ground's own wet look (prints show less on wet ground). WetWindow: the wet tracks'
    # middle (cm), half width (cm; 0 none) and the game clock (hours). WetDry: drying rate, a print's
    # fade (game hours), the tracks' cell (cm), cells a side.
    ("Puddles", (0.33, 0, 0, 0)),
    ("WetWindow", (0, 0, 0, 0)),
    ("WetDry", (1, 0.4, 25, 512)),
    # The burns' spate (Sim/Wet/Spate.h): metres a burn and the river stand above usual, and their floods 0..1.
    ("Spate", (0, 0, 0, 0)),
])

# ---- The base ground's hole ---------------------------------------------------------------------

HOLE = """
// Inside the hole (PatchBox.w is its half width; -1 when there is no patch): drop out of the way.
float2 d = abs(WorldPos.xy - PatchBox.xy);
float inside = (PatchBox.w > 0 && max(d.x, d.y) < PatchBox.w) ? 1.0 : 0.0;
return float3(0, 0, -PatchGrid.w * inside);
"""
mf = fresh("MF_GroundPatchHole", unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
mf.set_editor_property("description", "Base ground: drops vertices under the rut patch (Docs/Ground.md). Into World Position Offset.")
hole = custom(mf, HOLE, ["WorldPos", "PatchBox", "PatchGrid"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0, True, "Patch hole")
mel.connect_material_expressions(world_pos(mf, -700, -100, True), "", hole, "WorldPos")
mel.connect_material_expressions(collection_param(mf, mpc, "PatchBox", -700, 0, True), "", hole, "PatchBox")
mel.connect_material_expressions(collection_param(mf, mpc, "PatchGrid", -700, 100, True), "", hole, "PatchGrid")
out = mel.create_material_expression_in_function(mf, unreal.MaterialExpressionFunctionOutput, 0, 0)
out.set_editor_property("output_name", "WorldPositionOffset")
mel.connect_material_expressions(hole, "", out, "")
mel.update_material_function(mf)
assets.save_loaded_asset(mf)

# ---- The mud look: ruts on any ground material -----------------------------------------------------
#
# Dead Iron's rut shading (view/terrainView.ts), from the rut picture's B (shade) and A (puddle), worked
# out on the CPU by Sim/Ground/RutShade.h. Inputs: the ground's own BaseColor and Roughness, the rut
# picture as a texture object (on the base ground a "RutTex" texture parameter that
# UGroundMemorySubsystem::AddGroundMaterial sets; on the patch its ChangeTex) and Painted (1 on the
# flat base ground: its rut walls are painted lit and shaded; 0 on the patch, whose walls are real).

RUT_COMMON = """
float n = PatchGrid.y;
float2 off = abs(WorldPos.xy - RutWindow.xy);
float fade = RutWindow.w > 0 ? 1.0 - smoothstep(RutWindow.z, RutWindow.w, max(off.x, off.y)) : 0.0;
float2 uv = WorldPos.xy / (PatchGrid.x * n);
float t = 1.0 / n;
float4 c = fade > 0.002 ? RutTex.SampleLevel(RutTexSampler, uv, 0) : float4(0, 1, 0, 0);
float rut = c.b * fade;
// Puddles: A the water standing at this point (m; Sim/Wet/PuddleWater.h near the viewer, rain run down into the
// ruts' low places, level; Puddle.h further out). Its surface is the ground's change plus it; the look comes in
// from 3 to 12 mm deep.
float level = c.r + c.a;
// (Standing water from about 1 cm: thinner reads as the wet shore, so a film between puddles doesn't join them
// into one strip on screen, 19 Dec.)
float puddle = smoothstep(0.005, 0.015, c.a) * fade;
// Its wet shore: the ground just round the water (where the water thins to nothing) soaked dark and glossy.
// (From 1 mm: a film thinner than that on a ridge between ruts drew a row of dark smudges, 19 Dec.)
float shore = smoothstep(0.001, 0.005, c.a) * (1.0 - puddle) * fade;
// Wet tyre tracks (Sim/Wet/WetTracks.h): how dark the print was laid (R, filtered) and the game
// clock when (G, the texel's own: times don't blend), faded by the clock here.
float2 woff = abs(WorldPos.xy - WetWindow.xy);
float wfade = WetWindow.z > 0 ? 1.0 - smoothstep(0.85 * WetWindow.z, WetWindow.z, max(woff.x, woff.y)) : 0.0;
float track = 0.0;
if (wfade > 0.002)
{
    float wn = WetDry.w, wc = WetDry.z;
    // (saturate: never brighter or glossier than a full print, whatever is in a texel; NaN reads 0.)
    float amount = saturate(WetTex.SampleLevel(WetTexSampler, WorldPos.xy / (wc * wn), 0).r);
    int2 wt = int2(fmod(fmod(floor(WorldPos.xy / wc), wn) + wn, wn));
    float laid = WetTex.Load(int3(wt, 0)).g;
    float age = fmod(WetWindow.w - laid + 48.0, 24.0);
    track = saturate(amount * exp(-age * max(0.05, WetDry.x) / max(0.01, WetDry.y)) * wfade * (1.0 - 0.7 * saturate(Puddles.w)));
}
// Tread marks (Docs/Ground.md "Worn ways"): up to two tyre prints over this 25 cm cell (WetTex B, A, the top
// first), each a code (Sim/Wet/WetTracks.h PrintCode): the way it rolled (5 degree steps), where its middle
// runs from the cell's middle and half its width (cm), its tread pattern and how deep its lugs pressed. Drawn
// as the lugs' imprints pressed into the ground, cut off sharp at the tyre's sides, the top print over the
// other where they cross (the person's photos, 16 Dec: deep staggered tractor chevrons, tracks over tracks).
// The lugs are measured from the world's origin, so neighbouring cells of one track line up. A live tyre's
// print (pattern 7, blocks) carries its tyre's own line and width as the ways' prints do, and shows only where the
// rut is pressed: cut off at the tyre's sides, so no lugs are cut into the rut's walls or the mud pushed up beside
// it (18 Dec: whole-texel live prints left fins of mud standing up round the wheels). An old live code (half
// width 0) still covers its cell. Patterns: 0 blocks (a truck's), 1 tractor chevrons, 2 straight bars, 3 road
// ribs, 4 a car's fine blocks, 5 military chevrons, 7 a live tyre's blocks.
// Taps (TREAD_TAPS): the depth's output also reads 1.5 cm along x and y, for the lugs' own slope (normal).
float tread = 0.0, treadCm = 0.0;
float3 treadTap = float3(0, 0, 0);
if (wfade > 0.002)
{
    float wn = WetDry.w, wc = WetDry.z;
    // (cm of ground a pixel spans: no edge sharper than that; far off, where a lug is only a pixel or two
    // across, the lugs fade into their average, a plain darker tyre track. The displacement has no screen steps
    // (fwidth is 0 there), so the camera's distance stands in for them: Nanite can't hold lugs finer than its
    // own triangles, which made fins, ripples and square pits on the 16 Dec pictures.)
    float px = max(length(fwidth(WorldPos.xy)), distance(WorldPos.xyz, CamPos.xyz) * 0.0013);
    for (int q = 0; q < TREAD_TAPS; ++q)
    {
        float2 wp = WorldPos.xy + (q == 1 ? float2(1.5, 0.0) : (q == 2 ? float2(0.0, 1.5) : float2(0.0, 0.0)));
        float2 own = floor(wp / wc);
        float2 ow = wp / wc - own;
        float2 step2 = float2(ow.x < 0.5 ? -1.0 : 1.0, ow.y < 0.5 ? -1.0 : 1.0);
        float g = 0.0, dcm = 0.0;
        bool hit = false;
        // This cell's two prints, then the nearer neighbours' (a print a crowded cell had no room for still
        // carries on from the next cell: no square notches where three tracks overlap).
        for (int cl = 0; cl < 3 && !hit; ++cl)
        {
            float2 cid = own + (cl == 1 ? float2(step2.x, 0.0) : (cl == 2 ? float2(0.0, step2.y) : float2(0.0, 0.0)));
            int2 ht = int2(fmod(fmod(cid, wn) + wn, wn));
            float4 tx = WetTex.Load(int3(ht, 0));
            float2 cc = (cid + 0.5) * wc;
            for (int sl = 0; sl < 2 && !hit; ++sl)
            {
                float code = sl == 0 ? tx.b : tx.a;
                if (!(code > 0.5)) continue;
                float k = code - 1.0;
                float deep = fmod(k, 4.0);
                k = floor(k / 4.0);
                float hw = fmod(k, 64.0);
                k = floor(k / 64.0);
                float off = (fmod(k, 64.0) - 31.0) * 2.0;
                k = floor(k / 64.0);
                int pat = int(fmod(k, 8.0));
                float ang = floor(k / 8.0) * 0.0872665;
                bool whole = hw < 0.5;
                bool live = whole || pat == 7;
                if (live && (rut <= 0.01 || (whole && cl > 0))) continue;
                float2 fw = float2(cos(ang), sin(ang));
                float x = dot(wp - cc, float2(-fw.y, fw.x)) - off;
                if (!whole && abs(x) > hw) continue;
                hit = true;
                float along = dot(wp, fw);
                // Crumbs: a little value noise (7 cm) so lugs' ends wander and their floors aren't flat.
                float2 cq = wp / 7.0;
                float2 ci = floor(cq), cf = frac(cq);
                cf = cf * cf * (3.0 - 2.0 * cf);
                float crumb = lerp(lerp(frac(sin(dot(ci, float2(41.3, 289.1))) * 43758.55), frac(sin(dot(ci + float2(1, 0), float2(41.3, 289.1))) * 43758.55), cf.x),
                                   lerp(frac(sin(dot(ci + float2(0, 1), float2(41.3, 289.1))) * 43758.55), frac(sin(dot(ci + float2(1, 1), float2(41.3, 289.1))) * 43758.55), cf.x), cf.y);
                float jit = 0.07 * (crumb - 0.5);
                float groove = 0.0;
                // (Each lug's walls slope like pressed mud, over `ramp` cm, never sharper than a pixel.)
                if (pat == 1)
                {
                    // Tractor: chevron bars 26 cm apart, a third of that wide, from each shoulder to just past the
                    // middle, the two halves staggered by half a bar.
                    float e = clamp(max(px, 3.5) / 26.0, 0.05, 0.25);
                    float fr = frac((along + 0.9 * max(x, 0.0)) / 26.0 + jit);
                    float fl = frac((along + 0.9 * max(-x, 0.0)) / 26.0 + 0.5 + jit);
                    float gr = x > -4.0 ? smoothstep(0.0, e, fr) * (1.0 - smoothstep(0.38 - e, 0.38, fr)) : 0.0;
                    float gl = x < 4.0 ? smoothstep(0.0, e, fl) * (1.0 - smoothstep(0.38 - e, 0.38, fl)) : 0.0;
                    groove = max(gr, gl);
                }
                else if (pat == 5)
                {
                    // Military cross-country: smaller chevrons, 13 cm apart, staggered.
                    float e = clamp(max(px, 2.0) / 13.0, 0.06, 0.3);
                    float fr = frac((along + 0.6 * max(x, 0.0)) / 13.0 + jit);
                    float fl = frac((along + 0.6 * max(-x, 0.0)) / 13.0 + 0.5 + jit);
                    float gr = x > -2.0 ? smoothstep(0.0, e, fr) * (1.0 - smoothstep(0.45 - e, 0.45, fr)) : 0.0;
                    float gl = x < 2.0 ? smoothstep(0.0, e, fl) * (1.0 - smoothstep(0.45 - e, 0.45, fl)) : 0.0;
                    groove = max(gr, gl);
                }
                else if (pat == 2)
                {
                    // Straight bars across the tyre, 9 cm apart, broken and staggered at its middle.
                    float e = clamp(max(px, 1.5) / 9.0, 0.08, 0.3);
                    float f = frac(along / 9.0 + 0.5 * step(0.0, x) + jit);
                    groove = smoothstep(0.08, 0.08 + e, f) * (1.0 - smoothstep(0.6 - e, 0.6, f)) * smoothstep(0.5, 1.5, abs(x));
                    // (Softer at the tyre's shoulders: bar ends standing proud there read as fence posts, 16 Dec.)
                    groove *= 1.0 - 0.6 * smoothstep(hw - 6.0, hw, abs(x));
                }
                else if (pat == 3)
                {
                    // Road ribs: zigzag grooves along the tyre.
                    float e = clamp(max(px, 0.8) / 4.5, 0.12, 0.35);
                    float zig = abs(frac(along / 6.0) - 0.5) * 2.0;
                    float rib = frac((x + 1.2 * zig) / 4.5 + jit);
                    groove = smoothstep(0.0, e, rib) * (1.0 - smoothstep(0.45 - e, 0.45, rib));
                    groove = lerp(groove, 0.5 * crumb + 0.25, 0.45);
                }
                else if (pat == 4)
                {
                    // A car's fine blocks, 4 cm, staggered row by row, smudged (a car's print is a fine scuffed band).
                    float e = clamp(max(px, 0.8) / 4.0, 0.12, 0.35);
                    float row = floor(x / 3.5);
                    float f = frac(along / 4.0 + 0.5 * fmod(abs(row), 2.0) + 2.0 * jit);
                    float side = frac(x / 3.5);
                    groove = smoothstep(0.1, 0.1 + e, f) * (1.0 - smoothstep(0.65 - e, 0.65, f)) * smoothstep(0.05, 0.05 + e, side) * (1.0 - smoothstep(0.95 - e, 0.95, side));
                    // (A dot grid read machine-stamped on the 16 Dec pictures: mostly a scuffed band, the blocks faint.)
                    groove = lerp(groove, 0.4 + 0.4 * crumb, 0.6);
                }
                else
                {
                    // Blocks 10 cm long, the two halves of the tread staggered by half a block.
                    float e = clamp(max(px, 1.5) / 10.0, 0.08, 0.3);
                    float f = frac(along / 10.0 + 0.5 * step(0.0, x) + jit);
                    groove = smoothstep(0.06, 0.06 + e, f) * (1.0 - smoothstep(0.52 - e, 0.52, f));
                }
                // The tyre's sides: pressed mud's slope, a couple of cm.
                if (!whole) groove *= 1.0 - smoothstep(hw - max(px, 2.0), hw, abs(x));
                float far = smoothstep(1.0, 3.0, px);
                groove = lerp(groove, 0.33, smoothstep(3.0, 6.0, px));
                float press = live ? smoothstep(0.01, 0.12, rut) : max(0.75, smoothstep(0.01, 0.12, rut));
                g = groove * press;
                // How deep, varying along the way (the person, 16 Dec: "dont limit it to 5cm - make it vary from
                // shallow to deeper to indicate unevenness in the road"): firm patches barely marked, soft ones pressed
                // in deep (0.25 to 1.9 x, over ~2.5 m and ~0.8 m, so it changes along each track), deeper still down in a worn
                // trough; at most 9 cm.
                float2 nq = wp / 250.0;
                float2 ni = floor(nq), nf = frac(nq);
                nf = nf * nf * (3.0 - 2.0 * nf);
                float n1 = lerp(lerp(frac(sin(dot(ni, float2(127.1, 311.7))) * 43758.55), frac(sin(dot(ni + float2(1, 0), float2(127.1, 311.7))) * 43758.55), nf.x),
                                lerp(frac(sin(dot(ni + float2(0, 1), float2(127.1, 311.7))) * 43758.55), frac(sin(dot(ni + float2(1, 1), float2(127.1, 311.7))) * 43758.55), nf.x), nf.y);
                nq = wp / 80.0;
                ni = floor(nq);
                nf = frac(nq);
                nf = nf * nf * (3.0 - 2.0 * nf);
                float n2 = lerp(lerp(frac(sin(dot(ni, float2(269.5, 183.3))) * 43758.55), frac(sin(dot(ni + float2(1, 0), float2(269.5, 183.3))) * 43758.55), nf.x),
                                lerp(frac(sin(dot(ni + float2(0, 1), float2(269.5, 183.3))) * 43758.55), frac(sin(dot(ni + float2(1, 1), float2(269.5, 183.3))) * 43758.55), nf.x), nf.y);
                float soft = 0.25 + 2.35 * saturate(0.7 * n1 + 0.45 * n2 - 0.08);
                // (Deep in a soft stretch's trough the lugs sink in further: 0.19.0, "do some at 10cm or more".)
                float sunk = 0.8 + 1.0 * saturate(-c.r / 0.15);
                float base = deep < 0.5 ? 0.8 : (deep < 1.5 ? 1.4 : (deep < 2.5 ? 3.0 : 4.5));
                float dmax = min(14.0, base * soft * sunk) * (0.8 + 0.4 * crumb);
                // The lugs press down; the mud between them squeezes up a little (crumbly ridges, not a flat floor);
                // far off, only the average pressing (the displacement can't hold the lugs).
                dcm = lerp(dmax * (g - 0.12 * (1.0 - g) * press), dmax * 0.33 * press, far);
            }
        }
        float k2 = wfade * (1.0 - puddle);
        if (q == 0)
        {
            tread = g * k2;
            treadCm = dcm * k2;
        }
        treadTap[q] = dcm * k2;
    }
}
"""

# (Only the depth reads the tread's taps for its slope.)
RUT_COMMON_TAPS = RUT_COMMON.replace("TREAD_TAPS", "3")
RUT_COMMON = RUT_COMMON.replace("TREAD_TAPS", "1")

# Deep mud (Docs/Ground.md "Deep mud"): how churned a point is (ruts and the mud pushed up beside them, not
# under standing water): where the scanned wet mud (the estate's rut_mud role) replaces the ground's own.
RUT_CHURN = """
float churn = saturate(abs(c.r) / 0.05) * fade * (1.0 - puddle);
"""

RUT_COLOUR = RUT_COMMON + RUT_CHURN + """
float3 col = BaseColor;
if (fade > 0.002)
{
    float rx = (RutTex.SampleLevel(RutTexSampler, uv + float2(t, 0), 0).b - RutTex.SampleLevel(RutTexSampler, uv - float2(t, 0), 0).b) * fade;
    float ry = (RutTex.SampleLevel(RutTexSampler, uv + float2(0, t), 0).b - RutTex.SampleLevel(RutTexSampler, uv - float2(0, t), 0).b) * fade;
    // Torn turf: bare earth (Dead Iron's ruts.earth 0x5a4632, linear), then darker in the rut. On displaced
    // ground (Painted 0) the rut's real shadow does most of that darkening, so the paint is lighter there:
    // a deep trench painted 60% darker as well read black (8 Dec, Si-Beast).
    col = lerp(col, float3(0.102, 0.061, 0.032), smoothstep(0.34, 0.66, rut) * 0.75);
    col *= 1.0 - lerp(0.2, 0.6, Painted) * rut;
    col *= lerp(1.0, clamp(1.0 + 0.9 * (rx * 0.55 - ry * 0.3), 0.55, 1.5), Painted);
}
// Deep mud: the scanned wet mud over the churned ground, walls and berms included. Projected three ways by the
// ruts' own slope (a top-down projection streaks down the steep displaced walls), and darkened as wet soil is.
// Laid over the earth and shade above, so a rut's floor
// is mud in shadow, not paint.
if (MudOn > 0.5 && churn > 0.002)
{
    float cell = max(1.0, PatchGrid.x);
    float dx = (RutTex.SampleLevel(RutTexSampler, uv + float2(t, 0), 0).r - RutTex.SampleLevel(RutTexSampler, uv - float2(t, 0), 0).r) * 100.0 * fade / (2.0 * cell);
    float dy = (RutTex.SampleLevel(RutTexSampler, uv + float2(0, t), 0).r - RutTex.SampleLevel(RutTexSampler, uv - float2(0, t), 0).r) * 100.0 * fade / (2.0 * cell);
    float3 nw = normalize(float3(-dx, -dy, 1.0));
    float3 bw = pow(abs(nw), 4.0);
    bw /= bw.x + bw.y + bw.z;
    float s = 1.0 / (MudTile * 100.0);
    float3 m = MudColor.SampleLevel(MudColorSampler, WorldPos.xy * s, 0).rgb * bw.z;
    if (bw.y > 0.01) m += MudColor.SampleLevel(MudColorSampler, WorldPos.xz * s, 0).rgb * bw.y;
    if (bw.x > 0.01) m += MudColor.SampleLevel(MudColorSampler, WorldPos.yz * s, 0).rgb * bw.x;
    // Scans are captured dry and evenly lit; wet churned mud is dark (albedo about 0.07). Scale the scan to that
    // by its own average (its smallest mip), keeping its pattern and hue: a plain 0.72 left the berms' lips a
    // bright tan in low sun (8 Dec, Si-Beast).
    float3 avg = MudColor.SampleLevel(MudColorSampler, float2(0.5, 0.5), 14.0).rgb;
    m *= 0.07 / max(dot(avg, float3(0.2126, 0.7152, 0.0722)), 0.01);
    col = lerp(col, m, churn * 0.95);
}
// A wet print darkens the ground as wet earth does.
col *= 1.0 - 0.38 * track;
// Tread grooves: pressed deeper and wetter, darker.
col *= 1.0 - 0.35 * tread;
// Water standing in the ruts: dark peaty water on the moor, but brown and silty where the ground is churned (a
// deep rut's water is the mud stirred up; the peat colour left deep rut floors black, 8 Dec), the sky in it by
// reflection.
// (Less when the whole ground is soaked dark already: in a long rain the shore drew dark rings round every low
// hump a thin film covered, 19 Dec.)
col *= 1.0 - 0.35 * shore * (1.0 - 0.7 * saturate(Puddles.w));
// (Water on worked ground is always stirred brown, at least 60%: the peat colour on the barely changed ridges
// between ruts drew dark smudges, 19 Dec.)
float silt = saturate(0.6 + abs(c.r) / 0.05) * fade;
col = lerp(col, lerp(float3(0.03, 0.026, 0.018), float3(0.085, 0.06, 0.036), silt), puddle * 0.9);
return col;
"""

# Deep mud: the ground's real depth, for the base ground's Nanite displacement (cm, up from the survey): the
# change (berm less rut), lifted flat to the water standing in a rut, the tread's lugs pressed in (a car's
# 1.5 cm to a tractor's 5 cm, varying 0.3-2.2 x along the way and deeper in troughs, up to 12 cm: treadCm), and the scanned mud's own relief (5 cm) where the ground is churned. Then (yzw) the ruts'
# world normal from the change texture (the walls lit as they really stand; the material's own normal and the
# scanned mud's are blended over it by the ground's builder).
RUT_DEPTH = RUT_COMMON_TAPS + RUT_CHURN + """
float h = c.r;
// Standing water lifts the surface to its own level (A: the water there), so a puddle is flat.
if (c.a > 0.0) h = lerp(h, level, smoothstep(0.0, 0.004, c.a));
float dry = 1.0 - puddle;
float cm = h * 100.0 * fade - treadCm * dry;
if (MudOn > 0.5 && churn > 0.002)
    cm += (MudHeight.SampleLevel(MudHeightSampler, WorldPos.xy / (MudTile * 100.0), 0).r - 0.5) * 5.0 * churn;
// (The lugs' own slope: they press down, so the ground rises where the pressing lessens. Not under water.)
float dx = -(treadTap.y - treadTap.x) / 1.5 * dry, dy = -(treadTap.z - treadTap.x) / 1.5 * dry;
if (fade > 0.002)
{
    // The surface's slope, water and all: flat across a puddle, the rut's walls where it is dry.
    float cell = max(1.0, PatchGrid.x);
    float4 e1 = RutTex.SampleLevel(RutTexSampler, uv + float2(t, 0), 0), e0 = RutTex.SampleLevel(RutTexSampler, uv - float2(t, 0), 0);
    float4 n1 = RutTex.SampleLevel(RutTexSampler, uv + float2(0, t), 0), n0 = RutTex.SampleLevel(RutTexSampler, uv - float2(0, t), 0);
    dx += ((e1.r + max(e1.a, 0.0)) - (e0.r + max(e0.a, 0.0))) * 100.0 * fade / (2.0 * cell);
    dy += ((n1.r + max(n1.a, 0.0)) - (n0.r + max(n0.a, 0.0))) * 100.0 * fade / (2.0 * cell);
}
float3 nw = normalize(float3(-dx, -dy, 1.0));
// Rain on the puddles: rings spreading from drops landing at random, in 12 cm cells, only on the water. Each
// spreads to about 5 cm and fades (19 Dec: at 25 cm cells out to 22 cm they read too big, overlapping).
if (puddle > 0.01 && Puddles.y > 0.01)
{
    float2 q = WorldPos.xy / 12.0;
    float2 ci = floor(q);
    float2 tilt = 0;
    for (int ra = -1; ra <= 1; ra++)
        for (int rb = -1; rb <= 1; rb++)
        {
            float2 cc = ci + float2(ra, rb);
            float hs = frac(sin(dot(cc, float2(12.9898, 78.233))) * 43758.5453);
            if (hs > Puddles.y) continue;
            float2 mid = cc + 0.5 + 0.6 * (float2(frac(hs * 7.13), frac(hs * 3.71)) - 0.5);
            float life = frac(Puddles.z * 1.3 + hs * 5.0);
            float2 d = q - mid;
            float r = length(d);
            float ring = r - life * 0.45;
            tilt += d / (r + 1e-3) * exp(-ring * ring * 900.0) * sin(ring * 120.0) * (1.0 - life) * (1.0 - life);
        }
    nw = normalize(nw + float3(tilt * 0.5 * puddle, 0));
}
return float4(cm, nw);
"""

RUT_CHURN_OUT = RUT_COMMON + RUT_CHURN + """
return churn;
"""

# Standing water (0..1): where the material's own detail (gravel, grass, the mud's clods) goes under a flat surface.
RUT_WATER_OUT = RUT_COMMON + RUT_CHURN + """
return puddle;
"""

RUT_ROUGH = RUT_COMMON + RUT_CHURN + """
// Mud pressed wet is glossier; a wet print shines; standing water is a mirror (rain roughens it a little).
float r = Roughness * (1.0 - 0.4 * saturate(rut));
r = lerp(r, min(r, 0.32), track);
r *= 1.0 - 0.25 * tread;
// Churned wet mud is glossy, its clods catching the light.
r = lerp(r, 0.35, churn * 0.6);
r = lerp(r, min(r, 0.25), shore);
return lerp(r, 0.06 + 0.1 * saturate(Puddles.y), puddle);
"""


def fn_input(owner, name, kind, x, y, sort):
    node = mel.create_material_expression_in_function(owner, unreal.MaterialExpressionFunctionInput, x, y)
    node.set_editor_property("input_name", name)
    node.set_editor_property("input_type", kind)
    node.set_editor_property("sort_priority", sort)
    return node


FI = unreal.FunctionInputType
rf = fresh("MF_GroundRuts", unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
rf.set_editor_property("description", "The mud look: ruts darken, tear the turf and hold water (Docs/Ground.md). Base ground and patch.")
rf.set_editor_property("expose_to_library", True)
in_colour = fn_input(rf, "BaseColor", FI.FUNCTION_INPUT_VECTOR3, -900, -200, 0)
in_rough = fn_input(rf, "Roughness", FI.FUNCTION_INPUT_SCALAR, -900, -100, 1)
in_tex = fn_input(rf, "RutTex", FI.FUNCTION_INPUT_TEXTURE2D, -900, 0, 2)
preview = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionTextureObject, -1200, 0)
preview.set_editor_property("texture", unreal.load_asset(BLACK))
mel.connect_material_expressions(preview, "", in_tex, "Preview")
in_painted = fn_input(rf, "Painted", FI.FUNCTION_INPUT_SCALAR, -900, 100, 3)
# Deep mud: the scanned wet mud for churned ground (the estate passes its rut_mud role; others leave it off).
def _tex_input(name, y, sort):
    node = fn_input(rf, name, FI.FUNCTION_INPUT_TEXTURE2D, -900, y, sort)
    pv = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionTextureObject, -1200, y)
    pv.set_editor_property("texture", unreal.load_asset(BLACK))
    mel.connect_material_expressions(pv, "", node, "Preview")
    node.set_editor_property("use_preview_value_as_default", True)
    return node


def _scalar_input(name, value, y, sort):
    node = fn_input(rf, name, FI.FUNCTION_INPUT_SCALAR, -900, y, sort)
    # (UE 5.8: PreviewValue is an FVector4f, made empty and filled field by field.)
    pv = unreal.Vector4f()
    for k in ("x", "y", "z", "w"):
        pv.set_editor_property(k, float(value))
    node.set_editor_property("preview_value", pv)
    node.set_editor_property("use_preview_value_as_default", True)
    return node


in_mud_on = _scalar_input("MudOn", 0.0, 900, 4)
in_mud_tile = _scalar_input("MudTile", 1.5, 1000, 5)
in_mud_col = _tex_input("MudColor", 1100, 6)
in_mud_h = _tex_input("MudHeight", 1200, 7)
r_wp = world_pos(rf, -900, 200, True)
# The camera (the tread's lugs fade with distance in the displacement, which has no screen steps to go by).
r_cam = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionCameraPositionWS, -900, 1300)
r_win = collection_param(rf, mpc, "RutWindow", -900, 300, True)
r_grid = collection_param(rf, mpc, "PatchGrid", -900, 400, True)
r_pud = collection_param(rf, mpc, "Puddles", -900, 500, True)
r_wwin = collection_param(rf, mpc, "WetWindow", -900, 600, True)
r_wdry = collection_param(rf, mpc, "WetDry", -900, 700, True)
# The wet tracks' picture: a texture parameter inside the function, set on each MID by
# UGroundMemorySubsystem::SetWetTexture (black, so no prints, until it is).
r_wtex = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionTextureObjectParameter, -900, 800)
r_wtex.set_editor_property("parameter_name", "WetTex")
r_wtex.set_editor_property("texture", unreal.load_asset(BLACK))
try:
    r_wtex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
except Exception as e:  # noqa: BLE001
    unreal.log_warning("[DeadIron] sampler type: %s" % e)
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
WET_IN = ["Puddles", "WetWindow", "WetDry", "WetTex", "CamPos"]
F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4
MUD_IN = ["MudOn", "MudTile", "MudColor", "MudHeight"]
r_col = custom(rf, RUT_COLOUR, ["WorldPos", "RutTex", "RutWindow", "PatchGrid", "BaseColor", "Painted"] + WET_IN + MUD_IN, F3, -400, -100, True, "Ruts: colour")
r_rgh = custom(rf, RUT_ROUGH, ["WorldPos", "RutTex", "RutWindow", "PatchGrid", "Roughness"] + WET_IN + MUD_IN, F1, -400, 150, True, "Ruts: roughness")
r_dep = custom(rf, RUT_DEPTH, ["WorldPos", "RutTex", "RutWindow", "PatchGrid"] + WET_IN + MUD_IN, F4, -400, 400, True, "Ruts: depth")
r_chn = custom(rf, RUT_CHURN_OUT, ["WorldPos", "RutTex", "RutWindow", "PatchGrid"] + WET_IN + MUD_IN, F1, -400, 650, True, "Ruts: churn")
r_wat = custom(rf, RUT_WATER_OUT, ["WorldPos", "RutTex", "RutWindow", "PatchGrid"] + WET_IN + MUD_IN, F1, -400, 780, True, "Ruts: water")
for node in (r_col, r_rgh, r_dep, r_chn, r_wat):
    for name, src in (("MudOn", in_mud_on), ("MudTile", in_mud_tile), ("MudColor", in_mud_col), ("MudHeight", in_mud_h)):
        mel.connect_material_expressions(src, "", node, name)
    mel.connect_material_expressions(r_wp, "", node, "WorldPos")
    mel.connect_material_expressions(r_cam, "", node, "CamPos")
    mel.connect_material_expressions(in_tex, "", node, "RutTex")
    mel.connect_material_expressions(r_win, "", node, "RutWindow")
    mel.connect_material_expressions(r_grid, "", node, "PatchGrid")
    for name, src in (("Puddles", r_pud), ("WetWindow", r_wwin), ("WetDry", r_wdry), ("WetTex", r_wtex)):
        mel.connect_material_expressions(src, "", node, name)
mel.connect_material_expressions(in_colour, "", r_col, "BaseColor")
mel.connect_material_expressions(in_painted, "", r_col, "Painted")
mel.connect_material_expressions(in_rough, "", r_rgh, "Roughness")
o_col = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, -100)
o_col.set_editor_property("output_name", "BaseColor")
o_col.set_editor_property("sort_priority", 0)
mel.connect_material_expressions(r_col, "", o_col, "")
o_rgh = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, 150)
o_rgh.set_editor_property("output_name", "Roughness")
o_rgh.set_editor_property("sort_priority", 1)
mel.connect_material_expressions(r_rgh, "", o_rgh, "")
# Deep mud: Depth (cm, for Nanite displacement), RutNormal (world) and Churn (0..1, where the scanned mud's normal goes).
o_dep = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, 400)
o_dep.set_editor_property("output_name", "Depth")
o_dep.set_editor_property("sort_priority", 2)
m_dep = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionComponentMask, -150, 400)
for k, v in (("r", True), ("g", False), ("b", False), ("a", False)):
    m_dep.set_editor_property(k, v)
mel.connect_material_expressions(r_dep, "", m_dep, "")
mel.connect_material_expressions(m_dep, "", o_dep, "")
o_nrm = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, 520)
o_nrm.set_editor_property("output_name", "RutNormal")
o_nrm.set_editor_property("sort_priority", 3)
m_nrm = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionComponentMask, -150, 520)
for k, v in (("r", False), ("g", True), ("b", True), ("a", True)):
    m_nrm.set_editor_property(k, v)
mel.connect_material_expressions(r_dep, "", m_nrm, "")
mel.connect_material_expressions(m_nrm, "", o_nrm, "")
o_chn = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, 650)
o_chn.set_editor_property("output_name", "Churn")
o_chn.set_editor_property("sort_priority", 4)
mel.connect_material_expressions(r_chn, "", o_chn, "")
o_wat = mel.create_material_expression_in_function(rf, unreal.MaterialExpressionFunctionOutput, 0, 780)
o_wat.set_editor_property("output_name", "Water")
o_wat.set_editor_property("sort_priority", 5)
mel.connect_material_expressions(r_wat, "", o_wat, "")
mel.update_material_function(rf)
assets.save_loaded_asset(rf)

# ---- The patch ---------------------------------------------------------------------------------

# Shared by the vertex and pixel code: the ground's height (cm) at a world point p (cm).
COMMON = """
float cell = PatchGrid.x, n = PatchGrid.y, fade = PatchGrid.z;
float2 dd = abs(p - PatchBox.xy);
float k = saturate((PatchBox.z - max(dd.x, dd.y)) / fade);
"""

WPO = COMMON.replace("p -", "WorldPos.xy -") + """
float2 p = WorldPos.xy;
// The survey at this vertex's own grid point (vertices stand on whole 12.5 cm steps).
int2 idx = int2(round(p / cell));
int2 t = int2(fmod(fmod((float2)idx, n) + n, n));
float survey = SurveyTex.Load(int3(t, 0)).r * 100.0;
// The change, blended as the dig map blends it (its points are at the texel centres).
float4 c = ChangeTex.SampleLevel(ChangeTexSampler, p / (cell * n), 0);
// Standing water (A, m: Sim/Wet/PuddleWater.h): a vertex under it rises to its surface, so the puddle is a flat
// face of this same mesh.
float level = c.a > 0.0 ? c.r + c.a : -1e4;
return float3(0, 0, survey + max(c.r, level) * 100.0 * k - WorldPos.z);
"""

NORMAL = COMMON.replace("p -", "WorldPos.xy -") + """
float2 p = WorldPos.xy;
float2 e = float2(cell, 0);
float2 uvC = p / (cell * n);
float2 uvS = (p / cell + 0.5) / n;
float inv = 1.0 / n;
float fill = saturate(Puddles.x);
// The ground's height with any water standing on it (as the vertices are lifted), so under water the
// normal is the water's own, flat, and the rut walls don't show through as lighting.
#define WET(c) ((c).r + max((c).a, 0.0))
#define H(o) ((SurveyTex.SampleLevel(SurveyTexSampler, uvS + (o) * inv, 0).r + WET(ChangeTex.SampleLevel(ChangeTexSampler, uvC + (o) * inv, 0)) * k) * 100.0)
float dx = (H(float2(1, 0)) - H(float2(-1, 0))) / (2 * cell);
float dy = (H(float2(0, 1)) - H(float2(0, -1))) / (2 * cell);
#undef H
float3 nrm = normalize(float3(-dx, -dy, 1));
// Rain on the puddles: rings spreading from random drops, 12 cm cells (about 5 cm across), only where there is water.
float4 here = ChangeTex.SampleLevel(ChangeTexSampler, uvC, 0);
float under = smoothstep(0.005, 0.015, here.a) * k;
#undef WET
if (under > 0.01 && Puddles.y > 0.01)
{
    float2 q = p / 12.0;
    float2 ci = floor(q);
    float2 tilt = 0;
    for (int a = -1; a <= 1; a++)
        for (int b = -1; b <= 1; b++)
        {
            float2 cc = ci + float2(a, b);
            float hs = frac(sin(dot(cc, float2(12.9898, 78.233))) * 43758.5453);
            if (hs > Puddles.y) continue;
            float2 mid = cc + 0.5 + 0.6 * (float2(frac(hs * 7.13), frac(hs * 3.71)) - 0.5);
            float life = frac(Puddles.z * 1.3 + hs * 5.0);
            float2 d = q - mid;
            float r = length(d);
            float ring = r - life * 0.45;
            tilt += d / (r + 1e-3) * exp(-ring * ring * 900.0) * sin(ring * 120.0) * (1.0 - life) * (1.0 - life);
        }
    nrm = normalize(nrm + float3(tilt * 0.5 * under, 0));
}
return nrm;
"""

# Whether the base ground is drawn under this pixel (ChangeTex.g; 0 under a bridge's deck). Texel (i, j)
# is the middle of the patch's quad (i, j), so the gap's edge falls exactly on the base cell's edge.
MASK = """
float n = PatchGrid.y;
int2 idx = int2(floor(WorldPos.xy / PatchGrid.x));
int2 t = int2(fmod(fmod((float2)idx, n) + n, n));
return ChangeTex.Load(int3(t, 0)).g;
"""

mat = fresh("M_GroundPatch", unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("tangent_space_normal", False)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)


def _lay_snow(m, kind, displace=None):
    """The lying snow in this material too (Tools/weather/snow_surfaces.py, Docs/Weather.md "Lying snow")."""
    import os as _os
    import sys as _sys
    here = _os.path.join(_os.path.abspath(unreal.Paths.project_dir()), "Tools", "weather")
    if here not in _sys.path:
        _sys.path.insert(0, here)
    try:
        import snow_surfaces
        snow_surfaces.add_snow(m, kind, displace)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] no snow of its own in %s: %s" % (m.get_name(), e))


def tex_param(name, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", unreal.load_asset(BLACK))
    try:
        node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] sampler type: %s" % e)
    return node


change_tex = tex_param("ChangeTex", -1200, -200)
survey_tex = tex_param("SurveyTex", -1200, 0)
box = collection_param(mat, mpc, "PatchBox", -1200, 200)
grid = collection_param(mat, mpc, "PatchGrid", -1200, 300)
wp = world_pos(mat, -1200, 400)

puddles = collection_param(mat, mpc, "Puddles", -1200, 500)
wpo = custom(mat, WPO, ["WorldPos", "ChangeTex", "SurveyTex", "PatchBox", "PatchGrid", "Puddles"], F3, -600, 300, desc="Patch height")
nrm = custom(mat, NORMAL, ["WorldPos", "ChangeTex", "SurveyTex", "PatchBox", "PatchGrid", "Puddles"], F3, -600, 0, desc="Patch normal")
for node in (wpo, nrm):
    mel.connect_material_expressions(puddles, "", node, "Puddles")
    mel.connect_material_expressions(wp, "", node, "WorldPos")
    mel.connect_material_expressions(change_tex, "", node, "ChangeTex")
    mel.connect_material_expressions(survey_tex, "", node, "SurveyTex")
    mel.connect_material_expressions(box, "", node, "PatchBox")
    mel.connect_material_expressions(grid, "", node, "PatchGrid")
mask = custom(mat, MASK, ["WorldPos", "ChangeTex", "PatchGrid"], F1, -600, -150, desc="Ground drawn")
for name, src in (("WorldPos", wp), ("ChangeTex", change_tex), ("PatchGrid", grid)):
    mel.connect_material_expressions(src, "", mask, name)
mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
mel.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)

# The ground's own look under the ruts: the map's MF_GroundSurface where it has made one (the same
# function its terrain material uses, so the patch and the base ground match at the rim), else a
# plain earth. Then the mud look over it, as on the base ground but with real rut walls (Painted 0).
SURFACE = "/Game/Map/MF_GroundSurface"
call = mel.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, -300, -500)
call.set_editor_property("material_function", rf)
painted = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, -300)
painted.set_editor_property("r", 0.0)
mel.connect_material_expressions(change_tex, "", call, "RutTex")
mel.connect_material_expressions(painted, "", call, "Painted")
if assets.does_asset_exist(SURFACE):
    surface = mel.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, -600, -500)
    surface.set_editor_property("material_function", unreal.load_asset(SURFACE))
    mel.connect_material_expressions(surface, "BaseColor", call, "BaseColor")
    mel.connect_material_expressions(surface, "Roughness", call, "Roughness")
else:
    log(SURFACE + " not made yet: the patch uses plain earth under its ruts")
    earth = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, -600)
    earth.set_editor_property("constant", unreal.LinearColor(0.20, 0.15, 0.10, 1))
    rough0 = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, -400)
    rough0.set_editor_property("r", 0.9)
    mel.connect_material_expressions(earth, "", call, "BaseColor")
    mel.connect_material_expressions(rough0, "", call, "Roughness")
mel.connect_material_property(call, "BaseColor", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(call, "Roughness", unreal.MaterialProperty.MP_ROUGHNESS)
_lay_snow(mat, 0, "wpo")

mel.recompile_material(mat)
assets.save_loaded_asset(mat)
# ---- Thrown mud --------------------------------------------------------------------------------
# The flung mud's fallback (Mud/DIFlungMud.cpp, until ue_build_mud.py has run): Dead Iron's spray colour 0x3a2f22
# (linear), wet enough to catch a little light.
clod = fresh("M_MudClod", unreal.Material, unreal.MaterialFactoryNew())
clod.set_editor_property("used_with_instanced_static_meshes", True)
mud = mel.create_material_expression(clod, unreal.MaterialExpressionConstant3Vector, -400, 0)
mud.set_editor_property("constant", unreal.LinearColor(0.042, 0.028, 0.016, 1))
mel.connect_material_property(mud, "", unreal.MaterialProperty.MP_BASE_COLOR)
clod_rough = mel.create_material_expression(clod, unreal.MaterialExpressionConstant, -400, 150)
clod_rough.set_editor_property("r", 0.5)
mel.connect_material_property(clod_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(clod)
assets.save_loaded_asset(clod)

log("ground materials built in " + DIR)
