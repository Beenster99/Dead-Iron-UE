"""The fault-finding board's own model, made in Blender from a script (Docs/Diagnosis.md "The fault-finding
board"): the whiteboard that hangs on the shed's west wall. (Its clipboard, hung on the hook at its side and
taken out to a truck in the field, is a kit item: Tools/tools/blender_hand_tools.py "clipboard".)

    python3.11 -m venv .bpy && .bpy/bin/pip install bpy        (once: Blender as a Python module)
    .bpy/bin/python Tools/diagnosis/blender_board.py   (or: blender -b --python Tools/diagnosis/blender_board.py)

Writes Data/Diagnosis/Models/fault_board.glb (committed), shed props in
torque-shed-ue's prop frame (metres, y up, front +z; a wall prop's origin at the middle of its bottom
edge, its back on the wall at z 0), so Tools/shed/make_layout.py places them and Tools/shed/ue_shed.py
imports them as /Game/Shed/Props/<id>/SM_<id>. Every material slot is named by a key of
Data/Env/TorqueShed/Props/materials.json, so the shed's scanned surfaces dress them (no flat colours,
no engine shapes). No two faces share a plane (no z-fighting): every piece in front of another stands
at least 1.5 mm proud of it. Blender's frame here: x right, z up, -y out of the wall (glTF's +z front).
"""
import math
import os
import sys

import bpy
import bmesh  # (after bpy)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Diagnosis", "Models")


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    return m


def block(name, material, x0, x1, z0, z1, out0, out1, bevel=0.0, seg=2):
    """A box from x0..x1 across, z0..z1 up, out0..out1 out of the wall (metres; out is -y in Blender)."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = x0 if v.co.x < 0 else x1
        v.co.z = z0 if v.co.z < 0 else z1
        v.co.y = -(out0 if v.co.y > 0 else out1)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, affect="EDGES", profile=0.5)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat(material))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def cylinder(name, material, x, z, out0, out1, r, verts=16, axis="out"):
    """A round rod: along the out axis (a pin, a knob) or across (axis "x": a pen in the tray)."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=verts, radius1=r, radius2=r, depth=1.0)
    for v in bm.verts:
        h = v.co.z + 0.5   # 0..1 along the rod
        if axis == "out":
            v.co.x, v.co.z, v.co.y = x + v.co.x, z + v.co.y, -(out0 + (out1 - out0) * h)
        else:   # along x from out0 to out1 (here: x0..x1), at height z, depth x (re-used as "out")
            px, py = v.co.x, v.co.y
            v.co.x, v.co.z, v.co.y = out0 + (out1 - out0) * h, z + py, -(x + px)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat(material))
    for p in me.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(name):
    os.makedirs(OUT, exist_ok=True)
    for ob in bpy.context.scene.objects:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = bpy.context.scene.objects[0]
    bpy.ops.object.join()
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_materials="EXPORT")
    print("wrote", os.path.relpath(path, ROOT))


