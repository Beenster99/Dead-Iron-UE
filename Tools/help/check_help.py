#!/usr/bin/env python3
"""Checks the in-game help (Data/Help) keeps up with the game. Run on every pull request (CI) and by hand:

    python3 Tools/help/check_help.py            # errors fail (exit 1), warnings are listed
    python3 Tools/help/check_help.py --strict   # warnings fail too

Errors:
  - a topic that won't parse (same rules as the game's Sim/Help/Help.cpp; SimTest/Help checks them too)
  - a key the game reads (EKeys::X anywhere under Source/) that no topic lists in its "keys:"
  - a page in Docs/ that no topic "covers:" (pages that aren't for players are listed in Data/Help/check.json)
  - a console command (FAutoConsoleCommand...) that no topic mentions
  - "she" or "her" in a topic: vehicles are "it" (Tools/help/it_not_her.py; real people in check.json "she_ok")
  - a picture in a topic with no shot in Data/Help/shots.json to take it, or a shot without an id or map
Warnings:
  - a shot no topic uses; a picture not taken yet (it shows as "picture to come" in the game)

Docs/Help.md has the convention: each area adds or updates its topic in the same pull request as the feature.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HELP = os.path.join(ROOT, "Data", "Help")
FIELDS = {"id", "title", "section", "order", "keys", "keywords", "covers"}


def norm_key(k):
    return re.sub(r"\s+", "", k).lower()


def parse_topic(path):
    """Front matter, body and the pictures used. Returns (topic, error)."""
    name = os.path.basename(path)
    with open(path, encoding="utf-8") as f:
        lines = f.read().replace("\r", "").split("\n")
    i = 0
    while i < len(lines) and not lines[i].strip():
        i += 1
    if i >= len(lines) or lines[i].strip() != "---":
        return None, f"{name}: must start with a --- block"
    meta = {}
    i += 1
    closed = False
    while i < len(lines):
        line = lines[i].strip()
        i += 1
        if line == "---":
            closed = True
            break
        if not line or line.startswith("#"):
            continue
        if ":" not in line:
            return None, f"{name}: '{line}' in the --- block has no colon"
        k, v = line.split(":", 1)
        k = k.strip()
        if k not in FIELDS:
            return None, f"{name}: unknown field '{k}'"
        meta[k] = v.strip()
    if not closed:
        return None, f"{name}: the --- block is never closed"
    tid = meta.get("id", "")
    if not re.fullmatch(r"[a-z0-9-]+", tid):
        return None, f"{name}: id must be lower case letters, digits and dashes"
    if name[:-3] != tid:
        return None, f"{name}: id '{tid}' must match the file's name"
    if not meta.get("title") or not meta.get("section"):
        return None, f"{name}: needs a title and a section"
    if "order" in meta and not meta["order"].isdigit():
        return None, f"{name}: order must be a whole number"
    body = "\n".join(lines[i:])
    lst = lambda s: [x.strip() for x in s.split(",") if x.strip()]
    keys = set()
    for k in lst(meta.get("keys", "")):
        for part in k.split("/"):
            if part.strip():
                keys.add(norm_key(part))
    return {
        "id": tid,
        "file": name,
        "keys": keys,
        "covers": lst(meta.get("covers", "")),
        "body": body,
        "pictures": re.findall(r"^\s*!\[([^\]]*)\]", body, re.M),
        "links": [l.split("|")[0].strip() for l in re.findall(r"\[\[([^\]]+)\]\]", body)],
    }, None


def source_files():
    for base, _, files in os.walk(os.path.join(ROOT, "Source")):
        for f in files:
            if f.endswith((".cpp", ".h")):
                yield os.path.join(base, f)


def main():
    strict = "--strict" in sys.argv
    errors, warnings = [], []
    with open(os.path.join(HELP, "check.json"), encoding="utf-8") as f:
        cfg = json.load(f)

    topics = []
    tdir = os.path.join(HELP, "Topics")
    for name in sorted(os.listdir(tdir)):
        if not name.endswith(".md"):
            continue
        t, err = parse_topic(os.path.join(tdir, name))
        if err:
            errors.append(err)
        else:
            topics.append(t)
    ids = {t["id"] for t in topics}
    for t in topics:
        for l in t["links"]:
            if l not in ids:
                errors.append(f"{t['file']}: links to '{l}', which isn't a topic")

    # Vehicles are "it" (the person's rule for all game text): no "she" or "her" in a topic, links' ids aside.
    # Topics about a real "she" (Shona, the despatcher) are listed in check.json's "she_ok".
    she_ok = set(cfg.get("she_ok", []))
    for name in sorted(os.listdir(tdir)):
        if not name.endswith(".md") or name[:-3] in she_ok:
            continue
        with open(os.path.join(tdir, name), encoding="utf-8") as f:
            text = re.sub(r"\[\[[a-z0-9-]+|^id:.*$", "", f.read(), flags=re.M)
        for m in re.finditer(r"\b(she|her|hers|herself|she's|she'll|she'd)\b", text, flags=re.I):
            line = text.count("\n", 0, m.start()) + 1
            errors.append(f"{name}:{line}: '{m.group(0)}': a vehicle is \"it\" (python3 Tools/help/it_not_her.py {name}, then read it)")
            break

    # Keys the game reads.
    listed = set().union(*(t["keys"] for t in topics)) if topics else set()
    names = cfg.get("key_names", {})
    skip = set(cfg.get("keys_not_for_players", []))
    used = {}
    for path in source_files():
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read()
        for m in re.finditer(r"EKeys::([A-Za-z0-9_]+)", text):
            k = m.group(1)
            if k.startswith("Gamepad_") or k in skip:
                continue
            used.setdefault(k, set()).add(os.path.relpath(path, ROOT).replace("\\", "/"))
    for k, where in sorted(used.items()):
        shown = names.get(k, k)
        if norm_key(shown) not in listed:
            errors.append(f"key {shown} (EKeys::{k}, read in {', '.join(sorted(where))}) is in no topic's keys:")

    # Docs pages.
    covered = {c for t in topics for c in t["covers"]}
    for c in sorted(covered):
        if not os.path.exists(os.path.join(ROOT, c)):
            errors.append(f"a topic covers {c}, which doesn't exist")
    not_players = set(cfg.get("docs_not_for_players", []))
    for name in sorted(os.listdir(os.path.join(ROOT, "Docs"))):
        rel = f"Docs/{name}"
        if name.endswith(".md") and rel not in covered and rel not in not_players:
            errors.append(f"{rel} is covered by no help topic (add 'covers: {rel}' to one, or a new topic)")

    # Console commands.
    bodies = "\n".join(t["body"] for t in topics).lower()
    for path in source_files():
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read()
        for m in re.finditer(r"FAutoConsoleCommand\w*\s+\w+\s*\(\s*TEXT\(\"([^\"]+)\"\)", text):
            cmd = m.group(1)
            if cmd.lower() not in bodies:
                errors.append(f"console command {cmd} ({os.path.relpath(path, ROOT)}) is in no topic (add it to console.md)")

    # Pictures and shots.
    with open(os.path.join(HELP, "shots.json"), encoding="utf-8") as f:
        shots = json.load(f).get("shots", [])
    shot_ids = set()
    for s in shots:
        if not s.get("id") or not s.get("map"):
            errors.append(f"shots.json: a shot without an id or a map: {s}")
            continue
        if s["id"] in shot_ids:
            errors.append(f"shots.json: shot '{s['id']}' twice")
        shot_ids.add(s["id"])
    pictures = {p for t in topics for p in t["pictures"]}
    for t in topics:
        for p in t["pictures"]:
            if p not in shot_ids:
                errors.append(f"{t['file']}: picture '{p}' has no shot in Data/Help/shots.json to take it")
    # Check-only shots (the light test: "light" / "tint", Tools/help/help_shots.ps1) need no topic.
    checks = {s["id"] for s in shots if s.get("check")}
    for s in shots:
        light, tint = s.get("light"), s.get("tint")
        if light is not None and not all(isinstance(light.get(k), (int, float)) for k in ("mean_min", "mean_max", "clip_max")):
            errors.append(f"shots.json: shot '{s.get('id')}': light needs mean_min, mean_max and clip_max")
        if light is not None and "box" in light and len(light["box"]) != 4:
            errors.append(f"shots.json: shot '{s.get('id')}': light's box needs [x0, y0, x1, y1]")
        if light is not None and "clip_min" in light and not isinstance(light["clip_min"], (int, float)):
            errors.append(f"shots.json: shot '{s.get('id')}': light's clip_min must be a number")
        if tint is not None and not (len(tint.get("box", [])) == 4 and len(tint.get("hue", [])) == 2
                                     and isinstance(tint.get("sat_min"), (int, float)) and isinstance(tint.get("share_min"), (int, float))):
            errors.append(f"shots.json: shot '{s.get('id')}': tint needs box [x0, y0, x1, y1], hue [lo, hi], sat_min and share_min")
    for s in sorted(shot_ids - pictures - checks):
        warnings.append(f"shots.json: shot '{s}' isn't used by any topic")
    taken = 0
    for p in sorted(pictures):
        if any(os.path.exists(os.path.join(HELP, "Shots", p + ext)) for ext in (".jpg", ".png")):
            taken += 1
    if pictures and taken < len(pictures):
        warnings.append(f"{len(pictures) - taken} of {len(pictures)} pictures not taken yet (Tools/help/help_shots.ps1 on the PC)")

    print(f"help: {len(topics)} topics, {len(used)} keys read by the game, {len(covered)} Docs pages covered, {taken}/{len(pictures)} pictures")
    for w in warnings:
        print(f"warning: {w}")
    for e in errors:
        print(f"ERROR: {e}")
    if errors or (strict and warnings):
        print("HELP CHECK: FAILED")
        return 1
    print("HELP CHECK: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
