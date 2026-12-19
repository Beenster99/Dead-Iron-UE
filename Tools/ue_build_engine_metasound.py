"""The engine's MetaSound sources (engine plan, 14 Dec 2026; the engine voice, 15 Dec 2026; Docs/EngineSound.md), built in
the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_engine_metasound.py" -unattended
Needs the game module compiled (its nodes are C++: Source/DeadIron/Fix/DIGranularNode.cpp, DIEngineVoiceNode.cpp).

Safe to run again (the old assets are replaced, also when something holds them: see build()). Nothing it makes is tracked in Git; this script is its source.

  /Game/Fix/Sounds/MS_DIEngineVoice (15 Dec 2026, after the 0.17.0 playtest)
        a looping mono MetaSound source: graph inputs Kind (string), Source, Seed (int32), Rpm, Throttle, Load, CrankRpm,
        Coolant, Rough (float), Cranking, Running (bool) wired into one "DI Engine Voice" node (DeadIron.DI Engine
        Voice.Audio), its Out into the source's output. Fix/DIEngineAudio plays it for every kind in
        Data/Sounds/Engines/voice/voice.json and feeds it the engine model's numbers every frame. Its level is the audio
        component's volume (no Gain input), as every other engine voice's.

  /Game/Fix/Sounds/MS_DIGranularEngine
        a looping mono MetaSound source: graph inputs Bank (string), Rpm (float), Load (float), Seed (int32) wired
        into one "DI Granular Engine" node (DeadIron.DI Granular Engine.Audio), its Out into the source's output.
        Fix/DIEngineAudio plays it where her kind has a grain bank (engines.json kinds.<kind>.grains) and sets
        Rpm / Load every frame; level, pitch (her depth) and tone are the audio component's.

Uses the MetaSound Builder API (UMetaSoundBuilderSubsystem, UMetaSoundEditorSubsystem.BuildToAsset). Its Python names
have moved between engine versions, so each step tries the names known and, if none fits, logs what the object offers
and stops with an error (no half-made asset is saved).
"""

import unreal

SOUND_DIR = "/Game/Fix/Sounds"
# Each source: its asset name, its node's class name, its graph inputs (name, type, default) wired to the node's own.
SOURCES = (
    ("MS_DIEngineVoice", ("DeadIron", "DI Engine Voice", "Audio"),
     (("Kind", "String", ""), ("Source", "Int32", 0), ("Seed", "Int32", 1), ("Rpm", "Float", 0.0), ("Throttle", "Float", 0.0),
      ("Load", "Float", 0.0), ("CrankRpm", "Float", 0.0), ("Coolant", "Float", 20.0), ("Rough", "Float", 0.0),
      ("Cranking", "Bool", False), ("Running", "Bool", False))),
    ("MS_DIGranularEngine", ("DeadIron", "DI Granular Engine", "Audio"),
     (("Bank", "String", ""), ("Rpm", "Float", 700.0), ("Load", "Float", 0.0), ("Seed", "Int32", 1))),
)


def log(msg):
    unreal.log("[DeadIron] engine metasound: " + msg)


def fail(msg, obj=None):
    if obj is not None:
        unreal.log_error("[DeadIron] engine metasound: %s offers: %s" % (type(obj).__name__, ", ".join(n for n in dir(obj) if not n.startswith("_"))))
    # (A Python error leaves UnrealEditor-Cmd's exit code 0: the FAILED line is what pick_builders.py record reads.)
    unreal.log_error("[DeadIron] engine metasound: FAILED: " + msg)
    raise RuntimeError("[DeadIron] engine metasound: " + msg)


def call(obj, names, *args, **kw):
    """The first of `names` that obj has, called; its result as a tuple."""
    for n in names:
        f = getattr(obj, n, None)
        if f is None:
            continue
        r = f(*args, **kw)
        return r if isinstance(r, tuple) else (r,)
    fail("none of %s" % (names,), obj)


def literal(value):
    """A MetaSound literal for an input's default (the builder subsystem's helpers)."""
    sub = unreal.get_engine_subsystem(unreal.MetaSoundBuilderSubsystem)
    if isinstance(value, bool):   # (before int: a bool is an int in Python)
        r = call(sub, ["create_bool_meta_sound_literal"], value)
    elif isinstance(value, str):
        r = call(sub, ["create_string_meta_sound_literal"], value)
    elif isinstance(value, float):
        r = call(sub, ["create_float_meta_sound_literal"], value)
    else:
        r = call(sub, ["create_int_meta_sound_literal"], value)
    return next((m for m in r if isinstance(m, unreal.MetasoundFrontendLiteral)), r[0])


def ok(result):
    return result is None or result == unreal.MetaSoundBuilderResult.SUCCEEDED


