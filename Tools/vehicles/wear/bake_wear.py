#!/usr/bin/env python3
"""Baked wear maps for every truck part (Docs/Surfaces.md 'Baked wear'; quality plan Q3, 8 Dec 2026: the
person chose "bake wear maps for every part" so paint wears where a real truck's does).

For each part in Data/Vehicles/<kind>/parts/<part>.glb it:
  1. unwraps the part with no overlaps (xatlas) into TEXCOORD_3, the UV channel the workshop's fine work mask
     already reads (Source/DeadIron/Workshop/DIWorkPaint.cpp), so Unreal no longer has to make one: every
     attribute is kept, vertices are only split along the new seams;
  2. bakes Data/Vehicles/<kind>/wear/<part>.png on it (linear RGB, Git LFS):
       R  convex edge: within about 1.2 cm of a hard outside edge or a sheet's open edge (where paint chips
          first, where hands and boots and branches rub)
       G  cavity: within about 3 cm of an inside corner or fold (where dirt, water and rust collect)
       B  0, kept for later bakes
     The texels are about 4.5 a centimetre (at most 2048 a side), padded past every chart's edge.
  3. writes Data/Vehicles/<kind>/wear/wear.json: each part's size, texels and a hash of its glb, so
     --check can say a part was rebuilt since its bake.

    python3 Tools/vehicles/wear/bake_wear.py scout            bake one truck (all its parts)
    python3 Tools/vehicles/wear/bake_wear.py scout --only bonnet,doorL
    python3 Tools/vehicles/wear/bake_wear.py --all             every truck
    python3 Tools/vehicles/wear/bake_wear.py --check [kinds]   every part baked, and baked from the glb it has now

Needs numpy, scipy, Pillow and xatlas (pip install xatlas) to bake; --check needs only numpy. The vehicle rebuild's finish step must run it
after a truck is rebuilt (Docs/VehicleRebuild.md).
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles")
TYPES = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8, 5122: np.int16, 5120: np.int8}
CODES = {np.dtype(v): k for k, v in TYPES.items()}
COMPS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
NAMES = {v: k for k, v in COMPS.items()}

TEXELS_PER_M = 450.0       # about 4.5 a centimetre (Docs/Surfaces.md asks 4)
MIN_RES, MAX_RES = 64, 2048
BIG_M2, BIG_RES = 40.0, 4096  # a part bigger than this (a tracked hull with its links) gets the bigger map
EDGE_M = 0.012             # convex edge wear reaches this far from the edge
CAVITY_M = 0.03            # cavity reaches this far from an inside corner
CREEP_M = 0.12             # B: how far rust creeps in from an edge, seam or corner (rust.hlsl's field leans on it)
SHARP_DEG = 28.0           # a fold sharper than this is an edge (smooth shading across rounder ones)
WELD_M = 0.0002            # positions this close are one (the export splits vertices along hard edges)
PAD = 4                    # texels of padding round each chart
BAKE_VERSION = 2          # 2: B channel (creep)


# ---- glb in and out -------------------------------------------------------------------------------

def read_glb(path):
    raw = open(path, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g = json.loads(raw[20:20 + n])
    rest = raw[20 + n:]
    blen = struct.unpack("<I", rest[0:4])[0]
    return g, bytes(rest[8:8 + blen])


def accessor(g, bin_, i):
    a = g["accessors"][i]
    v = g["bufferViews"][a["bufferView"]]
    c = COMPS[a["type"]]
    dt = TYPES[a["componentType"]]
    stride = v.get("byteStride")
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    if stride and stride != c * np.dtype(dt).itemsize:
        raise RuntimeError("interleaved buffer views aren't handled")
    arr = np.frombuffer(bin_, dtype=dt, count=a["count"] * c, offset=off)
    return (arr.reshape(-1, c) if c > 1 else arr).copy(), a


def write_glb(path, g, arrays):
    """g with its buffers replaced by arrays: [(array, accessor dict without bufferView)], in accessor order."""
    body = bytearray()
    views, accs = [], []
    for arr, meta in arrays:
        while len(body) % 4:
            body.append(0)
        data = np.ascontiguousarray(arr).tobytes()
        views.append({"buffer": 0, "byteOffset": len(body), "byteLength": len(data)})
        body += data
        a = dict(meta)
        a["bufferView"] = len(views) - 1
        a.pop("byteOffset", None)
        accs.append(a)
    while len(body) % 4:
        body.append(0)
    g["bufferViews"] = views
    g["accessors"] = accs
    g["buffers"] = [{"byteLength": len(body)}]
    js = json.dumps(g, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    tmp = path + ".part"
    with open(tmp, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(body)))
        fh.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        fh.write(struct.pack("<II", len(body), 0x004E4942) + bytes(body))
    os.replace(tmp, path)


def meta_for(arr, like=None):
    c = arr.shape[1] if arr.ndim > 1 else 1
    m = {"componentType": CODES[arr.dtype], "count": int(arr.shape[0]), "type": NAMES[c]}
    if like:
        for k in ("normalized",):
            if k in like:
                m[k] = like[k]
    if like and "min" in like and arr.dtype == np.float32:
        m["min"] = [float(x) for x in arr.min(0)] if c > 1 else [float(arr.min())]
        m["max"] = [float(x) for x in arr.max(0)] if c > 1 else [float(arr.max())]
    return m


# ---- the bake -------------------------------------------------------------------------------------

def unwrap(pos, tri):
    """xatlas's unwrap at about TEXELS_PER_M (less if the part would pass MAX_RES), as UVs over a square
    power-of-two texture: (vertex map, triangles, uv 0..1, texture size, area m2)."""
    import xatlas
    area = float(tri_area(pos, tri).sum())
    # (The export splits vertices along every hard edge: unwrapped as they are, a faceted part's every face
    # would be a chart of its own. So the unwrap sees the welded mesh, and the split vertices come back after.)
    wp, wt = welded(pos, tri)

    top = BIG_RES if area > BIG_M2 else MAX_RES

    def gen(tpu, pad=PAD):
        atlas = xatlas.Atlas()
        atlas.add_mesh(wp.astype(np.float32), wt.astype(np.uint32))
        po = xatlas.PackOptions()
        po.padding = pad
        po.bilinear = True
        po.rotate_charts = True
        po.texels_per_unit = tpu
        atlas.generate(xatlas.ChartOptions(), po)
        side = max(atlas.width, atlas.height, 1)
        res = int(np.clip(2 ** np.ceil(np.log2(side)), MIN_RES, top))
        return atlas, side, res

    # (Starting near what fits: a big part's every try is minutes, Thane's hull 3 minutes.)
    tpu = min(TEXELS_PER_M, float(np.sqrt(0.45 * top * top / max(area, 1e-6))))
    atlas, side, res = gen(tpu, pad=PAD if area <= BIG_M2 else 2)
    while atlas.atlas_count > 1 or side > top:
        tpu *= 0.9 * top / side if side > top else 0.8
        if tpu < 20:
            raise RuntimeError("couldn't fit one atlas of %d" % top)
        atlas, side, res = gen(tpu, pad=PAD if area <= BIG_M2 else 2)
    # (Just over a power of two wastes three quarters of the next one: one try at a fifth less density to fit
    # the smaller; many tiny charts' padding often won't shrink, and then the bigger stands.)
    if res > MIN_RES and side <= res / 2 * 1.25:
        a2, s2, r2 = gen(tpu * 0.8 * (res / 2) / side)
        if a2.atlas_count == 1 and s2 <= res / 2:
            atlas, side, res = a2, s2, r2
    w, h = atlas.width, atlas.height
    _, idx_w, uv_w = atlas[0]
    idx_w = idx_w.astype(np.int64).reshape(-1, 3)
    if len(idx_w) != len(tri):
        raise RuntimeError("the unwrap has %d triangles for %d" % (len(idx_w), len(tri)))
    # One vertex for each (original vertex, unwrapped vertex) a corner uses.
    pair = tri.reshape(-1) * (len(uv_w) + 1) + idx_w.reshape(-1)
    uniq, inv = np.unique(pair, return_inverse=True)
    vmap = uniq // (len(uv_w) + 1)
    uv = uv_w[uniq % (len(uv_w) + 1)].astype(np.float32) * np.array([w, h], np.float32) / res
    return vmap.astype(np.int64), inv.reshape(-1, 3).astype(np.int64), uv, res, area


def welded(pos, tri):
    key = np.round(pos / WELD_M).astype(np.int64)
    _, first, weld = np.unique(key, axis=0, return_index=True, return_inverse=True)
    weld = weld.reshape(-1)
    return pos[first], weld[tri]


def tri_area(p, t):
    return 0.5 * np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1)


def sharp_edges(pos, tri):
    """Points along the part's convex edges and its concave folds (metres), from welded positions."""
    key = np.round(pos / WELD_M).astype(np.int64)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    t = weld[tri]
    wp = np.zeros((weld.max() + 1, 3))
    wp[weld] = pos
    fn = np.cross(wp[t[:, 1]] - wp[t[:, 0]], wp[t[:, 2]] - wp[t[:, 0]])
    ln = np.linalg.norm(fn, axis=1)
    ok = ln > 1e-12
    fn[ok] /= ln[ok, None]
    cen = wp[t].mean(1)
    e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
    f = np.tile(np.arange(len(t)), 3)
    es = np.sort(e, 1)
    order = np.lexsort((es[:, 1], es[:, 0]))
    es, f = es[order], f[order]
    same = np.all(es[1:] == es[:-1], axis=1)
    # Pairs of faces sharing an edge (an edge on more than two faces pairs its neighbours in turn).
    a = f[:-1][same]
    b = f[1:][same]
    pe = es[:-1][same]
    cosang = np.einsum("ij,ij->i", fn[a], fn[b])
    sharp = cosang < np.cos(np.radians(SHARP_DEG))
    # Convex when the other face's middle lies behind this face's plane.
    side = np.einsum("ij,ij->i", fn[a], cen[b] - wp[pe[:, 0]])
    convex = sharp & (side < 0)
    concave = sharp & (side > 0)
    # A sheet's open edge (on one face only) wears like an outside edge.
    uniq, counts = np.unique(es, axis=0, return_counts=True)
    open_e = uniq[counts == 1]
    cv = np.concatenate([pe[convex], open_e]) if len(open_e) else pe[convex]
    return along(wp, cv), along(wp, pe[concave])


