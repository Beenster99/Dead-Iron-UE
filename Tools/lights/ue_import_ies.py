"""Dead Iron UE's lamp photometry in Unreal (Docs/Lighting.md 'Lamps'): imports every IES file in
Data/Lights/IES (Tools/lights/make_ies.py writes them from Data/Lights/photometry.json) as a light profile,
/Game/Lights/IES/IES_<id> (UTextureLightProfile), through Unreal's own IES importer. Run in the editor on the
PC (Tools/release/builders.json 'light_profiles', before the shed, whose lamps wear them):

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/lights/ue_import_ies.py"

It checks each profile loads as a TextureLightProfile and logs the brightness Unreal read from it (its
candela), then ends "[DeadIron] light profiles PASS: N" or "[DeadIron] light profiles FAILED: why".
Config/DefaultGame.ini cooks /Game/Lights (the game loads them by path: Lights/DILightProfiles.cpp).
"""
import json
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
DATA = os.path.join(ROOT, "Data", "Lights")
SRC = os.path.join(DATA, "IES")
DEST = "/Game/Lights/IES"

eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[DeadIron] light profiles: " + msg)


def main():
    with open(os.path.join(DATA, "photometry.json")) as f:
        fixtures = json.load(f)["fixtures"]
    bad = []
    tasks = []
    for fid in sorted(fixtures):
        path = os.path.join(SRC, fid + ".ies")
        if not os.path.exists(path):
            bad.append("%s.ies missing (run python3 Tools/lights/make_ies.py)" % fid)
            continue
        t = unreal.AssetImportTask()
        t.filename = path
        t.destination_path = DEST
        t.destination_name = "IES_" + fid
        t.replace_existing = True
        t.automated = True
        t.save = True
        tasks.append((fid, t))
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    done = 0
    for fid, _ in tasks:
        asset = DEST + "/IES_" + fid
        obj = unreal.load_asset(asset) if eal.does_asset_exist(asset) else None
        if not isinstance(obj, unreal.TextureLightProfile):
            bad.append("%s did not import as a light profile (%s)" % (fid, type(obj).__name__ if obj else "nothing"))
            continue
        try:
            bright = obj.get_editor_property("brightness")
            mult = obj.get_editor_property("texture_multiplier")
        except Exception:
            bright, mult = -1.0, -1.0
        log("IES_%s: brightness %.1f, texture multiplier %.3f" % (fid, bright, mult))
        eal.save_loaded_asset(obj)
        done += 1
    if bad:
        unreal.log_error("[DeadIron] light profiles FAILED: " + "; ".join(bad))
    else:
        unreal.log("[DeadIron] light profiles PASS: %d" % done)


if __name__ == "__main__":
    main()
