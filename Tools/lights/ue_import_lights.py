"""Dead Iron UE's work lights in Unreal (Docs/Lights.md): imports every light in Data/Lights/models.json (made
by Tools/lights/blender_work_lights.py) to /Game/Lights. Run in the editor on the PC, after the hand tools'
import (it shares their material, /Game/Tools/M_DITool, and their glTF axis probe):

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/lights/ue_import_lights.py"

Per light <Id> (Tripod, Under) it makes (and for a mast light SM_<Id>Mast, what goes up and down, with no
collision, and SM_<Id>Packed, the whole light folded up, with a box):
  * SM_<Id>Body: the part that stands on the floor, MI_<Id>Body (its baked maps), LODs 1 and 2, convex
    hulls for collision (what a push sweeps), and a "Pivot" socket where the head turns: its X along the
    beam at tilt 0, its Z up (Lights/DIWorkLight.cpp builds the light on it);
  * SM_<Id>Head: the part that tilts, MI_<Id>Head, LODs, a box to be looked at, and a "Beam" socket
    where the lamp shines from, its X along the beam;
  * SM_<Id>Lens: the glowing faces, wearing /Game/Lights/M_DIWorkLens (Glow and Colour parameters: the
    game sets them when the light is switched on).
The body also has a "LeadOut" socket where the light's lead leaves it (models.json lead_m). The head and lens
meshes keep their origin on the pivot, so the game turns them about it. It also makes /Game/Lights/M_DILead,
the plain orange rubber of each light's lead, /Game/Lights/M_DIWorkBeam, the beam seen in the air (the game puts it
on the engine's cone: Colour and Strength parameters), and the fittings (models.json "fittings"):
  * SM_DIPlug: the 3-pin (13 A) plug on every lead, its origin on the pin face, X along the pins, and a
    "Cord" socket where the lead goes in (the game draws the lead to it); no collision (it is looked at by a
    query box the game gives it);
  * SM_DIWallSocket: the double switched socket on the shed's walls, origin at its back, X out of its face,
    "Outlet0" and "Outlet1" sockets on its two outlets (where a plug goes), and a box to be looked at.

It checks every slot wears its own material and ends "[DeadIron] lights PASS: N lights" or
"[DeadIron] lights FAILED: why". Config/DefaultGame.ini cooks /Game/Lights (the game loads by path).
"""
import json
import os
import struct
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import ue_import_tools as T  # noqa: E402  (the hand tools' importer: same pipeline)

T.struct = struct   # (its glb reader needs struct; older copies of it didn't import it)

ROOT = T.ROOT
DATA = os.path.join(ROOT, "Data", "Lights")
DEST = "/Game/Lights"
TEMP = DEST + "/_Import"
LENS = DEST + "/M_DIWorkLens"
LEAD = DEST + "/M_DILead"
BEAM = DEST + "/M_DIWorkBeam"
HULLS = {"tripod": 8, "under": 4}

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
sme = T.sme


def log(msg):
    unreal.log("[DeadIron] lights: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] lights: " + msg)


def cap(s):
    return s[:1].upper() + s[1:]


def screen_scale(m, x, y):
    """An expression that, multiplied into emissive, makes it read the same on screen whatever the eye's
    adaptation (1 = the screen's white): EyeAdaptationInverse, else 1 / EyeAdaptation."""
    if hasattr(unreal, "MaterialExpressionEyeAdaptationInverse"):
        return T.expr(m, unreal.MaterialExpressionEyeAdaptationInverse, x, y)
    eye = T.expr(m, unreal.MaterialExpressionEyeAdaptation, x - 200, y)
    one = T.expr(m, unreal.MaterialExpressionConstant, x - 200, y + 100, r=1.0)
    div = T.expr(m, unreal.MaterialExpressionDivide, x, y)
    T.link(one, "", div, "A")
    T.link(eye, "", div, "B")
    return div


