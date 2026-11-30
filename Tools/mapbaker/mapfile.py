#!/usr/bin/env python3
"""A baked map as one file to pass to a friend (Docs/MapBaker.md "Map files"): the Make a map menu's Export
and Import buttons run this.

    python -I Tools/mapbaker/mapfile.py export <pack folder> <file.dimap>
    python -I Tools/mapbaker/mapfile.py import <file.dimap> <maps folder>

A .dimap file is a zip of the pack's folder (map.json first). Import checks it before it lands: one pack
in it, its map.json a baked map's, no paths out of the folder, the ground and features there, and it
won't overwrite a map of the same id with different contents (it says so; the player renames or deletes
theirs first). Prints "MAPFILE DONE <path>" or "MAPFILE FAILED <why>". Python's own library only.
"""
import json
import os
import re
import shutil
import sys
import zipfile

ID = re.compile(r"^[a-z0-9](?:[a-z0-9-]{0,38}[a-z0-9])?$")
NEEDS = ("map.json", "estate_ground.json", "features.json", "Ground/g_0_0.bin")
MAX_BYTES = 2 << 30   # (a 10 km map at its biggest is well under 1 GB)


class Failed(Exception):
    pass


def files_of(pack):
    out = []
    for root, _dirs, names in os.walk(pack):
        for n in names:
            rel = os.path.relpath(os.path.join(root, n), pack).replace(os.sep, "/")
            out.append(rel)
    out.sort(key=lambda r: (r != "map.json", r))
    return out


def export(pack, path):
    mp = json.load(open(os.path.join(pack, "map.json"), encoding="utf8"))
    if not mp.get("baked"):
        raise Failed("only baked maps are exported (the estate ships with the game)")
    for n in NEEDS:
        if not os.path.exists(os.path.join(pack, n)):
            raise Failed("the map has no " + n)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".part"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for rel in files_of(pack):
            z.write(os.path.join(pack, rel), mp["id"] + "/" + rel)
    os.replace(tmp, path)
    return path


def same_contents(a, b):
    fa, fb = files_of(a), files_of(b)
    if fa != fb:
        return False
    for rel in fa:
        if os.path.getsize(os.path.join(a, rel)) != os.path.getsize(os.path.join(b, rel)):
            return False
        if open(os.path.join(a, rel), "rb").read() != open(os.path.join(b, rel), "rb").read():
            return False
    return True


def import_(path, maps):
    with zipfile.ZipFile(path) as z:
        names = [i for i in z.infolist() if not i.is_dir()]
        tops = {i.filename.split("/", 1)[0] for i in names}
        if len(tops) != 1:
            raise Failed("that file isn't one map")
        ident = tops.pop()
        if not ID.match(ident):
            raise Failed("that file's map has a bad name (%s)" % ident)
        if sum(i.file_size for i in names) > MAX_BYTES:
            raise Failed("that file is too big to be a map")
        for i in names:
            rel = i.filename.split("/", 1)[1] if "/" in i.filename else ""
            if not rel or rel.startswith("/") or "\\" in rel or ".." in rel.split("/"):
                raise Failed("that file has a bad path in it (%s)" % i.filename)
        have = {i.filename.split("/", 1)[1] for i in names}
        for n in NEEDS:
            if n not in have:
                raise Failed("that file's map has no " + n)
        mp = json.loads(z.read(ident + "/map.json").decode("utf8"))
        if mp.get("id") != ident or not mp.get("baked") or mp.get("level") != "/Game/Maps/Baked":
            raise Failed("that file isn't a baked map")
        dest = os.path.join(maps, ident)
        tmp = dest + ".importing"
        shutil.rmtree(tmp, ignore_errors=True)
        os.makedirs(tmp)
        for i in names:
            rel = i.filename.split("/", 1)[1]
            target = os.path.join(tmp, *rel.split("/"))
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(i) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst)
    if os.path.exists(dest):
        if same_contents(dest, tmp):
            shutil.rmtree(tmp)
            return dest
        shutil.rmtree(tmp)
        raise Failed("you already have a different map called %s: delete yours first, or ask for it under another name" % mp.get("name", ident))
    os.replace(tmp, dest)
    return dest


def main(argv=None):
    a = list(sys.argv[1:] if argv is None else argv)
    try:
        if len(a) == 3 and a[0] == "export":
            out = export(a[1], a[2])
        elif len(a) == 3 and a[0] == "import":
            out = import_(a[1], a[2])
        else:
            raise Failed("usage: mapfile.py export <pack> <file> | import <file> <maps folder>")
        print("MAPFILE DONE " + out, flush=True)
        return 0
    except (Failed, OSError, zipfile.BadZipFile, ValueError, KeyError) as e:
        print("MAPFILE FAILED %s" % e, flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())
