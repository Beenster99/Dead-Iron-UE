"""Dead Iron UE's light glare in Unreal (Docs/Lighting.md 'Glare and lens flare'): imports the convolution bloom
kernel and the lens flare ghost that Tools/lights/make_glare.py draws (Data/Lights/Glare/*.exr) as linear
half-float textures, /Game/Lights/Glare/T_DIGlareKernel and T_DIFlareGhost, no mips, never streamed (the bloom
reads the whole kernel at once). Run in the editor on the PC (Tools/release/builders.json 'glare'):

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/lights/ue_import_glare.py"

Ends "[DeadIron] glare PASS: 2" or "[DeadIron] glare FAILED: why". The game loads them by path
(Lights/DIGlare.cpp, from Data/Lights/glare.json 'ue' and 'flare'); Config/DefaultGame.ini cooks /Game/Lights.
"""
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SRC = os.path.join(ROOT, "Data", "Lights", "Glare")
DEST = "/Game/Lights/Glare"
TEXTURES = {"glare_kernel.exr": "T_DIGlareKernel", "flare_ghost.exr": "T_DIFlareGhost"}

eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[DeadIron] glare: " + msg)


def main():
    bad = []
    tasks = []
    for src, name in sorted(TEXTURES.items()):
        path = os.path.join(SRC, src)
        if not os.path.exists(path):
            bad.append("%s missing (run python3 Tools/lights/make_glare.py)" % src)
            continue
        t = unreal.AssetImportTask()
        t.filename = path
        t.destination_path = DEST
        t.destination_name = name
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append((name, t))
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    done = 0
    for name, _ in tasks:
        asset = DEST + "/" + name
        tex = unreal.load_asset(asset) if eal.does_asset_exist(asset) else None
        if not isinstance(tex, unreal.Texture2D):
            bad.append("%s did not import as a 2D texture (%s)" % (name, type(tex).__name__ if tex else "nothing"))
            continue
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_HDR)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("never_stream", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
        eal.save_loaded_asset(tex)
        w, h = tex.blueprint_get_size_x(), tex.blueprint_get_size_y()
        log("%s: %d x %d, linear HDR, no mips" % (name, w, h))
        done += 1
    if bad:
        unreal.log_error("[DeadIron] glare FAILED: " + "; ".join(bad))
    else:
        unreal.log("[DeadIron] glare PASS: %d" % done)


main()