def lens_master():
    """M_DIWorkLens: a pale LED panel (seen through the glass) that glows Colour x Glow when on, Glow in times the
    screen's white whatever the exposure (0.6.0's plain emissive 24 was black against the shed's exposure)."""
    if eal.does_asset_exist(LENS):
        m = unreal.load_asset(LENS)
        mel.delete_all_material_expressions(m)
    else:
        m = T.asset_tools.create_asset("M_DIWorkLens", DEST, unreal.Material, unreal.MaterialFactoryNew())
    base = T.expr(m, unreal.MaterialExpressionConstant3Vector, -500, -200, constant=unreal.LinearColor(0.92, 0.93, 0.95, 1.0))  # a white LED panel (build 26: beige)
    rough = T.expr(m, unreal.MaterialExpressionConstant, -500, 0, r=0.22)
    col = T.expr(m, unreal.MaterialExpressionVectorParameter, -900, 200, parameter_name="Colour", default_value=unreal.LinearColor(1.0, 0.95, 0.88, 1.0))
    glow = T.expr(m, unreal.MaterialExpressionScalarParameter, -900, 400, parameter_name="Glow", default_value=0.0)
    mul = T.expr(m, unreal.MaterialExpressionMultiply, -600, 300)
    T.link(col, "", mul, "A")
    T.link(glow, "", mul, "B")
    scr = screen_scale(m, -600, 500)
    out = T.expr(m, unreal.MaterialExpressionMultiply, -350, 350)
    T.link(mul, "", out, "A")
    T.link(scr, "", out, "B")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def beam_master():
    """M_DIWorkBeam: the beam seen in the air, on the engine's cone (apex +z at the lamp, base -z): unlit, additive,
    two-sided; Colour x Strength (times the screen's white) at the lamp, fading along the cone to nothing at its
    end and softly towards its edges (the side faces turned from the eye)."""
    if eal.does_asset_exist(BEAM):
        m = unreal.load_asset(BEAM)
        mel.delete_all_material_expressions(m)
    else:
        m = T.asset_tools.create_asset("M_DIWorkBeam", DEST, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    col = T.expr(m, unreal.MaterialExpressionVectorParameter, -1100, -200, parameter_name="Colour", default_value=unreal.LinearColor(1.0, 0.95, 0.88, 1.0))
    stren = T.expr(m, unreal.MaterialExpressionScalarParameter, -1100, 0, parameter_name="Strength", default_value=0.0)
    # Along: 1 at the apex (local z 50), 0 at the base (z -50), squared.
    pos = T.expr(m, unreal.MaterialExpressionLocalPosition, -1300, 200)
    zz = T.expr(m, unreal.MaterialExpressionComponentMask, -1100, 200, r=False, g=False, b=True, a=False)
    T.link(pos, "", zz, "")
    add = T.expr(m, unreal.MaterialExpressionAdd, -950, 200, const_b=50.0)
    T.link(zz, "", add, "A")
    div = T.expr(m, unreal.MaterialExpressionDivide, -800, 200, const_b=100.0)
    T.link(add, "", div, "A")
    sat = T.expr(m, unreal.MaterialExpressionSaturate, -650, 200)
    T.link(div, "", sat, "")
    along = T.expr(m, unreal.MaterialExpressionMultiply, -500, 200)
    T.link(sat, "", along, "A")
    T.link(sat, "", along, "B")
    # Edges: the faces seen side-on fade out (1 - Fresnel).
    # Squared, from a gentler Fresnel: a wide soft fall-off with no line where the cone ends (the person, 0.11.0:
    # "a diffused arc rather than a clear line to the edge of the light").
    fres = T.expr(m, unreal.MaterialExpressionFresnel, -800, 400, exponent=0.9)
    edge1 = T.expr(m, unreal.MaterialExpressionOneMinus, -650, 400)
    T.link(fres, "", edge1, "")
    edge = T.expr(m, unreal.MaterialExpressionMultiply, -500, 400)
    T.link(edge1, "", edge, "A")
    T.link(edge1, "", edge, "B")
    a = T.expr(m, unreal.MaterialExpressionMultiply, -800, -100)
    T.link(col, "", a, "A")
    T.link(stren, "", a, "B")
    b = T.expr(m, unreal.MaterialExpressionMultiply, -350, 0)
    T.link(a, "", b, "A")
    T.link(along, "", b, "B")
    c = T.expr(m, unreal.MaterialExpressionMultiply, -200, 100)
    T.link(b, "", c, "A")
    T.link(edge, "", c, "B")
    scr = screen_scale(m, -350, 300)
    out = T.expr(m, unreal.MaterialExpressionMultiply, -50, 150)
    T.link(c, "", out, "A")
    T.link(scr, "", out, "B")
    mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def lead_master():
    """M_DILead: the lights' extension leads (Lights/DIWorkLight's cable to the generator): a dull,
    slightly worn orange rubber, as a site lead's (no texture, so no checkerboard on a thin cable)."""
    if eal.does_asset_exist(LEAD):
        m = unreal.load_asset(LEAD)
        mel.delete_all_material_expressions(m)
    else:
        m = T.asset_tools.create_asset("M_DILead", DEST, unreal.Material, unreal.MaterialFactoryNew())
    base = T.expr(m, unreal.MaterialExpressionConstant3Vector, -500, -200, constant=unreal.LinearColor(0.42, 0.12, 0.02, 1.0))
    rough = T.expr(m, unreal.MaterialExpressionConstant, -500, 0, r=0.62)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # (The leads are Chaos ropes drawn as spline meshes, Physics/DIRope: without this usage the engine's default
    # material is drawn instead.)
    m.set_editor_property("used_with_spline_meshes", True)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def add_lods(mesh, piece_rec, name):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = T.import_mesh(os.path.join(DATA, piece_rec[key]), TEMP, "%s_LOD%d" % (name, i))
        got = sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            warn("%s: LOD%d not set (%s)" % (name, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        sme.set_lod_screen_sizes(mesh, [1.0, 0.3, 0.1])
    except Exception as e:  # noqa: BLE001
        warn("%s: LOD screen sizes left automatic (%s)" % (name, e))


def socket(mesh, name, at_m, frame):
    """A socket at a Blender point (m), its X along Blender +x (the beam at tilt 0) and Z along +z."""
    old = mesh.find_socket(name)
    if old:
        mesh.remove_socket(old)
    s = unreal.StaticMeshSocket(mesh)
    s.set_editor_property("socket_name", name)
    s.set_editor_property("relative_location", T.to_ue(frame, [100.0 * v for v in at_m]))
    s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(T.to_ue(frame, (1.0, 0.0, 0.0)), T.to_ue(frame, (0.0, 0.0, 1.0))))
    mesh.add_socket(s)


def collide(mesh, how, hulls=0):
    try:
        sme.remove_collisions(mesh)
    except Exception:
        pass
    try:
        if how == "hulls":
            sme.set_convex_decomposition_collisions(mesh, hulls, 16, 100000)
        else:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    except Exception as e:  # noqa: BLE001
        warn("%s: %s collision failed (%s); a box instead" % (mesh.get_name(), how, e))
        sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    return sme.get_simple_collision_count(mesh)


def main(argv):
    index = json.load(open(os.path.join(DATA, "models.json")))["lights"]
    ids = [a for a in argv if a in index] or list(index)
    frame = T.measure_frame()
    T.master()   # /Game/Tools/M_DITool, the baked maps' parent (made in /Game/Tools)
    parent = unreal.load_asset(T.MASTER)
    lens_mat = lens_master()
    if not lead_master():
        raise RuntimeError("M_DILead not made")
    if not beam_master():
        raise RuntimeError("M_DIWorkBeam not made")
    # The baked textures and instances go in /Game/Lights (the tools' importer writes where DEST says).
    T.DEST, T.TEX = DEST, DEST + "/Textures"
    done = []
    for lid in ids:
        rec = index[lid]
        pivot = rec["pivot_m"]
        for piece in ("body", "head", "mast", "packed"):
            pr = rec["pieces"].get(piece)
            if not pr:
                continue
            name = "SM_%s%s" % (cap(lid), cap(piece))
            mesh = T.import_mesh(os.path.join(DATA, pr["lod0"]), DEST, name)
            T.no_nanite(mesh)
            add_lods(mesh, pr, name)
            if piece == "body":
                n = collide(mesh, "hulls", HULLS.get(lid, 6))
                socket(mesh, "Pivot", pivot, frame)
                if "lead_m" not in rec:
                    raise RuntimeError("%s has no lead_m in models.json (re-run blender_work_lights.py)" % lid)
                socket(mesh, "LeadOut", rec["lead_m"], frame)
            elif piece == "head":
                n = collide(mesh, "box")
                socket(mesh, "Beam", rec["beam_m"], frame)
            elif piece == "packed":
                n = collide(mesh, "box")
            else:
                n = 0
                try:
                    sme.remove_collisions(mesh)
                except Exception:
                    pass
            # Its own maps: the generator names its images light<Id><Piece>_colour etc.
            mi, colour = T.tool_material(pr["images"], os.path.join(DATA, pr["lod0"]), parent)
            T.wear(mesh, pr["images"], mi, colour)
            eal.save_loaded_asset(mesh)
            log("%s: %d LODs, %d collision shapes" % (name, sme.get_lod_count(mesh), n))
        lens = T.import_mesh(os.path.join(DATA, rec["pieces"]["lens"]["lod0"]), DEST, "SM_%sLens" % cap(lid))
        T.no_nanite(lens)
        try:
            sme.remove_collisions(lens)
        except Exception:
            pass
        for i in range(len(lens.get_editor_property("static_materials"))):
            lens.set_material(i, lens_mat)
        bad = [i for i, s in enumerate(lens.get_editor_property("static_materials")) if s.get_editor_property("material_interface") != lens_mat]
        if bad:
            raise RuntimeError("%s lens: slots %s don't wear M_DIWorkLens" % (lid, bad))
        eal.save_loaded_asset(lens)
        done.append(lid)
    fittings = json.load(open(os.path.join(DATA, "models.json"))).get("fittings", {})
    made = []
    for fid, name in (("plug", "SM_DIPlug"), ("wall_socket", "SM_DIWallSocket")):
        rec = fittings.get(fid)
        if not rec:
            raise RuntimeError("models.json has no '%s' fitting (re-run blender_work_lights.py)" % fid)
        mesh = T.import_mesh(os.path.join(DATA, rec["lod0"]), DEST, name)
        T.no_nanite(mesh)
        if fid == "plug":
            try:
                sme.remove_collisions(mesh)
            except Exception:
                pass
            socket(mesh, "Cord", rec["cord_m"], frame)
        else:
            collide(mesh, "box")
            for i, at in enumerate(rec["outlets_m"]):
                socket(mesh, "Outlet%d" % i, at, frame)
        mi, colour = T.tool_material(rec["images"], os.path.join(DATA, rec["lod0"]), parent)
        T.wear(mesh, rec["images"], mi, colour)
        eal.save_loaded_asset(mesh)
        made.append(name)
        # (UE 5.8: StaticMesh.sockets is protected; count the ones made above by name.)
        names = ["Cord"] if fid == "plug" else ["Outlet%d" % i for i in range(len(rec["outlets_m"]))]
        log("%s: %d sockets" % (name, sum(1 for n in names if mesh.find_socket(n))))
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    if eal.does_directory_exist(T.TEMP):
        eal.delete_directory(T.TEMP)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    missing = [i for i in ids if i not in done] + [n for n in ("SM_DIPlug", "SM_DIWallSocket") if n not in made]
    if missing:
        unreal.log_error("[DeadIron] lights FAILED: not imported: %s" % ", ".join(missing))
    else:
        unreal.log("[DeadIron] lights PASS: %d lights (%s), plug and wall socket" % (len(done), ", ".join(done)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] lights FAILED: %s" % e)
        raise
