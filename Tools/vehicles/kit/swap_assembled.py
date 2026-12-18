#!/usr/bin/env python3
"""Put a new vehicle's own part meshes into its look-at <kind>_assembled.glb (Docs/NewVehicles.md N3b).

The stand-in's assembled model was moved onto the new layout by relayout_meshes.py; once a part has its own
model (Tools/vehicles/rebuild/blender/<kind>_body.py writes parts/<id>.glb about the part's pivot), the node
of that name in the assembled model takes the new mesh, placed at the pivot. Its materials are matched by
name (a tag the assembled model lacks is added). Some checks look into the assembled model
(Tools/vehicles/check_fuel_trap.py, Tools/radio/place_cab_sets.py), so it has to show the truck as built.

    python3 Tools/vehicles/kit/swap_assembled.py gunner roof cabSideL ...

Plain numpy/json on the .glb files (no Blender).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'vehicles', 'rebuild'))
sys.path.insert(0, HERE)
from meshes import read_glb  # noqa: E402
from relayout_meshes import write_glb  # noqa: E402


def _pad(b):
    while len(b) % 4:
        b.append(0)


def swap(kind, ids):
    vdir = os.path.join(ROOT, 'Data', 'Vehicles', kind)
    v = json.load(open(os.path.join(vdir, 'vehicle.json')))
    pivots = {p['id']: p['pivot'] for p in v['parts']}
    path = os.path.join(vdir, '%s_assembled.glb' % kind)
    a, abin = read_glb(path)
    buf = bytearray(abin)
    keep_attrs = set(a['meshes'][0]['primitives'][0]['attributes'])
    mat_ix = {m['name']: i for i, m in enumerate(a['materials'])}
    nodes = {n.get('name'): n for n in a['nodes']}
    for pid in ids:
        node = nodes.get(pid)
        if node is None:
            print('swap_assembled: no node %s in %s, left out' % (pid, os.path.basename(path)))
            continue
        p, pbin = read_glb(os.path.join(vdir, 'parts', pid + '.glb'))
        prims = []
        for pm in p['meshes'][0]['primitives']:
            out = {}
            for key, ai in list(pm['attributes'].items()) + [('_ix', pm.get('indices'))]:
                if ai is None or (key != '_ix' and key not in keep_attrs):
                    continue
                acc = dict(p['accessors'][ai])
                bv = dict(p['bufferViews'][acc['bufferView']])
                _pad(buf)
                start = bv.get('byteOffset', 0)
                data = pbin[start:start + bv['byteLength']]
                bv['byteOffset'] = len(buf)
                bv['buffer'] = 0
                buf += data
                a['bufferViews'].append(bv)
                acc['bufferView'] = len(a['bufferViews']) - 1
                a['accessors'].append(acc)
                out[key] = len(a['accessors']) - 1
            prim = {'attributes': {k: i for k, i in out.items() if k != '_ix'}}
            if '_ix' in out:
                prim['indices'] = out['_ix']
            if 'mode' in pm:
                prim['mode'] = pm['mode']
            if 'material' in pm:
                name = p['materials'][pm['material']]['name']
                if name not in mat_ix:
                    a['materials'].append(dict(p['materials'][pm['material']]))
                    mat_ix[name] = len(a['materials']) - 1
                prim['material'] = mat_ix[name]
            prims.append(prim)
        a['meshes'].append({'name': pid, 'primitives': prims})
        node['mesh'] = len(a['meshes']) - 1
        for k in ('rotation', 'scale', 'matrix'):
            node.pop(k, None)
        node['translation'] = [float(c) for c in pivots[pid]]
    # (The old meshes stay in the file unused until the next whole rewrite; drop them so it doesn't grow.)
    used = {n['mesh'] for n in a['nodes'] if 'mesh' in n}
    nbuf = _compact(a, buf, used)
    write_glb(path, a, nbuf)
    print('swap_assembled: %d parts of %s put in %s' % (len(ids), kind, os.path.basename(path)))


def _compact(a, buf, used):
    """Keep only the meshes in use, and only the accessors, views and bytes they need."""
    old_meshes = a['meshes']
    remap_mesh, meshes = {}, []
    for i, m in enumerate(old_meshes):
        if i in used:
            remap_mesh[i] = len(meshes)
            meshes.append(m)
    acc_map, accs, views, nbuf = {}, [], [], bytearray()
    for m in meshes:
        for pr in m['primitives']:
            for key in list(pr['attributes']) + ['_ix']:
                ai = pr.get('indices') if key == '_ix' else pr['attributes'][key]
                if ai is None:
                    continue
                if ai not in acc_map:
                    acc = dict(a['accessors'][ai])
                    bv = dict(a['bufferViews'][acc['bufferView']])
                    _pad(nbuf)
                    s = bv.get('byteOffset', 0)
                    data = buf[s:s + bv['byteLength']]
                    bv['byteOffset'] = len(nbuf)
                    nbuf += data
                    views.append(bv)
                    acc['bufferView'] = len(views) - 1
                    accs.append(acc)
                    acc_map[ai] = len(accs) - 1
                if key == '_ix':
                    pr['indices'] = acc_map[ai]
                else:
                    pr['attributes'][key] = acc_map[ai]
    a['meshes'], a['accessors'], a['bufferViews'] = meshes, accs, views
    for n in a['nodes']:
        if 'mesh' in n:
            n['mesh'] = remap_mesh[n['mesh']]
    _pad(nbuf)
    a['buffers'] = [{'byteLength': len(nbuf)}]
    return nbuf


if __name__ == '__main__':
    swap(sys.argv[1], sys.argv[2:])