def along(wp, edges, step=0.002):
    if not len(edges):
        return np.zeros((0, 3))
    p0, p1 = wp[edges[:, 0]], wp[edges[:, 1]]
    n = np.maximum(1, np.ceil(np.linalg.norm(p1 - p0, axis=1) / step).astype(int))
    rep = np.repeat(np.arange(len(edges)), n + 1)
    tt = np.concatenate([np.linspace(0, 1, k + 1) for k in n])
    return p0[rep] + (p1[rep] - p0[rep]) * tt[:, None]


def raster(uv, idx, res):
    """Which triangle covers each texel (-1 none), via Pillow's polygon fill (texel centres)."""
    from PIL import Image, ImageDraw
    im = Image.new("I", (res, res), -1)
    d = ImageDraw.Draw(im)
    px = uv[idx] * res - 0.5
    for i, tr in enumerate(px):
        d.polygon([tuple(tr[0]), tuple(tr[1]), tuple(tr[2])], fill=i, outline=i)
    return np.asarray(im, dtype=np.int64)


def surface_points(uv, idx, pos3, tid, res):
    """The 3D point under each covered texel (barycentric in the triangle that covers it)."""
    ys, xs = np.nonzero(tid >= 0)
    t = tid[ys, xs]
    p = (np.stack([xs, ys], 1) + 0.5) / res
    a, b, c = uv[idx[t, 0]], uv[idx[t, 1]], uv[idx[t, 2]]
    v0, v1, v2 = b - a, c - a, p - a
    d00 = (v0 * v0).sum(1)
    d01 = (v0 * v1).sum(1)
    d11 = (v1 * v1).sum(1)
    d20 = (v2 * v0).sum(1)
    d21 = (v2 * v1).sum(1)
    den = d00 * d11 - d01 * d01
    den[np.abs(den) < 1e-20] = 1e-20
    w1 = np.clip((d11 * d20 - d01 * d21) / den, 0, 1)
    w2 = np.clip((d00 * d21 - d01 * d20) / den, 0, 1)
    w0 = np.clip(1 - w1 - w2, 0, 1)
    pts = pos3[idx[t, 0]] * w0[:, None] + pos3[idx[t, 1]] * w1[:, None] + pos3[idx[t, 2]] * w2[:, None]
    return ys, xs, pts


