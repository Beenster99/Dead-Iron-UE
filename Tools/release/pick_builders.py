#!/usr/bin/env python3
"""Pick which editor builders a Si-Beast build runs (Docs/Releases.md "Builder time").

The builders took about 26 minutes a build (2 Dec 2026), mostly re-importing art that hadn't changed
(the environment 6 min, the vehicles 5). /Content stays on Si-Beast between builds, so a builder whose
inputs (Tools/release/builders.json) are the same as when it last succeeded there is skipped.
A builder still runs when:
  * its inputs changed (git's own hash of each input folder or file at HEAD),
  * a builder it comes after runs (the estate after the environment, the shed after the estate...),
  * what it makes is missing from the project folder,
  * it never succeeded on this PC, or it failed last time,
  * anything in always_all changed, the last full run is full_every_hours old, or --full.
make_terrain and the MPC check are cheap and run every time.

  python -I Tools\\release\\pick_builders.py pick --out G:\\Dev\\Dead-Iron-UE-Builds\\pick-<ver>
    writes <out>\\steps-builders.json (the runner's {name, file, args, timeoutMin} form) and
    <out>\\builders-pick.json, and prints why each builder runs or is skipped.
  python -I Tools\\release\\pick_builders.py record --pick <out>\\builders-pick.json --logs <runner logs dir>
    after the run: a builder whose runner step ended "exit=0" (runner.log) and whose output has no
    FAILED line is stored with its inputs' hash in G:\\Dev\\Dead-Iron-UE-Builds\\builder-record.json.
  python3 Tools/release/pick_builders.py check
    CI: every builder's script exists and every 'after' names an earlier builder.
"""
import argparse
import datetime as dt
import hashlib
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
CATALOGUE = os.path.join(HERE, "builders.json")
BUILDS = r"G:\Dev\Dead-Iron-UE-Builds"
PC_REPO = r"G:\Dev\Dead-Iron-UE"
EDITOR_CMD = r"G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
PYTHON = "python"
STEP_END = re.compile(r"STEP END (\S+) exit=(-?\d+)")


def load_json(path, default=None):
    if not path or not os.path.exists(path):
        return default
    with open(path, encoding="utf-8-sig") as f:
        return json.load(f)


def save_json(path, data):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)
    os.replace(tmp, path)


def git(*args):
    return subprocess.run(["git", "-C", REPO] + list(args), capture_output=True, text=True)


def tree_hash(path):
    """git's hash of a folder or file at HEAD ('-' when it isn't there)."""
    r = git("rev-parse", "HEAD:" + path.rstrip("/"))
    return r.stdout.strip() if r.returncode == 0 else "-"


def inputs_hash(paths):
    h = hashlib.sha1()
    for p in sorted(paths):
        h.update(f"{p}={tree_hash(p)}\n".encode())
    return h.hexdigest()


def win(path):
    return PC_REPO + "\\" + path.replace("/", "\\")


def step_for(b, editor_cmd, python):
    uproject = win("DeadIron.uproject")
    tail = "-unattended -stdout -FullStdOutLogOutput"
    if b["kind"] == "python":
        return {"file": python, "args": f"-I {b['script'].replace('/', chr(92))}", "cwd": PC_REPO}
    if b["kind"] == "hlod":
        return {"file": editor_cmd, "args": f"\"{uproject}\" /Game/Maps/Estate -run=WorldPartitionBuilderCommandlet "
                                             f"-Builder=WorldPartitionHLODsBuilder -AllowCommandletRendering {tail}"}
    if b["kind"] == "editor_window":
        # (The full editor, windowed: a script that needs the editor's own commands, such as the Procedural
        # Vegetation Editor's Export (Tools/map/ue_pve_larch.py), which -unattended cancels. The script quits it.)
        return {"file": editor_cmd.replace("UnrealEditor-Cmd.exe", "UnrealEditor.exe"),
                "args": f"\"{uproject}\" -ExecCmds=\"py {win(b['script']).replace(chr(92), '/')}\" -LiveCoding=0 -stdout -FullStdOutLogOutput",
                "cwd": PC_REPO}
    # ("script_args": what the script reads after its path, e.g. "rebuild scout".)
    # With arguments the editor runs the line as Python source, so backslashes would be read as escapes
    # ("\\ue..."): the script's path is written with forward slashes then.
    if b.get("script_args"):
        script = win(b["script"]).replace("\\", "/") + " " + b["script_args"]
    else:
        script = win(b["script"])
    return {"file": editor_cmd, "args": f"\"{uproject}\" -ExecutePythonScript=\"{script}\" {tail}"}


