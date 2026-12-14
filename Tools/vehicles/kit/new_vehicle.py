#!/usr/bin/env python3
"""Start a new kind of vehicle from a donor (new vehicles plan N0, Docs/NewVehicles.md).

Lists the new kind in every place Tools/vehicles/kit/places.json names, each entry a copy of the donor's
with the donor's id swapped for the new one, so the game and every check take it from the first commit.
Each copy is a stand-in to be replaced stage by stage (N2 engine, N3 body and cab, N4 driving, N5 into the
game): Data/Vehicles/kinds.json records it as find-only at stage "N0 template", and check_kinds.py lists
what is still the donor's with --stand-ins.

    python3 Tools/vehicles/kit/new_vehicle.py <kind> --like <donor> --name "Name: what it is"
        [--class truck|tracked|swimmer|trailer] [--rarity rare] [--root DIR] [--no-models]

--no-models leaves the donor's meshes out of Data/Vehicles/<kind> (the manifest still names the donor's
files, so it looks like the donor until N3 builds its own). Writes nothing if the kind already exists.
"""
import argparse
import copy
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitlib  # noqa: E402


def swap(value, donor, kind):
    """The donor's id swapped for the new kind's in every string (whole words, and as a path or id part)."""
    pat = re.compile(r"(?<![A-Za-z0-9])" + re.escape(donor) + r"(?![A-Za-z0-9])")
    if isinstance(value, str):
        return pat.sub(kind, value)
    if isinstance(value, list):
        return [swap(v, donor, kind) for v in value]
    if isinstance(value, dict):
        return {swap(k, donor, kind): swap(v, donor, kind) for k, v in value.items()}
    return value


def write_json(path, data):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1, ensure_ascii=False)
        f.write("\n")


def clone_key(data, path, donor, kind, keep=False):
    parts = path.split(".")
    parent = data
    for p in parts[:-1]:
        parent = parent[p]
    last_d, last_k = parts[-1].replace("{kind}", donor), parts[-1].replace("{kind}", kind)
    # keep: the entry's values name shared things, not the donor (engines.json's "set" is a set of the
    # person's recordings that happens to share the Scout's name), so they are copied as they are.
    parent[last_k] = copy.deepcopy(parent[last_d]) if keep else swap(copy.deepcopy(parent[last_d]), donor, kind)
    # Any other key at the same level that is the donor's own (seats.json's cushion.<kind> sits elsewhere,
    # mirrors' mirror_<kind>_L beside each other) is handled by its own place or clone_tokens.


def clone_everywhere(data, donor, kind):
    """For files that key the kind in several spots (seats.json: <kind>, cushion.<kind>, eyeUp.<kind>)."""
    if isinstance(data, dict):
        if donor in data and kind not in data:
            data[kind] = swap(copy.deepcopy(data[donor]), donor, kind)
        for v in list(data.values()):
            clone_everywhere(v, donor, kind)


def clone_tokens(data, donor, kind):
    """Keys with the donor's id as a token (mirror_scout_L) get a twin with the new kind's."""
    pat = re.compile(r"(?<![A-Za-z0-9])" + re.escape(donor) + r"(?![A-Za-z0-9])")
    for k in [k for k in list(data) if pat.search(k) and k != donor]:
        data[pat.sub(kind, k)] = swap(copy.deepcopy(data[k]), donor, kind)