def fault_board():
    """A 1.5 x 1.0 m enamelled whiteboard in a brushed aluminium frame with grey plastic corner caps, a
    pen tray along its foot holding three marker pens (black, red, blue) and a felt eraser, a painted
    header strip across the top where the game writes FAULT FINDING and the bay picker, two fixing
    brackets, and a steel hook on the wall at its right where the clipboard hangs."""
    clear()
    W, H, D = 1.50, 1.00, 0.022       # the board: wide, tall, deep (off the wall)
    F = 0.025                         # the frame's face width
    foot = 0.016                      # the board's bottom above the origin (the tray hangs below it)
    # Two wall brackets behind it (steel, so it stands 6 mm off the wall).
    for x in (-0.55, 0.55):
        block("bracket", "steel_dark", x - 0.03, x + 0.03, foot + 0.3, foot + 0.7, 0.0, 0.006)
    # The board's backing and its white enamel face (inside the frame).
    block("backing", "plywood", -W / 2 + 0.004, W / 2 - 0.004, foot + 0.004, foot + H - 0.004, 0.0072, D - 0.004)
    block("face", "whiteboard", -W / 2 + F - 0.002, W / 2 - F + 0.002, foot + F - 0.002, foot + H - 0.16, D - 0.004, D)
    # The header strip: painted steel across the top, under the frame's top rail.
    block("header", "paint_navy", -W / 2 + F - 0.002, W / 2 - F + 0.002, foot + H - 0.158, foot + H - F + 0.002, D - 0.004, D + 0.0015)
    # The frame: four aluminium rails, bevelled, standing proud of the face.
    block("rail top", "aluminium", -W / 2, W / 2, foot + H - F, foot + H, 0.006, D + 0.006, bevel=0.003)
    block("rail bottom", "aluminium", -W / 2, W / 2, foot, foot + F, 0.006, D + 0.006, bevel=0.003)
    block("rail left", "aluminium", -W / 2, -W / 2 + F, foot + F + 0.0005, foot + H - F - 0.0005, 0.0065, D + 0.0055, bevel=0.003)
    block("rail right", "aluminium", W / 2 - F, W / 2, foot + F + 0.0005, foot + H - F - 0.0005, 0.0065, D + 0.0055, bevel=0.003)
    # Corner caps, grey plastic, just bigger than the rails' ends.
    for x in (-W / 2 - 0.003, W / 2 - 0.037):
        for z in (foot - 0.003, foot + H - 0.037):
            block("corner", "plastic_grey", x, x + 0.04, z, z + 0.04, 0.005, D + 0.0085, bevel=0.006, seg=3)
    # The pen tray along the foot: an aluminium channel below the bottom rail.
    tz = foot - 0.002
    block("tray floor", "aluminium", -0.45, 0.45, tz - 0.012, tz - 0.006, 0.0068, D + 0.07, bevel=0.002)
    block("tray lip", "aluminium", -0.45, 0.45, tz - 0.006, tz + 0.02, D + 0.062, D + 0.07, bevel=0.002)
    for x in (-0.455, 0.447):
        block("tray end", "plastic_grey", x, x + 0.008, tz - 0.013, tz + 0.025, 0.0078, D + 0.072)
    # Three marker pens lying in the tray (barrel and cap), and the eraser.
    for i, (body, cap) in enumerate((("plastic_white", "plastic_black"), ("plastic_white", "plastic_red"), ("plastic_white", "cloth_blue"))):
        x0 = -0.38 + 0.13 * i
        cylinder("pen", body, D + 0.025 + 0.012 * (i % 2), tz + 0.004, x0, x0 + 0.10, 0.009, axis="x")
        cylinder("cap", cap, D + 0.025 + 0.012 * (i % 2), tz + 0.004, x0 + 0.10, x0 + 0.135, 0.0105, axis="x")
    block("eraser back", "plastic_black", 0.12, 0.27, tz - 0.004, tz + 0.04, D + 0.02, D + 0.055, bevel=0.004)
    block("eraser felt", "foam_black", 0.122, 0.268, tz - 0.0057, tz + 0.006, D + 0.0205, D + 0.0545)
    # The clipboard's hook, on the wall beside the board's right edge (so the clipboard hangs clear of the
    # frame): a steel plate screwed to the wall and a bent hook. Diagnosis/DIClipboard hangs the clipboard by
    # its carry handle on the arm, between the plate and the tip (HookX, HookZ, HookOut there).
    hx = W / 2 + 0.105
    block("hook plate", "steel", hx, hx + 0.05, foot + 0.55, foot + 0.65, 0.0, 0.008, bevel=0.002)
    cylinder("hook arm", "steel", hx + 0.025, foot + 0.62, 0.008, 0.06, 0.005)
    cylinder("hook tip", "steel", hx + 0.025, foot + 0.632, 0.054, 0.062, 0.0065)
    for z in (foot + 0.57, foot + 0.63):
        cylinder("screw", "chrome", hx + 0.012, z, 0.007, 0.0095, 0.004, verts=10)
    export("fault_board")


if __name__ == "__main__":
    fault_board()
