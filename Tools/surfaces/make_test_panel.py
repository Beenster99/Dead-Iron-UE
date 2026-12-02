"""The surface library's test panel for Unreal (Docs/Surfaces.md): the previews' door skin
(Tools/surfaces/panel.py: 100 x 60 cm, flanges folded back, a swage line, a dent) as a mesh, with the UVs a
rebuilt part carries (UV0 in metres, UV1 0..1 for its own maps) and its baked wear map, so the capture run
can stand the very panel of the Blender previews in the game's light.

    pip install bpy==5.3.0
    python3 Tools/surfaces/make_test_panel.py        writes Data/Surfaces/TestPanel/test_panel.glb, _wear.png
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import panel  # noqa: E402

OUT = os.path.join(HERE, "..", "..", "Data", "Surfaces", "TestPanel")
WEAR_PPCM = 4


def main():
    import bpy
    import blender_preview as bp
    os.makedirs(OUT, exist_ok=True)
    X, Y, edge, cavity, low, dent, _ = panel.layout(WEAR_PPCM)
    wear = np.stack([edge, cavity, low, dent], -1)
    Image.fromarray(np.round(np.clip(wear, 0, 1) * 255).astype(np.uint8), "RGBA").save(
        os.path.join(OUT, "test_panel_wear.png"))
    bp.clear()
    bp.VPCM = 2
    PP = 4
    h = np.zeros((int((panel.H + 2 * panel.F) * PP), int((panel.W + 2 * panel.F) * PP)))
    bp.PPCM = PP
    ob = bp.panel_mesh("SurfaceTestPanel", h, np.ones_like(h))
    me = ob.data
    uv1 = me.uv_layers["UVMap"]
    n = len(me.loops)
    a = np.zeros(n * 2, np.float32)
    uv1.data.foreach_get("uv", a)
    a = a.reshape(-1, 2)
    metres = np.stack([a[:, 0] * (panel.W + 2 * panel.F) / 100.0, (1.0 - a[:, 1]) * (panel.H + 2 * panel.F) / 100.0], -1)
    uv0 = me.uv_layers.new(name="Metres")
    uv0.data.foreach_set("uv", metres.astype(np.float32).reshape(-1))
    # glTF writes the layers in order: make the metres UV0 and the 0..1 UV1.
    uv1.name = "Wear"
    me.uv_layers.active = uv0
    me.uv_layers.active_index = 1
    tmp = me.uv_layers.new(name="WearCopy")
    tmp.data.foreach_set("uv", a.reshape(-1))
    me.uv_layers.remove(me.uv_layers["Wear"])
    mat = bpy.data.materials.new("Surface")
    me.materials.append(mat)
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.modifier_apply(modifier="thickness")
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "test_panel.glb"), use_selection=True,
                              export_apply=True, export_materials="PLACEHOLDER")
    print("make_test_panel: wrote %s" % OUT)


if __name__ == "__main__":
    main()