def cmd_pick(a):
    cat = load_json(CATALOGUE)
    rec = load_json(a.record, {"builders": {}})
    now = dt.datetime.now()
    age_h = None
    if rec.get("last_full"):
        age_h = (now - dt.datetime.fromisoformat(rec["last_full"])).total_seconds() / 3600
    all_hash = inputs_hash(cat["always_all"])
    if a.full:
        full_why = "asked for (--full)"
    elif age_h is None:
        full_why = "no full builder run recorded on this PC yet"
    elif age_h >= cat["full_every_hours"]:
        full_why = f"the last full run was {age_h:.0f} h ago (every {cat['full_every_hours']} h)"
    elif rec.get("all_hash") != all_hash:
        full_why = "the project file, Config or builders.json changed"
    else:
        full_why = None

    runs, why, hashes = set(), {}, {}
    for b in cat["builders"]:
        name = b["name"]
        hashes[name] = inputs_hash(b.get("inputs", []) + ([b["script"]] if b.get("script") else []))
        r = rec["builders"].get(name, {})
        reason = None
        if full_why:
            reason = "full run: " + full_why
        elif b.get("always"):
            reason = "runs every build (quick)"
        elif not r.get("hash"):
            reason = "hasn't succeeded on this PC yet"
        elif r.get("ok") is False:
            reason = "failed last time"
        elif r["hash"] != hashes[name]:
            changed = [p for p in b.get("inputs", []) + [b.get("script", "")] if p and r.get("inputs", {}).get(p) != tree_hash(p)]
            reason = "inputs changed: " + (", ".join(changed[:4]) if changed else "(see builders.json)")
        else:
            ups = [u for u in b.get("after", []) if u in runs]
            if ups:
                reason = "comes after " + ", ".join(ups)
            else:
                missing = [o for o in b.get("outputs", []) if not os.path.exists(os.path.join(a.project, o))]
                if missing:
                    reason = "missing " + ", ".join(missing)
        if reason:
            runs.add(name)
            why[name] = reason

    steps = []
    for i, b in enumerate(cat["builders"]):
        if b["name"] not in runs:
            continue
        s = {"name": f"{i + 2:02d}-{b['name']}"}
        s.update(step_for(b, a.editor_cmd, a.python))
        s["timeoutMin"] = b.get("timeout", 40)
        steps.append(s)
    os.makedirs(a.out, exist_ok=True)
    save_json(os.path.join(a.out, "steps-builders.json"), steps)
    pick = {"full": bool(full_why), "picked_at": now.isoformat(timespec="seconds"), "all_hash": all_hash,
            "commit": git("rev-parse", "HEAD").stdout.strip(), "steps": {s["name"]: s["name"].split("-", 1)[1] for s in steps},
            "hashes": hashes, "reasons": why,
            "inputs": {b["name"]: {p: tree_hash(p) for p in b.get("inputs", []) + ([b["script"]] if b.get("script") else [])}
                       for b in cat["builders"]}}
    save_json(os.path.join(a.out, "builders-pick.json"), pick)
    print(f"BUILDERS: {len(steps)} of {len(cat['builders'])} run" + (f" (FULL: {full_why})" if full_why else ""))
    for b in cat["builders"]:
        print(f"  {b['name']}: " + (why[b["name"]] if b["name"] in runs else "skipped (nothing it builds from changed)"))
    return 0


def cmd_record(a):
    pick = load_json(a.pick)
    rec = load_json(a.record, {"builders": {}})
    since = dt.datetime.fromisoformat(pick["picked_at"])
    ended = {}
    runner = os.path.join(a.logs, "runner.log")
    if os.path.exists(runner):
        with open(runner, encoding="utf-8-sig", errors="replace") as f:
            for line in f:
                try:
                    when = dt.datetime.strptime(line[:19], "%Y-%m-%d %H:%M:%S")
                except ValueError:
                    continue
                m = STEP_END.search(line)
                if m and when >= since:
                    ended[m.group(1)] = int(m.group(2))
    all_ok = True
    for step, name in pick["steps"].items():
        code = ended.get(step)
        out = os.path.join(a.logs, f"{step}.out.log")
        failed = False
        if os.path.exists(out):
            with open(out, encoding="utf-8", errors="replace") as f:
                failed = any(re.search(r"\bFAILED\b", l) for l in f)
        ok = code == 0 and not failed
        all_ok &= ok
        r = rec["builders"].setdefault(name, {})
        r["ok"] = ok
        if ok:
            r["hash"] = pick["hashes"][name]
            r["inputs"] = pick["inputs"][name]
            r["commit"] = pick["commit"]
        print(f"  {name}: " + ("ok" if ok else f"not ok (exit {code}{', FAILED in its output' if failed else ''})"))
    if pick["full"] and all_ok:
        rec["last_full"] = pick["picked_at"]
        rec["all_hash"] = pick["all_hash"]
    save_json(a.record, rec)
    print(f"BUILDERS: record updated ({a.record}); last full run {rec.get('last_full', 'never')}")
    return 0


def cmd_check(_a):
    cat = load_json(CATALOGUE)
    bad, seen = [], set()
    for b in cat["builders"]:
        if b.get("script") and not os.path.exists(os.path.join(REPO, b["script"])):
            bad.append(f"{b['name']}: no script at {b['script']}")
        for u in b.get("after", []):
            if u not in seen:
                bad.append(f"{b['name']}: comes after '{u}', which isn't an earlier builder")
        if b["kind"] not in ("editor", "editor_window", "python", "hlod"):
            bad.append(f"{b['name']}: unknown kind {b['kind']}")
        seen.add(b["name"])
    for x in bad:
        print("FAILED:", x)
    print("builders.json: " + ("FAILED" if bad else f"PASS ({len(cat['builders'])} builders)"))
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    pk = sub.add_parser("pick")
    pk.add_argument("--record", default=os.path.join(BUILDS, "builder-record.json"))
    pk.add_argument("--out", required=True)
    pk.add_argument("--project", default=REPO, help="the project folder whose Content is checked")
    pk.add_argument("--editor-cmd", default=EDITOR_CMD)
    pk.add_argument("--python", default=PYTHON)
    pk.add_argument("--full", action="store_true")
    rc = sub.add_parser("record")
    rc.add_argument("--record", default=os.path.join(BUILDS, "builder-record.json"))
    rc.add_argument("--pick", required=True)
    rc.add_argument("--logs", required=True)
    sub.add_parser("check")
    a = p.parse_args()
    return {"pick": cmd_pick, "record": cmd_record, "check": cmd_check}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