def falloff(points, edges, reach):
    if not len(edges):
        return np.zeros(len(points))
    from scipy.spatial import cKDTree
    d, _ = cKDTree(edges).query(points, distance_upper_bound=reach * 1.5, workers=-1)
    x = np.clip(d / reach, 0, 1)
    return (1 - x * x * (3 - 2 * x)) * np.isfinite(d)


def dilate(img, mask, n=PAD + 2):
    """Spread charts' edge values into the padding so filtering never pulls in black."""
    img = img.copy()
    m = mask.copy()
    for _ in range(n):
        acc = np.zeros_like(img)
        cnt = np.zeros(m.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            sh = np.roll(np.roll(img * m[..., None], dy, 0), dx, 1)
            sm = np.roll(np.roll(m, dy, 0), dx, 1)
            acc += sh
            cnt += sm
        grow = (~m) & (cnt > 0)
        img[grow] = acc[grow] / cnt[grow, None]
        m = m | grow
    return img


def bake_part(path, out_png, keep_res=None):
    """Unwrap a part into TEXCOORD_3 and bake its wear map. With keep_res (the size it was baked at) and a
    TEXCOORD_3 already on every primitive, only the map is baked again, over the unwrap it has."""
    g, bin_ = read_glb(path)
    if len(g["meshes"]) != 1 or g.get("images"):
        raise RuntimeError("expected one mesh and no images")
    prims = g["meshes"][0]["primitives"]
    # Every primitive's attributes, and the part's whole mesh (positions, triangles) for the unwrap.
    data = []
    allpos, alltri, off = [], [], 0
    for p in prims:
        attrs = {k: accessor(g, bin_, i) for k, i in p["attributes"].items()}
        ind, ia = accessor(g, bin_, p["indices"])
        pos = attrs["POSITION"][0].astype(np.float64)
        data.append((p, attrs, ind.astype(np.int64).reshape(-1, 3), ia))
        allpos.append(pos)
        alltri.append(ind.astype(np.int64).reshape(-1, 3) + off)
        off += len(pos)
    pos = np.concatenate(allpos)
    tri = np.concatenate(alltri)
    if keep_res and all("TEXCOORD_3" in d[1] for d in data):
        uv = np.concatenate([d[1]["TEXCOORD_3"][0] for d in data]).astype(np.float64)
        return bake_map(pos, tri, uv, int(keep_res), out_png, float(tri_area(pos, tri).sum()))
    vmap, idx, uv, res, area = unwrap(pos, tri)
    # Rebuild each primitive on the unwrapped vertices (the new triangles keep the old ones' order).
    arrays = []
    starts = np.cumsum([0] + [len(d[2]) for d in data])
    for k, (p, attrs, ind, ia) in enumerate(data):
        t_new = idx[starts[k]:starts[k + 1]]
        used = np.unique(t_new)
        remap = np.full(len(vmap), -1, np.int64)
        remap[used] = np.arange(len(used))
        src = vmap[used] - (off_of(data, k))
        new_attrs = {}
        for name, (arr, meta) in attrs.items():
            if name == "TEXCOORD_3":
                continue
            new_attrs[name] = (arr[src], meta)
        new_attrs["TEXCOORD_3"] = (uv[used].astype(np.float32), None)
        p["attributes"] = {}
        for name, (arr, meta) in new_attrs.items():
            arrays.append((arr, meta_for(arr, meta)))
            p["attributes"][name] = len(arrays) - 1
        ti = remap[t_new].reshape(-1).astype(np.uint32)
        arrays.append((ti, {"componentType": 5125, "count": int(len(ti)), "type": "SCALAR"}))
        p["indices"] = len(arrays) - 1
    write_glb(path, g, arrays)
    return bake_map(pos[vmap], idx, uv, res, out_png, area)


def bake_map(pos3, idx, uv, res, out_png, area):
    """R edge, G cavity, B creep over a part's TEXCOORD_3 (uv per vertex of pos3, triangles idx)."""
    pos, tri = pos3, idx
    tid = raster(uv, idx, res)
    ys, xs, pts = surface_points(uv, idx, pos3, tid, res)
    convex, concave = sharp_edges(pos, tri)
    img = np.zeros((res, res, 3), np.float32)
    img[ys, xs, 0] = falloff(pts, convex, EDGE_M)
    img[ys, xs, 1] = falloff(pts, concave, CAVITY_M)
    # (Rust starts where water and grime sit and the paint is thinnest: edges, seams and inside corners, and
    # spreads in from there, so a panel's middle stays painted longest: the Scout's spots mid-panel, 8 Dec.)
    both = np.concatenate([a for a in (convex, concave) if len(a)]) if (len(convex) or len(concave)) else convex
    img[ys, xs, 2] = falloff(pts, both, CREEP_M)
    img = dilate(img, tid >= 0)
    from PIL import Image
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").save(out_png, optimize=True)
    cover = float((tid >= 0).mean())
    return {"res": res, "area_m2": round(float(area), 4), "cover": round(cover, 3)}


def off_of(data, k):
    return int(sum(len(d[1]["POSITION"][0]) for d in data[:k]))


def glb_hash(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()[:16]


def baked_from(path, data):
    """True if the glb at path is the wear bake of data (bytes a maker would write there): a maker's --check
    (wipers.py, mirrors.py) compares with this, since the bake adds TEXCOORD_3 after it."""
    if not os.path.exists(path):
        return False
    kind_dir = os.path.dirname(os.path.dirname(os.path.abspath(path)))
    man_path = os.path.join(kind_dir, "wear", "wear.json")
    if not os.path.exists(man_path):
        return False
    m = json.load(open(man_path))["parts"].get(os.path.basename(path)[:-4])
    return bool(m) and m.get("src") == hashlib.sha256(data).hexdigest()[:16] and m.get("glb") == glb_hash(path)


def kinds_all():
    return sorted(k for k in os.listdir(VEH) if os.path.isdir(os.path.join(VEH, k, "parts")))


def bake_kind(kind, only=None):
    parts_dir = os.path.join(VEH, kind, "parts")
    wear_dir = os.path.join(VEH, kind, "wear")
    man_path = os.path.join(wear_dir, "wear.json")
    man = json.load(open(man_path)) if os.path.exists(man_path) else {"version": BAKE_VERSION, "parts": {}}
    names = sorted(f[:-4] for f in os.listdir(parts_dir) if f.endswith(".glb"))
    if only:
        names = [n for n in names if n in only]
    t0 = time.time()
    failed = []
    for n in names:
        glb = os.path.join(parts_dir, n + ".glb")
        try:
            prev = man["parts"].get(n)
            keep = prev["res"] if (prev and prev.get("glb") == glb_hash(glb)) else None
            # (src: the glb as its maker wrote it, before the unwrap: makers' own --checks accept the baked one.)
            src = prev.get("src") if keep else glb_hash(glb)
            info = bake_part(glb, os.path.join(wear_dir, n + ".png"), keep)
            info["src"] = src
        except Exception as e:  # noqa: BLE001 - one part's failure is reported, the rest go on
            print("  %s/%s FAILED: %s" % (kind, n, e))
            failed.append(n)
            continue
        info["glb"] = glb_hash(glb)
        man["parts"][n] = info
        print("  %s/%s %d px, %.2f m2, %.0f%% covered" % (kind, n, info["res"], info["area_m2"], info["cover"] * 100))
    man["version"] = BAKE_VERSION
    os.makedirs(wear_dir, exist_ok=True)
    with open(man_path, "w") as fh:
        json.dump(man, fh, indent=1, sort_keys=True)
    print("%s: %d parts baked in %.0f s%s" % (kind, len(names) - len(failed), time.time() - t0,
                                              "; FAILED: " + ", ".join(failed) if failed else ""))
    return not failed


def check(kinds):
    bad = []
    for kind in kinds:
        parts_dir = os.path.join(VEH, kind, "parts")
        man_path = os.path.join(VEH, kind, "wear", "wear.json")
        if not os.path.exists(man_path):
            bad.append("%s: no wear bake (python3 Tools/vehicles/wear/bake_wear.py %s)" % (kind, kind))
            continue
        man = json.load(open(man_path))
        if man.get("version") != BAKE_VERSION:
            bad.append("%s: baked by version %s, now %d (python3 Tools/vehicles/wear/bake_wear.py %s)" % (
                kind, man.get("version"), BAKE_VERSION, kind))
            continue
        for f in sorted(os.listdir(parts_dir)):
            if not f.endswith(".glb"):
                continue
            n = f[:-4]
            m = man["parts"].get(n)
            if not m:
                bad.append("%s/%s: not baked" % (kind, n))
            elif m["glb"] != glb_hash(os.path.join(parts_dir, f)):
                bad.append("%s/%s: its glb changed since the bake" % (kind, n))
            elif not os.path.exists(os.path.join(VEH, kind, "wear", n + ".png")):
                bad.append("%s/%s: wear map missing" % (kind, n))
    for b in bad:
        print("FAIL", b)
    print("wear bake: %s (%s)" % ("FAIL" if bad else "PASS", ", ".join(kinds)))
    return not bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kinds", nargs="*")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--only", default="")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    kinds = kinds_all() if a.all or (a.check and not a.kinds) else a.kinds
    if a.check:
        return 0 if check(kinds) else 1
    if not kinds:
        ap.error("name a truck, or --all")
    only = set(x for x in a.only.split(",") if x) or None
    ok = all([bake_kind(k, only) for k in kinds])
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
