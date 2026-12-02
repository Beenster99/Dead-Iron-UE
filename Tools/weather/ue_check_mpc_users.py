"""Editor Python: every material and material function under the game's folders whose collection
parameter nodes don't resolve (Docs/Weather.md). Such a node compiles in the editor session that made it
but comes back as "CollectionParameter has invalid parameter None" at the cook, and the material is
drawn as the default one in the game (0.9.0: M_EstateWater, M_GroundPatch, M_FloorPaint).

    UnrealEditor-Cmd <repo>\\DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\weather\\ue_check_mpc_users.py"

Run it after all the builders. Logs each bad node and "[DeadIron] mpc check PASS" or "FAILED"."""
import unreal

FOLDERS = ("/Game/Map", "/Game/Ground", "/Game/Shed", "/Game/Weather", "/Game/Env", "/Game/Vehicles", "/Game/Workshop")
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def nodes_of(asset):
    if isinstance(asset, unreal.MaterialFunction):
        try:
            return list(mel.get_material_function_expressions(asset))
        except Exception:  # noqa: BLE001
            return []
    for get in (lambda: mel.get_material_expressions(asset),
                lambda: asset.get_editor_only_data().get_editor_property("expression_collection").get_editor_property("expressions"),
                lambda: asset.get_editor_property("expressions")):
        try:
            got = get()
            if got is not None:
                return list(got)
        except Exception:  # noqa: BLE001
            pass
    return None


def names_of(mpc, cache):
    key = mpc.get_path_name()
    if key not in cache:
        cache[key] = set(str(p.get_editor_property("parameter_name")) for p in (mpc.get_editor_property("scalar_parameters") or [])) | \
            set(str(p.get_editor_property("parameter_name")) for p in (mpc.get_editor_property("vector_parameters") or []))
    return cache[key]


def check():
    bad, looked, unlisted, cache = [], 0, [], {}
    for folder in FOLDERS:
        if not eal.does_directory_exist(folder):
            continue
        for path in eal.list_assets(folder, recursive=True, include_folder=False):
            data = eal.find_asset_data(path)
            cls = str(data.asset_class_path.asset_name) if hasattr(data, "asset_class_path") else str(data.asset_class)
            if cls not in ("Material", "MaterialFunction"):
                continue
            asset = eal.load_asset(path)
            nodes = nodes_of(asset)
            if nodes is None:
                unlisted.append(asset.get_name())
                continue
            looked += 1
            for n in nodes:
                if not isinstance(n, unreal.MaterialExpressionCollectionParameter):
                    continue
                mpc = n.get_editor_property("collection")
                name = str(n.get_editor_property("parameter_name"))
                if mpc is None or name == "None" or name not in names_of(mpc, cache):
                    bad.append("%s: %s.%s" % (asset.get_name(), mpc.get_name() if mpc else "no collection", name))
    for b in bad:
        unreal.log_error("[DeadIron] mpc check: unresolved collection parameter in %s" % b)
    unreal.log("[DeadIron] mpc check: %d materials and functions looked at%s" % (
        looked, ("; couldn't list the nodes of " + ", ".join(unlisted)) if unlisted else ""))
    unreal.log("[DeadIron] mpc check %s" % ("PASS" if not bad else "FAILED (%d nodes)" % len(bad)))


check()