def shelf_books(root):
    """A book prop on the shed's manual shelf for every book on the list, re-spaced 5 cm apart about the
    shelf's middle (it is 80 cm wide between its book ends: 15 books at most)."""
    path = os.path.join(root, "Data/Shed/layout.json")
    lay = kitlib.load("Data/Shed/layout.json", root)
    items = lay["sheds"]["yard"]["items"]
    want = len(kitlib.load("Data/Manuals/shelf.json", root)["books"])
    books = [i for i in items if "DIManual" in i.get("tags", [])]
    shelf = next(i for i in items if "DIManualShelf" in i.get("tags", []))
    if want > 15:
        sys.exit("the manual shelf holds 15 books; %d want a place: the shelf needs widening first (Tools/shed/make_shed_models.py manual_shelf)" % want)
    while len(books) < want:
        new = copy.deepcopy(books[-1])
        new["label"] = "manual %d" % (len(books) + 1)
        items.insert(items.index(books[-1]) + 1, new)
        books.append(new)
    mid = shelf["at"][1]
    for n, b in enumerate(books):
        b["at"][1] = round(mid + (n - (len(books) - 1) / 2.0) * 5.0, 2)
    write_json(path, lay)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("kind")
    ap.add_argument("--like", required=True, help="the donor kind every stand-in is copied from")
    ap.add_argument("--name", required=True, help='"Name: what it is", as the index keeps it')
    ap.add_argument("--class", dest="cls")
    ap.add_argument("--rarity", default="rare")
    ap.add_argument("--root", default=kitlib.REPO)
    ap.add_argument("--no-models", action="store_true")
    ap.add_argument("--code", help="its two-letter part-number code in the parts book (default: one made from its name)")
    a = ap.parse_args(argv)
    root, kind, donor = os.path.abspath(a.root), a.kind, a.like
    if not re.fullmatch(r"[a-z][a-z0-9]{2,15}", kind):
        sys.exit("a kind is 3-16 lower-case letters and digits, starting with a letter: %r" % kind)
    reg, kinds, idx = kitlib.places(root), kitlib.kinds(root), kitlib.index(root)
    if kind in idx["kinds"] or kind in kinds["kinds"]:
        sys.exit("%s is already a kind" % kind)
    if donor not in kinds["kinds"]:
        sys.exit("no donor kind %s" % donor)
    cls = a.cls or kinds["kinds"][donor]["class"]
    short = a.name.split(":")[0].strip()
    done = []
    for p in reg["places"]:
        if not kitlib.has(root, p, donor) or p["find"] == "member":
            continue
        pid, rel = p["id"], p["file"]
        if p["find"] == "file" and "|" in rel:
            # (The donor's own of the alternatives; the new one goes in the first.)
            rel_src = next(alt for alt in rel.split("|") if os.path.isfile(os.path.join(root, alt.replace("{kind}", donor))))
            dst_rel, src_rel = rel.split("|")[0].replace("{kind}", kind), rel_src.replace("{kind}", donor)
        else:
            dst_rel, src_rel = rel.replace("{kind}", kind), rel.replace("{kind}", donor)
        dst, src = os.path.join(root, dst_rel), os.path.join(root, src_rel)
        if pid in ("kinds", "shelfBook"):
            continue
        if pid == "roofKit":
            # (In the manifest copied above; roof_kit.py writes it again for the new kind afterwards.)
            done.append(pid)
            continue
        if pid == "index":
            data = kitlib.load(rel, root)
            e = swap(copy.deepcopy(data["kinds"][donor]), donor, kind)
            e["name"] = a.name
            if a.no_models:
                # (Still the donor's meshes until N3: the manifest and model are the donor's files.)
                e["manifest"], e["assembled"] = data["kinds"][donor]["manifest"], data["kinds"][donor]["assembled"]
            data["kinds"][kind] = e
            data["kinds"] = dict(sorted(data["kinds"].items()))
            write_json(dst, data)
        elif pid == "manifest":
            folder_src, folder_dst = os.path.dirname(src), os.path.dirname(dst)
            if a.no_models:
                os.makedirs(folder_dst, exist_ok=True)
                m = kitlib.load(src_rel, root)
                m["standInFor"] = donor
                write_json(dst, m)
            else:
                shutil.copytree(folder_src, folder_dst)
                for name in os.listdir(folder_dst):
                    if donor in name:
                        os.rename(os.path.join(folder_dst, name), os.path.join(folder_dst, name.replace(donor, kind)))
                # (Every data file in the folder names its kind: points.json, collision.json, ...)
                for name in os.listdir(folder_dst):
                    if name.endswith(".json"):
                        fp = os.path.join(folder_dst, name)
                        write_json(fp, swap(kitlib.load(os.path.relpath(fp, root), root), donor, kind))
                m = kitlib.load(dst_rel, root)
                # (An upgrade made for the donor alone, its "home", isn't the new vehicle's: its place goes.)
                homes = {u["id"]: u.get("home") or [] for u in kitlib.load("Data/VehicleUpgrades/upgrades.json", root)["upgrades"]}
                m["parts"] = [q for q in m["parts"] if not (q.get("upgrade") and homes.get(q["upgrade"]) and kind not in homes[q["upgrade"]])]
                m["name"] = a.name
                write_json(dst, m)
        elif pid == "manual":
            shutil.copytree(os.path.dirname(src), os.path.dirname(dst))
        elif p["find"] == "file":
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if src.endswith(".json"):
                write_json(dst, swap(kitlib.load(src_rel, root), donor, kind))
            else:
                with open(src, encoding="utf-8") as f:
                    text = f.read()
                with open(dst, "w", encoding="utf-8") as f:
                    f.write("# STAND-IN (new vehicles N0): a copy of %s's build, to be replaced in N3.\n" % donor
                            + re.sub(r"(?<![A-Za-z0-9])" + re.escape(donor) + r"(?![A-Za-z0-9])", kind, text))
        elif p["find"] == "key":
            data = kitlib.load(rel, root)
            if pid == "shopParts":
                # (A part number starts with the vehicle's own two-letter code.)
                clone_key(data, p["path"], donor, kind)
                taken = {v.get("code") for k, v in data["kinds"].items() if k != kind}
                code = (a.code or "").upper()
                if not code:
                    letters = [c for c in short.upper() if c.isalpha()]
                    for i in range(len(letters)):
                        for j in range(i + 1, len(letters)):
                            if not code and letters[i] + letters[j] not in taken:
                                code = letters[i] + letters[j]
                if not re.fullmatch(r"[A-Z]{2}", code) or code in taken:
                    sys.exit("part code %r is taken or not two letters (taken: %s)" % (code, ", ".join(sorted(c for c in taken if c))))
                data["kinds"][kind]["code"] = code
                write_json(dst, data)
                done.append(pid)
                continue
            if pid == "seats":
                clone_everywhere(data, donor, kind)
            else:
                clone_key(data, p["path"], donor, kind, keep=p.get("keepValues", False))
            write_json(dst, data)
        elif p["find"] == "item":
            data = kitlib.load(rel, root)
            lst = data
            for part in p["path"].split("."):
                lst = lst[part]
            for item in list(lst):
                if isinstance(item, dict) and item.get(p["field"]) == donor:
                    new = swap(copy.deepcopy(item), donor, kind)
                    for key in ("name", "title", "spine"):
                        if key in new and isinstance(new[key], str):
                            new[key] = short
                    # (The shelf stands the driven vehicles first, then the trailers.)
                    trailers = [n for n, i in enumerate(lst) if isinstance(i, dict) and kinds["kinds"].get(i.get(p["field"]), {}).get("class") == "trailer"]
                    at = trailers[0] if trailers and cls != "trailer" else len(lst)
                    lst.insert(at, new)
                    break
            write_json(dst, data)
        elif p["find"] == "text":
            with open(dst, encoding="utf-8") as f:
                text = f.read()
            if pid in ("mirrors", "wipers"):
                data = json.loads(text)
                clone_tokens(data, donor, kind)
                write_json(dst, data)
                # (And the donor's own models beside the list: wiper_scout_L.glb -> wiper_<kind>_L.glb.)
                tok = re.compile(r"(?<![A-Za-z0-9])" + re.escape(donor) + r"(?![A-Za-z0-9])")
                folder = os.path.dirname(dst)
                for name in os.listdir(folder):
                    if tok.search(name) and not name.endswith(".json"):
                        shutil.copyfile(os.path.join(folder, name), os.path.join(folder, tok.sub(kind, name)))
            elif pid == "help":
                row = "| **%s** | A find: never on the order sheet, only ever found as a wreck |\n" % short
                anchor = re.search(r"(\| \*\*[^\n]*\n)(?!\|)", text)
                text = text[:anchor.end()] + row + text[anchor.end():] if anchor else text + "\n" + row
                with open(dst, "w", encoding="utf-8") as f:
                    f.write(text)
            else:
                # A code table: the donor's line, once more, under the new kind.
                lines = text.split("\n")
                pat = re.compile(p["pattern"].replace("{kind}", re.escape(donor)))
                for i, line in enumerate(lines):
                    if pat.search(line):
                        lines.insert(i + 1, line.replace('"%s"' % donor, '"%s"' % kind) + "  // STAND-IN: %s's, until N2/N3" % donor)
                        break
                with open(dst, "w", encoding="utf-8") as f:
                    f.write("\n".join(lines))
        done.append(pid)
    # Places that must be exactly as their own script writes them (a --check compares) are written again
    # by that script, from the stand-ins just made.
    import subprocess
    kinds["kinds"][kind] = {"class": cls, "findOnly": True, "rarity": a.rarity, "stage": "N0 template",
                            "standInFrom": donor, "standIns": sorted(done)}
    kinds["kinds"] = dict(sorted(kinds["kinds"].items()))
    write_json(os.path.join(root, "Data/Vehicles/kinds.json"), kinds)
    for p in reg["places"]:
        if p.get("regen") and p["id"] in done:
            subprocess.run([sys.executable, os.path.join(root, p["regen"])], cwd=root, check=True, stdout=subprocess.DEVNULL)
    # roof_kit.py re-seats the roof kit on the new kind's roof, so those parts' wear is baked again.
    if "roofKit" in done:
        subprocess.run([sys.executable, os.path.join(root, "Tools/vehicles/wear/bake_wear.py"), kind, "--only",
                        "upg_amberBeacons,upg_searchlight,upg_searchlight_head,upg_searchlight_yoke"], cwd=root, check=True)  # needs xatlas, pillow, scipy
    # The lock (Data/Vehicles/_lock) is the donor's, but upgrade parts homed only on the donor were dropped:
    # write the new kind's lock again from what it now has.
    if "lock" in done:
        subprocess.run([sys.executable, os.path.join(root, "Tools/vehicles/rebuild/check_rebuild.py"), "--lock", kind], cwd=root, check=True, stdout=subprocess.DEVNULL)
    shelf_books(root)
    # The shelf's books are props in the shed layout: Data/Shed/placed.json is written from layout.json.
    subprocess.run([sys.executable, os.path.join(root, "Tools/shed/make_layout.py")], cwd=root, check=True, stdout=subprocess.DEVNULL)
    done.append("shelfBook")
    kinds["kinds"][kind] = {"class": cls, "findOnly": True, "rarity": a.rarity, "stage": "N0 template",
                            "standInFrom": donor, "standIns": sorted(done)}
    kinds["kinds"] = dict(sorted(kinds["kinds"].items()))
    write_json(os.path.join(root, "Data/Vehicles/kinds.json"), kinds)
    print("%s (%s, find-only, %s): listed in %d places as stand-ins from %s: %s" % (kind, cls, a.rarity, len(done), donor, ", ".join(done)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
