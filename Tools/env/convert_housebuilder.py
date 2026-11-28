#!/usr/bin/env python3
"""Brings FredDibnah's models (Beenster99/HouseBuilder, a Godot game) into Dead Iron UE in a form
Unreal imports cleanly, with their masses for Chaos.

    python3 Tools/env/convert_housebuilder.py --housebuilder ../HouseBuilder
    python3 Tools/env/convert_housebuilder.py --housebuilder ../HouseBuilder farm. animal.   # just these ids

Reads HouseBuilder's modules/assets/internal/{manifest.json, materials.json, models/, textures/}
(written there by its own tools/assets/build.py, a copy of which is in Tools/env/housebuilder/) and
writes, for every id Data/Env/FredDibnah/selection.json picks:

  Data/Env/FredDibnah/Models/<category>/<id>.glb
      One mesh, SM_<id with _ for .>, one primitive per material slot, every build stage merged.
      HouseBuilder's glbs are one node per stage and slot, with positions and normals only: Godot
      textures them triplanar in the model's space. Here each triangle gets box-projected UVs in
      metres (the axis it faces most), so one texture sample does what Godot's three did and the
      texture stays put on a prop that moves or falls. Materials are named by slot and carry the
      slot's colour, roughness and metal, so even a bare import looks right.
  Data/Env/FredDibnah/Textures/<pattern>_a.png, _n.png
      The seamless detail and normal maps the slots' patterns use (HouseBuilder tools/assets/textures.py).
  Data/Env/FredDibnah/materials.json
      The slots the selection uses: linear rgb, alpha, rough, metal, glow, pattern, size (metres per tile).
  Data/Env/FredDibnah/env_props.json
      Every model: label, file, size, triangles, mass (kg, with Data/Env/FredDibnah/mass_overrides.json
      applied), its pieces' masses, how it goes into Chaos, Nanite or not, and its slots.
  Data/Env/FredDibnah/zfight_report.json
      Any two faces of one model that lie in one plane, face the same way and overlap (they would
      flicker). HouseBuilder's build.py already stands such faces off (its settle()); a few slip through,
      so settle() here does the same again: the smaller flat patch of the pair moves off along its
      normal by 4 mm (then 7, 11, 16) until nothing fights. What is left after that is listed, and
      the exit code is 1.

Axes: glTF's, which Unreal's importer turns into its own (Y up becomes Z up, metres become cm).
Plain Python 3 and numpy, no Blender.
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import struct
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Env", "FredDibnah")

# Chaos classes: 'static' never moves (walls, buildings, trees, heavy plant); 'dynamic' simulates
# from the start (props a truck or a player can shove); 'heavy' is a body that could simulate but
# starts asleep as static until something big hits it (parked vehicles, plant, big tanks).
STATIC_PREFIXES = (
    "context.", "structure.frame.", "structure.assembly.", "bridge.", "earthworks.", "energy.", "road.",
    "landscape.tree.", "landscape.hedge.", "landscape.rock.scar_", "landscape.rock.scree_",
    "boundary.dry_stone.", "boundary.stone_wall.", "boundary.post", "boundary.chainlink.", "boundary.mesh.",
    "boundary.yard.", "boundary.gate.",
    "farm.store.", "demolition.heap.", "demolition.bin.", "farm.yard.heap_", "industrial.handling.gantry_crane",
    "industrial.handling.jib_crane", "industrial.handling.weighbridge", "industrial.process.chimney_stack",
    "industrial.process.grain_silo", "industrial.process.pipe_rack", "industrial.process.bund",
    "industrial.process.cooling_tower", "water.", "plant.cabin.",
)
HEAVY_PREFIXES = ("vehicle.", "plant.earthmoving.", "plant.excavator.", "plant.truck.", "plant.small.")
DYNAMIC_MAX_KG = 3000.0     # anything heavier that isn't listed above starts as 'heavy'


# --- glb in -------------------------------------------------------------------------------------

COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    b = open(path, "rb").read()
    magic, _, length = struct.unpack("<III", b[:12])
    if magic != 0x46546C67:
        raise ValueError(path + ": not a glb")
    off, js, bin_ = 12, None, b""
    while off < length:
        clen, ctype = struct.unpack("<II", b[off:off + 8])
        chunk = b[off + 8:off + 8 + clen]
        if ctype == 0x4E4F534A:
            js = json.loads(chunk)
        elif ctype == 0x004E4942:
            bin_ = chunk
        off += 8 + clen
    return js, bin_


def accessor(js, bin_, i):
    a = js["accessors"][i]
    n, k, dt = a["count"], NCOMP[a["type"]], COMP[a["componentType"]]
    if "bufferView" not in a:
        return np.zeros((n, k), dt)
    bv = js["bufferViews"][a["bufferView"]]
    start = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    item = np.dtype(dt).itemsize * k
    stride = bv.get("byteStride", item)
    if stride == item:
        arr = np.frombuffer(bin_, dt, n * k, start).reshape(n, k)
    else:
        raw = np.frombuffer(bin_, np.uint8, stride * (n - 1) + item, start)
        arr = np.lib.stride_tricks.as_strided(raw, (n, item), (stride, 1)).copy().view(dt).reshape(n, k)
    if a.get("normalized"):
        arr = arr.astype(np.float32) / np.iinfo(dt).max
    return arr


def node_matrix(n):
    if "matrix" in n:
        return np.array(n["matrix"], np.float64).reshape(4, 4).T
    t = np.array(n.get("translation", [0, 0, 0]), np.float64)
    x, y, z, w = n.get("rotation", [0, 0, 0, 1])
    s = np.array(n.get("scale", [1, 1, 1]), np.float64)
    r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    m = np.eye(4)
    m[:3, :3] = r * s
    m[:3, 3] = t
    return m


def triangles_by_slot(path):
    """{slot: (positions (n,3), normals (n,3), indices (m,3))} in model space, every node merged."""
    js, bin_ = read_glb(path)
    mats = [m.get("name", "mat%d" % i) for i, m in enumerate(js.get("materials", []))]
    out = {}
    scene = js["scenes"][js.get("scene", 0)]
    stack = [(i, np.eye(4)) for i in scene["nodes"]]
    while stack:
        ni, parent = stack.pop()
        node = js["nodes"][ni]
        world = parent @ node_matrix(node)
        for c in node.get("children", []):
            stack.append((c, world))
        if "mesh" not in node:
            continue
        nm = np.linalg.inv(world[:3, :3]).T
        for prim in js["meshes"][node["mesh"]]["primitives"]:
            if prim.get("mode", 4) != 4:
                continue
            attrs = prim["attributes"]
            pos = accessor(js, bin_, attrs["POSITION"]).astype(np.float64)
            pos = pos @ world[:3, :3].T + world[:3, 3]
            if "NORMAL" in attrs:
                nrm = accessor(js, bin_, attrs["NORMAL"]).astype(np.float64) @ nm.T
                nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
            else:
                nrm = np.zeros_like(pos)
            idx = accessor(js, bin_, prim["indices"]).reshape(-1).astype(np.int64) if "indices" in prim \
                else np.arange(len(pos), dtype=np.int64)
            idx = idx.reshape(-1, 3)
            if np.linalg.det(world[:3, :3]) < 0:
                idx = idx[:, ::-1]
            slot = mats[prim["material"]] if "material" in prim else "default"
            if slot in out:
                p0, n0, i0 = out[slot]
                out[slot] = (np.vstack([p0, pos]), np.vstack([n0, nrm]), np.vstack([i0, idx + len(p0)]))
            else:
                out[slot] = (pos, nrm, idx)
    return out


# --- UVs ----------------------------------------------------------------------------------------

def box_uv(pos, nrm, idx):
    """Unwelds, gives each triangle UVs in metres projected along the axis its face looks down most
    (mirrored so the texture reads the right way round from outside), then welds equal corners back."""
    tri = pos[idx]                                   # (m,3,3)
    fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    ax = np.argmax(np.abs(fn), axis=1)
    sg = np.sign(fn[np.arange(len(fn)), ax])
    sg[sg == 0] = 1
    p = tri.reshape(-1, 3)
    a = np.repeat(ax, 3)
    s = np.repeat(sg, 3)
    u = np.where(a == 0, -s * p[:, 2], np.where(a == 1, p[:, 0], s * p[:, 0]))
    v = np.where(a == 0, p[:, 1], np.where(a == 1, -s * p[:, 2], p[:, 1]))
    uv = np.stack([u, -v], axis=1)                   # glTF's v runs down the image
    n = nrm[idx].reshape(-1, 3)
    key = np.hstack([np.round(p, 5), np.round(n, 4), np.round(uv, 5)])
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return p[first], n[first], uv[first], inv.reshape(-1).reshape(-1, 3)


# --- z-fighting ---------------------------------------------------------------------------------

PLANE_TOL = 0.0003      # m: faces closer than this to one plane can't be told apart by the depth buffer
MIN_AREA = 1e-6         # m^2: overlaps smaller than a square millimetre don't show


def _clip(poly, a, b):
    """Sutherland-Hodgman: the part of poly left of edge a->b (2D, counter-clockwise)."""
    out = []
    n = len(poly)
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        sp = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        sq = (b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0])
        if sp >= 0:
            out.append(p)
        if (sp >= 0) != (sq >= 0):
            t = sp / (sp - sq)
            out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
    return out


def _area(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
                     for i in range(len(poly))) if len(poly) >= 3 else 0.0


def _ccw(t):
    return t if _area(t) >= 0 else t[::-1]


def zfights(slots):
    """[(slot a, slot b, overlap m^2, centre)] for coplanar same-facing overlapping faces in different slots."""
    faces = []
    for slot, (pos, _, idx) in slots.items():
        tri = pos[idx]
        fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        ar = np.linalg.norm(fn, axis=1)
        ok = ar > 2 * MIN_AREA
        tri, fn, ar = tri[ok], fn[ok], ar[ok]
        n = fn / ar[:, None]
        d = np.einsum("ij,ij->i", n, tri[:, 0])
        for t, nn, dd in zip(tri, n, d):
            faces.append((slot, t, nn, dd))
    buckets = {}
    for i, (_, _, n, d) in enumerate(faces):
        buckets.setdefault((tuple(np.round(n * 50).astype(int)), int(math.floor(d / PLANE_TOL))), []).append(i)
    found = []
    seen = set()
    for (nk, dk), members in buckets.items():
        cand = []
        for dq in (dk - 1, dk, dk + 1):
            cand += buckets.get((nk, dq), [])
        for i in members:
            si, ti, ni, di = faces[i]
            drop = int(np.argmax(np.abs(ni)))
            keep = [k for k in range(3) if k != drop]
            a2 = _ccw([tuple(p[keep]) for p in ti])
            lo_i, hi_i = ti.min(0), ti.max(0)
            for j in cand:
                if j <= i or (i, j) in seen:
                    continue
                sj, tj, nj, dj = faces[j]
                if sj == si or abs(dj - di) > PLANE_TOL or float(ni @ nj) < 0.999:
                    continue
                if np.any(tj.min(0) > hi_i + PLANE_TOL) or np.any(tj.max(0) < lo_i - PLANE_TOL):
                    continue
                seen.add((i, j))
                poly = a2
                b2 = _ccw([tuple(p[keep]) for p in tj])
                for k in range(3):
                    poly = _clip(poly, b2[k], b2[(k + 1) % 3])
                    if not poly:
                        break
                ov = abs(_area(poly)) / max(abs(ni[drop]), 1e-6)
                if ov > MIN_AREA:
                    found.append((si, sj, ov, ((ti.mean(0) + tj.mean(0)) / 2).round(3).tolist(), ni, di))
    return found


STAND_OFF = (0.004, 0.007, 0.011, 0.016)     # m, tried in turn, as HouseBuilder's settle() does


def _patch(slots, slot, n, d):
    """Indices of slot's vertices on faces in plane (n, d), and that flat patch's area."""
    pos, _, idx = slots[slot]
    tri = pos[idx]
    fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    ar = np.linalg.norm(fn, axis=1)
    nn = fn / np.maximum(ar, 1e-12)[:, None]
    on = (nn @ n > 0.999) & (np.abs(np.einsum("ij,j->i", tri[:, 0], n) - d) < PLANE_TOL * 2)
    return np.unique(idx[on]), float(ar[on].sum() / 2)


def settle(slots):
    """Stands the smaller flat patch of each fighting pair off along its normal until nothing fights
    (or the steps run out). Returns (patches moved, fights left)."""
    moved = 0
    for step in STAND_OFF:
        f = zfights(slots)
        if not f:
            return moved, []
        done = set()
        for a, b, _, _, n, d in f:
            va, aa = _patch(slots, a, n, d)
            vb, ab = _patch(slots, b, n, d)
            slot, verts = (a, va) if aa <= ab else (b, vb)
            key = (slot, tuple(np.round(n, 3)), round(d, 4))
            if key in done:
                continue
            done.add(key)
            slots[slot][0][verts] += n * step
            moved += 1
    return moved, zfights(slots)


# --- glb out ------------------------------------------------------------------------------------

def write_glb(path, mesh_name, prims, materials):
    """prims: [(slot, pos, nrm, uv, idx)]; materials: {slot: spec from HouseBuilder's materials.json}."""
    bin_ = bytearray()
    views, accs, gl_prims, gl_mats = [], [], [], []

    def add(arr, target, comp, typ, minmax=False):
        data = np.ascontiguousarray(arr).tobytes()
        while len(bin_) % 4:
            bin_.append(0)
        views.append({"buffer": 0, "byteOffset": len(bin_), "byteLength": len(data), "target": target})
        bin_.extend(data)
        a = {"bufferView": len(views) - 1, "componentType": comp, "count": int(arr.shape[0]), "type": typ}
        if minmax:
            a["min"] = arr.min(0).astype(float).tolist()
            a["max"] = arr.max(0).astype(float).tolist()
        accs.append(a)
        return len(accs) - 1

    for slot, pos, nrm, uv, idx in prims:
        spec = materials.get(slot, {})
        rgb = spec.get("rgb", [0.5, 0.5, 0.5])
        alpha = float(spec.get("alpha", 1.0))
        m = {"name": slot, "pbrMetallicRoughness": {
            "baseColorFactor": [float(rgb[0]), float(rgb[1]), float(rgb[2]), alpha],
            "metallicFactor": float(spec.get("metal", 0.0)), "roughnessFactor": float(spec.get("rough", 0.8))},
            "doubleSided": False}
        if alpha < 1.0:
            m["alphaMode"] = "BLEND"
        if spec.get("glow"):
            m["emissiveFactor"] = [float(c) for c in rgb]
        gl_mats.append(m)
        big = len(pos) > 65535
        gl_prims.append({
            "attributes": {
                "POSITION": add(pos.astype(np.float32), 34962, 5126, "VEC3", True),
                "NORMAL": add(nrm.astype(np.float32), 34962, 5126, "VEC3"),
                "TEXCOORD_0": add(uv.astype(np.float32), 34962, 5126, "VEC2"),
            },
            "indices": add(idx.reshape(-1).astype(np.uint32 if big else np.uint16), 34963, 5125 if big else 5123, "SCALAR"),
            "material": len(gl_mats) - 1, "mode": 4})
    js = {"asset": {"version": "2.0", "generator": "Dead Iron UE Tools/env/convert_housebuilder.py"},
          "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": mesh_name, "mesh": 0}],
          "meshes": [{"name": mesh_name, "primitives": gl_prims}], "materials": gl_mats,
          "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(bin_)}]}
    jb = json.dumps(js, separators=(",", ":")).encode()
    jb += b" " * (-len(jb) % 4)
    bin_.extend(b"\0" * (-len(bin_) % 4))
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(jb) + 8 + len(bin_)))
        f.write(struct.pack("<II", len(jb), 0x4E4F534A) + jb)
        f.write(struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


# --- the whole job ------------------------------------------------------------------------------

def physics_class(aid, mass):
    if aid.startswith(STATIC_PREFIXES):
        return "static"
    if aid.startswith(HEAVY_PREFIXES):
        return "heavy"
    return "dynamic" if mass <= DYNAMIC_MAX_KG else "heavy"


def corrected_mass(aid, entry, overrides):
    best = max((p for p in overrides if aid.startswith(p)), key=len, default=None)
    if best is None:
        return float(entry["mass"]), None
    o = overrides[best]
    if "kg" in o:
        return float(o["kg"]), best
    (x0, y0, z0), (x1, y1, z1) = entry["aabb"]
    return round(float(o["kg_per_m3_of_box"]) * (x1 - x0) * (y1 - y0) * (z1 - z0), 1), best


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--housebuilder", required=True, help="a checkout of Beenster99/HouseBuilder")
    ap.add_argument("only", nargs="*", help="id prefixes to redo (default: the whole selection)")
    args = ap.parse_args()
    src = os.path.join(os.path.abspath(args.housebuilder), "modules", "assets", "internal")
    manifest = json.load(open(os.path.join(src, "manifest.json")))
    mats_all = json.load(open(os.path.join(src, "materials.json")))
    sel = json.load(open(os.path.join(OUT, "selection.json")))
    overrides = json.load(open(os.path.join(OUT, "mass_overrides.json")))["overrides"]
    ids = sorted(k for k in manifest if any(k.startswith(p) for p in sel["include"])
                 and not any(k.startswith(p) for p in sel["exclude"]))
    redo = [k for k in ids if not args.only or any(k.startswith(p) for p in args.only)]

    props_path = os.path.join(OUT, "env_props.json")
    props = json.load(open(props_path))["props"] if args.only and os.path.exists(props_path) else {}
    report_path = os.path.join(OUT, "zfight_report.json")
    fights = json.load(open(report_path))["fights"] if args.only and os.path.exists(report_path) else {}
    for k in list(props):
        if k not in ids:
            del props[k]
    for k in list(fights):
        if k not in ids or k in redo:
            del fights[k]

    settled = {}
    for n, aid in enumerate(redo):
        e = manifest[aid]
        slots = triangles_by_slot(os.path.join(src, e["file"]))
        moved, f = settle(slots)
        if moved:
            settled[aid] = moved
        if f:
            fights[aid] = [{"a": a, "b": b, "overlap_mm2": round(ov * 1e6, 2), "at_m": c} for a, b, ov, c, _, _ in f[:20]]
        prims, tris = [], 0
        for slot in sorted(slots):
            pos, nrm, idx = slots[slot]
            p, nn, uv, ii = box_uv(pos, nrm, idx)
            prims.append((slot, p, nn, uv, ii))
            tris += len(ii)
        rel = os.path.join("Models", e["category"], aid + ".glb")
        os.makedirs(os.path.dirname(os.path.join(OUT, rel)), exist_ok=True)
        write_glb(os.path.join(OUT, rel), "SM_" + aid.replace(".", "_"), prims, mats_all)
        mass, rule = corrected_mass(aid, e, overrides)
        scale = mass / e["mass"] if e["mass"] > 0 else 1.0
        (x0, y0, z0), (x1, y1, z1) = e["aabb"]
        translucent = any(float(mats_all.get(s, {}).get("alpha", 1.0)) < 1.0 for s in slots)
        props[aid] = {
            "label": e["label"], "category": e["category"], "file": "Data/Env/FredDibnah/" + rel.replace(os.sep, "/"),
            "asset": "SM_" + aid.replace(".", "_"),
            "size_m": [round(x1 - x0, 3), round(y1 - y0, 3), round(z1 - z0, 3)],
            "aabb_m": e["aabb"], "tris": tris,
            "mass_kg": round(mass, 2), "mass_manifest_kg": e["mass"], "mass_rule": rule,
            "pieces": [{"stage": p["stage"], "slot": p["slot"], "mass_kg": round(p["mass"] * scale, 3)} for p in e["pieces"]],
            "physics": physics_class(aid, mass),
            "nanite": not translucent,
            "slots": sorted(slots), "tags": e.get("tags", []), "sockets": e.get("sockets", {}),
        }
        if (n + 1) % 50 == 0:
            print("  %d / %d" % (n + 1, len(redo)))

    used = sorted({s for p in props.values() for s in p["slots"]})
    json.dump({k: mats_all[k] for k in used if k in mats_all}, open(os.path.join(OUT, "materials.json"), "w"), indent=1, sort_keys=True)
    patterns = sorted({mats_all[s]["pattern"] for s in used if mats_all.get(s, {}).get("pattern")})
    tex_out = os.path.join(OUT, "Textures")
    os.makedirs(tex_out, exist_ok=True)
    for pat in patterns:
        for suf in ("_a", "_n"):
            f = os.path.join(src, "textures", pat + suf + ".png")
            if os.path.exists(f):
                shutil.copyfile(f, os.path.join(tex_out, pat + suf + ".png"))
            else:
                print("missing texture " + f)
    json.dump({"about": "Written by Tools/env/convert_housebuilder.py from Beenster99/HouseBuilder's manifest. "
                        "Axes and aabb_m/size_m are glTF's (x, y up, z), metres. physics: static | dynamic | heavy "
                        "(could simulate, starts asleep). mass_kg is what Chaos should use; mass_manifest_kg is FredDibnah's own figure.",
               "props": dict(sorted(props.items()))}, open(props_path, "w"), indent=1)
    json.dump({"about": "Coplanar, same-facing, overlapping faces in different slots of one model (z-fighting). Empty is good.",
               "fights": dict(sorted(fights.items()))}, open(report_path, "w"), indent=1)
    # Derived models (the estate's empty start barn) come from the full ones: rebuild them too.
    subprocess.call([sys.executable, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                  "shed", "make_empty_barn.py")])
    by = {}
    for p in props.values():
        by[p["physics"]] = by.get(p["physics"], 0) + 1
    for k, v in sorted(settled.items()):
        print("  stood off %d flat patch(es) in %s" % (v, k))
    print("%d models (%s), %d slots, %d patterns; z-fighting left in %d" % (len(props), by, len(used), len(patterns), len(fights)))
    for k, v in sorted(fights.items()):
        print("  z-fight %s: %s" % (k, "; ".join("%s/%s %.1f mm2" % (x["a"], x["b"], x["overlap_mm2"]) for x in v[:3])))
    return 1 if fights else 0


if __name__ == "__main__":
    sys.exit(main())
