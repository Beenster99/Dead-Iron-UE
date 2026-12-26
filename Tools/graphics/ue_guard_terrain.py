"""Apply zero-weight guards to existing Estate materials via UE PythonScript commandlet."""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.project_dir(), "Tools", "map"))
from terrain_hex import guarded_hex

mel = unreal.MaterialEditingLibrary


def guard(material):
    def inputs(node):
        return list(mel.get_inputs_for_material_expression(material, node))

    def hex_nodes(node):
        if not node:
            return
        if isinstance(node, unreal.MaterialExpressionCustom) and node.get_editor_property("description").startswith("Hex-tiled "):
            yield node
            return
        for child in inputs(node):
            yield from hex_nodes(child)

    count = 0
    seen = set()
    for blend in mel.get_material_expressions(material):
        if not isinstance(blend, unreal.MaterialExpressionCustom):
            continue
        if blend.get_editor_property("description") not in ("Layers: colour", "Layers: normal"):
            continue
        pins = inputs(blend)
        if len(pins) != 11:
            raise RuntimeError("Unexpected layer layout")
        for k, layer in enumerate(pins[3:]):
            for node in hex_nodes(layer):
                if node in seen:
                    raise RuntimeError("Shared hex sample")
                seen.add(node)
                code = node.get_editor_property("code")
                code, bindings = guarded_hex(code, k)
                old = inputs(node)
                links = [(name, pins[i]) for name, i in bindings]
                args = list(node.get_editor_property("inputs"))
                for name, _ in links:
                    arg = unreal.CustomInput()
                    arg.set_editor_property("input_name", name)
                    args.append(arg)
                node.set_editor_property("inputs", args)
                node.set_editor_property("code", code)
                for name, source in links:
                    if not mel.connect_material_expressions(source, "", node, name):
                        raise RuntimeError(name)
                if inputs(node) != old + [s for _, s in links]:
                    raise RuntimeError("Broken input")
                count += 1
    unreal.log("Terrain guards %s %d" % (material.get_name(), count))
    if count < 2:
        raise RuntimeError("No hex layers")
    mel.recompile_material(material)


materials = [unreal.load_asset("/Game/Map/" + name) for name in ("M_EstateGround", "M_EstateFieldFar")]
for m in materials:
    guard(m)
for m in materials:
    if not unreal.EditorAssetLibrary.save_loaded_asset(m, False):
        raise RuntimeError(m.get_name())
unreal.log("Terrain guards saved")
