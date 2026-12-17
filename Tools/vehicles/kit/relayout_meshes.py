#!/usr/bin/env python3
"""Move each part's mesh onto a new vehicle's own layout, the way relayout.py moved its data
(Docs/NewVehicles.md N3a). Reads Data/Vehicles/<kind>/layout_plan.json (written by relayout.py): each
part's old pivot, new pivot and group; every vertex goes where its group's map sends it (a whole-truck
mesh, the frame, shell and fixtures, vertex by vertex through the layout's region boxes). Normals and
tangents follow the map's own stretch. The stand-in meshes stay whole and in place while the vehicle's
own model is built over them; finish_vehicle.py then writes their new boxes.

    python3 Tools/vehicles/kit/relayout_meshes.py gunner

Plain numpy on the .glb files (no Blender): positions, normals and tangents rewritten in place.
"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'vehicles', 'rebuild'))
sys.path.insert(0, HERE)
from meshes import read_glb, node_matrix  # noqa: E402
from relayout import Layout, piece  # noqa: E402

_CT = {5126: np.float32}


def map_many(L, P, group=None):
    """Points P (n,3) through one group's map, or each through its own region's."""
    if group is not None:
        return _map_group(L, P, group)
    out = np.empty_like(P)
    gs = np.array([L.region(p) for p in P])
    for g in set(gs):
        m = gs == g
        out[m] = _map_group(L, P[m], g)
    return out


def _map_group(L, P, g):
    G = L.L['groups'][g]
    f, t, s = (np.array(G[k], dtype=float) for k in ('from', 'to', 'scale'))
    out = t + s * (P - f)
    if 'xPiece' in G:
        out[:, 0] = np.sign(P[:, 0] + 1e-12) * np.array([piece(G['xPiece'], abs(x)) for x in P[:, 0]])
    if 'yPiece' in G:
        out[:, 1] = np.array([piece(G['yPiece'], y) for y in P[:, 1]])
    if 'zPiece' in G:
        out[:, 2] = np.array([piece(G['zPiece'], z) for z in P[:, 2]])
    return out


def jacobian(L, A, group, eps=1e-3):
    """The map's stretch at each point A (n,3): J (n,3,3), by central differences."""
    J = np.empty((len(A), 3, 3))
    for i in range(3):
        d = np.zeros(3)
        d[i] = eps
        J[:, :, i] = (map_many(L, A + d, group) - map_many(L, A - d, group)) / (2 * eps)
    return J


def view_of(j, ai):
    a = j['accessors'][ai]
    bv = j['bufferViews'][a['bufferView']]
    nc = {'VEC3': 3, 'VEC4': 4}[a['type']]
    off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    stride = bv.get('byteStride', 0) or 4 * nc
    return off, stride, nc, a['count']


def get(buf, j, ai):
    off, stride, nc, n = view_of(j, ai)
    return np.array([struct.unpack_from('<%df' % nc, buf, off + k * stride) for k in range(n)], dtype=float)


def put(buf, j, ai, X):
    off, stride, nc, n = view_of(j, ai)
    for k in range(n):
        struct.pack_into('<%df' % nc, buf, off + k * stride, *[float(v) for v in X[k]])


