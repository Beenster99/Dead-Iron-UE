"""A small glTF 2.0 binary (.glb) writer for the map tools: one mesh, any number of primitives, each
with its own material slot and any vertex attributes (POSITION, NORMAL, TEXCOORD_n, COLOR_0).
Numpy only. Frames are the caller's: the map tools write the sim's (x east, y up, z south, metres),
which is a right-handed y-up frame as glTF wants."""
import json, struct
import numpy as np

_TYPES = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}


def write_glb(path, name, prims, generator="Dead Iron UE Tools/map"):
    """prims: [{"material": {"name", "rgb", "rough", "metal"}, "attributes": {"POSITION": (n,3) array, ...},
    "indices": (m,3) int array}]."""
    bin_ = bytearray()
    views, accs, gl_prims, mats = [], [], [], []

    def add(arr, target, minmax=False):
        arr = np.ascontiguousarray(arr)
        if arr.dtype == np.float64:
            arr = arr.astype(np.float32)
        comp = {np.dtype(np.float32): 5126, np.dtype(np.uint32): 5125, np.dtype(np.uint16): 5123,
                np.dtype(np.uint8): 5121}[arr.dtype]
        data = arr.tobytes()
        while len(bin_) % 4:
            bin_.append(0)
        views.append({"buffer": 0, "byteOffset": len(bin_), "byteLength": len(data), "target": target})
        bin_.extend(data)
        ncomp = 1 if arr.ndim == 1 else arr.shape[1]
        a = {"bufferView": len(views) - 1, "componentType": comp, "count": int(arr.shape[0]), "type": _TYPES[ncomp]}
        if comp == 5121 and target == 34962:
            a["normalized"] = True
        if minmax:
            a["min"] = arr.min(0).astype(float).tolist()
            a["max"] = arr.max(0).astype(float).tolist()
        accs.append(a)
        return len(accs) - 1

    for p in prims:
        m = p.get("material", {})
        rgb = m.get("rgb", [0.5, 0.5, 0.5])
        mats.append({"name": m.get("name", "Default"), "doubleSided": bool(m.get("doubleSided", False)),
                     "pbrMetallicRoughness": {"baseColorFactor": [float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0],
                                              "metallicFactor": float(m.get("metal", 0.0)),
                                              "roughnessFactor": float(m.get("rough", 0.9))}})
        attrs = {}
        for k, v in p["attributes"].items():
            attrs[k] = add(v, 34962, minmax=(k == "POSITION"))
        idx = np.asarray(p["indices"]).reshape(-1)
        idx = idx.astype(np.uint32 if idx.max() > 65535 else np.uint16)
        gl_prims.append({"attributes": attrs, "indices": add(idx, 34963), "material": len(mats) - 1, "mode": 4})
    js = {"asset": {"version": "2.0", "generator": generator}, "scene": 0, "scenes": [{"nodes": [0]}],
          "nodes": [{"name": name, "mesh": 0}], "meshes": [{"name": name, "primitives": gl_prims}], "materials": mats,
          "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(bin_)}]}
    jb = json.dumps(js, separators=(",", ":")).encode()
    jb += b" " * (-len(jb) % 4)
    bin_.extend(b"\0" * (-len(bin_) % 4))
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(jb) + 8 + len(bin_)))
        f.write(struct.pack("<II", len(jb), 0x4E4F534A) + jb)
        f.write(struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


def read_glb(path):
    """(json, bin bytes) of a .glb."""
    b = open(path, "rb").read()
    jl = struct.unpack("<I", b[12:16])[0]
    js = json.loads(b[20:20 + jl])
    return js, b[20 + jl + 8:]


def accessor(js, bin_, i):
    a = js["accessors"][i]
    v = js["bufferViews"][a["bufferView"]]
    dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]]
    n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    arr = np.frombuffer(bin_, dt, a["count"] * n, v["byteOffset"] + a.get("byteOffset", 0))
    return arr.reshape(-1, n) if n > 1 else arr