def build(name, node_class, inputs):
    sub = unreal.get_engine_subsystem(unreal.MetaSoundBuilderSubsystem)
    if sub is None:
        fail("no MetaSoundBuilderSubsystem (is the Metasound plugin on?)")
    mono = unreal.MetaSoundOutputAudioFormat.MONO
    made = call(sub, ["create_source_builder"], name, output_format=mono, is_one_shot=False)
    builder = next((m for m in made if isinstance(m, unreal.MetaSoundSourceBuilder)), None)
    if builder is None:
        fail("create_source_builder gave no builder: %s" % (made,))
    audio_out = next((m for m in made if isinstance(m, (list, unreal.Array))), None)
    log("%s: builder made" % name)

    cls = unreal.MetasoundFrontendClassName()
    cls.set_editor_property("namespace", node_class[0])
    cls.set_editor_property("name", node_class[1])
    cls.set_editor_property("variant", node_class[2])
    made = call(builder, ["add_node_by_class_name"], cls, 1)
    node = made[0]
    if not ok(made[-1]):
        fail("couldn't add the %s node (%s): is the game module compiled?" % ("/".join(node_class), made[-1]))

    for input_name, kind, default in inputs:
        made = call(builder, ["add_graph_input_node"], input_name, kind, literal(default), False)
        out = made[0]
        if not ok(made[-1]):
            fail("%s: couldn't add graph input %s (%s)" % (name, input_name, made[-1]))
        made = call(builder, ["find_node_input_by_name"], node, input_name)
        if not ok(made[-1]):
            fail("%s: the node has no input %s" % (name, input_name))
        made = call(builder, ["connect_nodes"], out, made[0])
        if not ok(made[-1]):
            fail("%s: couldn't wire %s (%s)" % (name, input_name, made[-1]))
        log("%s: input %s wired" % (name, input_name))

    made = call(builder, ["find_node_output_by_name"], node, "Out")
    if not ok(made[-1]):
        fail("%s: the node has no output Out" % name)
    node_out = made[0]
    if not audio_out:
        made = call(builder, ["find_graph_output_node"], "Out Mono")
        audio_out = [made[0]]
    made = call(builder, ["connect_nodes"], node_out, audio_out[0])
    if not ok(made[-1]):
        fail("%s: couldn't wire Out to the source's output (%s)" % (name, made[-1]))
    log("%s: output wired" % name)

    path = SOUND_DIR + "/" + name
    eal = unreal.EditorAssetLibrary
    ed = unreal.get_editor_subsystem(unreal.MetaSoundEditorSubsystem)

    def build_as(asset_name):
        made = call(ed, ["build_to_asset"], builder, "Dead Iron UE", asset_name, SOUND_DIR)
        asset = next((m for m in made if isinstance(m, unreal.Object)), None)
        if asset is None:
            fail("%s: build_to_asset made nothing (%s)" % (asset_name, made))
        return asset

    # (19 Dec 2026, Releases: 0.20.0 and 0.20.2 kept the 16 Dec assets.) Run unattended, deleting the old source fails
    # quietly when anything holds it (a level, the asset registry's references, the engine audio's last load), and
    # build_to_asset then refuses the taken name ("made nothing (FAILED)"). So, as the weather builder does with its
    # materials: if the old one won't go, the new one is built beside it as <name>_Fresh, every reference to the old is
    # moved onto it (consolidated, which removes the old), and it is given the old name.
    if eal.does_asset_exist(path) and not (eal.delete_asset(path) and not eal.does_asset_exist(path)):
        log("%s: the old asset is held, so it is replaced through %s_Fresh" % (name, name))
        fresh_path = path + "_Fresh"
        if eal.does_asset_exist(fresh_path) and not eal.delete_asset(fresh_path):
            fail("%s: a stale %s_Fresh is there and can't be deleted" % (name, name))
        fresh = build_as(name + "_Fresh")
        eal.save_loaded_asset(fresh)
        old = eal.load_asset(path)
        if old is None or not eal.consolidate_assets(fresh, [old]):
            fail("%s: couldn't move the old asset's references onto %s_Fresh" % (name, name))
        if eal.does_asset_exist(path):
            # (Consolidating leaves a redirector where the old one was: cleared so the name is free.)
            eal.delete_asset(path)
        if not eal.rename_asset(fresh_path, path):
            fail("%s: couldn't give %s_Fresh the old name" % (name, name))
        asset = eal.load_asset(path)
        if asset is None or asset.get_path_name().split(".")[0] != path:
            fail("%s: after the rename there is no %s" % (name, path))
    else:
        asset = build_as(name)
    if not eal.save_loaded_asset(asset, only_if_is_dirty=False):
        fail("%s: couldn't save %s" % (name, path))
    log("saved %s" % path)


for source in SOURCES:
    build(*source)