def write_glb(path, j, bin_):
    js = json.dumps(j, separators=(',', ':')).encode()
    js += b' ' * ((4 - len(js) % 4) % 4)
    bn = bytes(bin_) + b'\0' * ((4 - len(bin_) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(bn)
    with open(path, 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, total))
        f.write(struct.pack('<I', len(js)) + b'JSON' + js)
        f.write(struct.pack('<I', len(bn)) + b'BIN\0' + bn)


def move_glb(path, L, old, new, group):
    j, bin0 = read_glb(path)
    buf = bytearray(bin0)
    old, new = np.array(old, dtype=float), np.array(new, dtype=float)
    done = set()

    def walk(ni, parent):
        node = j['nodes'][ni]
        M = parent @ node_matrix(node)
        if 'mesh' in node:
            R, T = M[:3, :3], M[:3, 3]
            Ri = np.linalg.inv(R)
            for prim in j['meshes'][node['mesh']]['primitives']:
                at = prim['attributes']
                pa = at['POSITION']
                if pa in done:
                    continue
                done.add(pa)
                P = get(buf, j, pa)
                A = old + (P @ R.T + T)                 # where each vertex is on the truck
                A2 = map_many(L, A, group)
                P2 = (A2 - new - T) @ Ri.T
                put(buf, j, pa, P2)
                j['accessors'][pa]['min'] = [float(v) for v in P2.min(axis=0)]
                j['accessors'][pa]['max'] = [float(v) for v in P2.max(axis=0)]
                if 'NORMAL' in at or 'TANGENT' in at:
                    J = jacobian(L, A, group)
                    if 'NORMAL' in at and at['NORMAL'] not in done:
                        done.add(at['NORMAL'])
                        N = get(buf, j, at['NORMAL']) @ R.T
                        Ji = np.linalg.inv(J)
                        N2 = np.einsum('nji,nj->ni', Ji, N)          # J^-T n
                        N2 /= np.maximum(np.linalg.norm(N2, axis=1, keepdims=True), 1e-9)
                        put(buf, j, at['NORMAL'], N2 @ Ri.T)
                    if 'TANGENT' in at and at['TANGENT'] not in done:
                        done.add(at['TANGENT'])
                        Tg = get(buf, j, at['TANGENT'])
                        t3 = np.einsum('nij,nj->ni', J, Tg[:, :3] @ R.T)
                        t3 /= np.maximum(np.linalg.norm(t3, axis=1, keepdims=True), 1e-9)
                        Tg[:, :3] = t3 @ Ri.T
                        put(buf, j, at['TANGENT'], Tg)
        for c in node.get('children', []):
            walk(c, M)

    scene = j['scenes'][j.get('scene', 0)] if j.get('scenes') else {'nodes': list(range(len(j['nodes'])))}
    for ni in scene['nodes']:
        walk(ni, np.eye(4))
    write_glb(path, j, buf)


def scale_glb(path, k):
    """Every vertex of a .glb k times as far from its origin (normals and tangents keep their way)."""
    j, bin0 = read_glb(path)
    buf = bytearray(bin0)
    done = set()
    for m in j['meshes']:
        for prim in m['primitives']:
            pa = prim['attributes']['POSITION']
            if pa in done:
                continue
            done.add(pa)
            P = get(buf, j, pa) * k
            put(buf, j, pa, P)
            j['accessors'][pa]['min'] = [float(v) for v in P.min(axis=0)]
            j['accessors'][pa]['max'] = [float(v) for v in P.max(axis=0)]
    write_glb(path, j, buf)


def main(kind):
    L = Layout(kind)
    plan = json.load(open(os.path.join(ROOT, 'Data/Vehicles/%s/layout_plan.json' % kind)))
    vdir = os.path.join(ROOT, 'Data/Vehicles/%s' % kind)
    n = 0
    for pid, p in plan['parts'].items():
        f = p.get('file') or 'parts/%s.glb' % (pid[6:] if pid.startswith('lever:') else pid)
        if pid.startswith('lever:') and p.get('file'):
            f = p['file']
        path = os.path.join(vdir, f)
        if not os.path.exists(path):
            continue
        if p.get('rigid'):
            # (A rigid part's mesh is about its pivot: it moves with it whole, shrunk evenly if `rigidScale` says.
            # A wiper's model is also kept by Tools/vehicles/wipers.py, which writes the part from it: that too.)
            if p.get('scale', 1.0) != 1.0:
                scale_glb(path, p['scale'])
                kept = os.path.join(ROOT, 'Data/Vehicles/_wipers/wiper_%s_%s.glb' % (kind, pid[5:]))
                if pid.startswith('wiper') and os.path.exists(kept):
                    scale_glb(kept, p['scale'])
                n += 1
            continue
        move_glb(path, L, p['from'], p['to'], p['group'])
        n += 1
    # (Dead Iron's whole engine, kept for the split's checks, goes with the engine.)
    whole = os.path.join(vdir, 'source', 'engine.glb')
    if os.path.exists(whole) and 'engine' in plan['parts']:
        e = plan['parts']['engine']
        move_glb(whole, L, e['from'], e['to'], 'engine')
        n += 1
    # (Her look-at <kind>_assembled.glb, which some checks look into (Tools/vehicles/check_fuel_trap.py,
    # Tools/radio/place_cab_sets.py): a node per part, named as it, in place on the truck.)
    whole = os.path.join(vdir, '%s_assembled.glb' % kind)
    if os.path.exists(whole):
        move_assembled(whole, L, plan['parts'])
        n += 1
    print('relayout_meshes: %d meshes moved onto the %s layout' % (n, kind))


def move_assembled(path, L, plan):
    """Each node's mesh moved as its part was (by its name; `lever_x` is lever x), anything else by region."""
    j, bin0 = read_glb(path)
    buf = bytearray(bin0)
    done = set()

    def walk(ni, parent):
        node = j['nodes'][ni]
        M = parent @ node_matrix(node)
        if 'mesh' in node:
            name = node.get('name', '')
            p = plan.get(name) or plan.get('lever:' + name[6:] if name.startswith('lever_') else '')
            R, T = M[:3, :3], M[:3, 3]
            Ri = np.linalg.inv(R)
            for prim in j['meshes'][node['mesh']]['primitives']:
                pa = prim['attributes']['POSITION']
                if pa in done:
                    continue
                done.add(pa)
                A = get(buf, j, pa) @ R.T + T
                if p and p.get('rigid'):
                    k = p.get('scale', 1.0)
                    A2 = np.array(p['to']) + k * (A - np.array(p['from']))
                else:
                    A2 = map_many(L, A, p['group'] if p else None)
                P2 = (A2 - T) @ Ri.T
                put(buf, j, pa, P2)
                j['accessors'][pa]['min'] = [float(v) for v in P2.min(axis=0)]
                j['accessors'][pa]['max'] = [float(v) for v in P2.max(axis=0)]
        for c in node.get('children', []):
            walk(c, M)

    for ni in j['scenes'][j.get('scene', 0)]['nodes']:
        walk(ni, np.eye(4))
    write_glb(path, j, buf)


if __name__ == '__main__':
    main(sys.argv[1])
