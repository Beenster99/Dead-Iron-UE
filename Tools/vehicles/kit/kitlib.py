"""The new-vehicle kit's shared reading (new vehicles plan N0, Docs/NewVehicles.md).

The register of places a kind must be listed in is Tools/vehicles/kit/places.json; each kind's class,
find-only flag and skipped places are in Data/Vehicles/kinds.json.
"""
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))


def load(path, root=REPO):
    with open(os.path.join(root, path), encoding="utf-8") as f:
        return json.load(f)


def places(root=REPO):
    return load("Tools/vehicles/kit/places.json", root)


def kinds(root=REPO):
    return load("Data/Vehicles/kinds.json", root)


def index(root=REPO):
    return load("Data/Vehicles/index.json", root)


def short_name(root, kind):
    """The name before the colon in the index ("Lochaber Scout")."""
    name = index(root)["kinds"].get(kind, {}).get("name", kind)
    return name.split(":")[0].strip()


def _walk(obj, parts):
    """The JSON value at a dotted path (keys may hold colons), or None."""
    for p in parts:
        if not isinstance(obj, dict) or p not in obj:
            return None
        obj = obj[p]
    return obj


def has(root, place, kind):
    """Whether kind is listed in place."""
    path = place["file"].replace("{kind}", kind)
    full = os.path.join(root, path)
    find = place["find"]
    if find == "file":
        # ("a|b": either will do, the first is where new_vehicle.py writes.)
        return any(os.path.isfile(os.path.join(root, alt)) for alt in path.split("|"))
    if not os.path.isfile(full):
        return False
    if find == "text":
        pattern = place["pattern"].replace("{kind}", re.escape(kind)).replace("{name}", re.escape(short_name(root, kind)))
        with open(full, encoding="utf-8") as f:
            return re.search(pattern, f.read()) is not None
    data = load(path, root)
    if find == "key":
        return _walk(data, place["path"].replace("{kind}", kind).split(".")) is not None
    if find == "item":
        lst = _walk(data, place["path"].split("."))
        return isinstance(lst, list) and any(isinstance(i, dict) and i.get(place["field"]) == kind for i in lst)
    if find == "count":
        # (The shed's manual shelf: as many book props as books on the list, whoever they are for.)
        books = [i for i in data["sheds"]["yard"]["items"] if "DIManual" in i.get("tags", [])]
        return len(books) >= len(load("Data/Manuals/shelf.json", root)["books"])
    if find == "member":
        head, tail = place["path"].split("[].")
        lst = _walk(data, head.split("."))
        return isinstance(lst, list) and any(kind in (i.get(tail) or []) for i in lst if isinstance(i, dict))
    raise ValueError("unknown find '%s' in place %s" % (find, place["id"]))
