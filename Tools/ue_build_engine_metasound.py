"""The engine's MetaSound sources (engine plan, 14 Dec 2026; the engine voice, 15 Dec 2026; Docs/EngineSound.md), built in
the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_engine_metasound.py" -unattended
Needs the game module compiled (its nodes are C++: Source/DeadIron/Fix/DIGranularNode.cpp, DIEngineVoiceNode.cpp).

Safe to run again (the old assets are replaced). Nothing it makes is tracked in Git; this script is its source.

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
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    ed = unreal.get_editor_subsystem(unreal.MetaSoundEditorSubsystem)
    made = call(ed, ["build_to_asset"], builder, "Dead Iron UE", name, SOUND_DIR)
    asset = next((m for m in made if isinstance(m, unreal.Object)), None)
    if asset is None:
        fail("%s: build_to_asset made nothing (%s)" % (name, made))
    unreal.EditorAssetLibrary.save_loaded_asset(asset)
    log("saved %s" % path)


for source in SOURCES:
    build(*source)
