#!/usr/bin/env python3
"""Renders a workshop manual's pictures with Blender (the `bpy` module: pip install bpy), from the game's own
part models (Data/Vehicles/<kind>/parts/*.glb, placed at their pivots as vehicle.json has them) and its tool
models (Data/Tools/<id>/<id>_LOD0.glb).

Pictures, all on a transparent ground (the page lays them on its paper):
  hero.png              the whole truck in her own paint
  cover.png             the whole truck as line work only (for the cover)
  ch_<chapter>.png      a chapter's opening photo: her parts in place, in colour
  ex_<chapter>.png      a chapter's drawing: its parts drawn apart (exploded) in line work, numbered
  job_<job>.png         where a job's part is on her: the truck pale, the part in orange
  tool_<id>.png         each tool the book names
  upg_<family>.png      a family of upgrades fitted to her
and callouts.json: where each numbered part of each drawing is on its picture (0..1 across and down).

Usage: python3 Tools/manual/render_manual.py build/manual/scout/data.json build/manual/scout/img [only-prefix]
"""
import json, math, os, sys
import bpy
import mathutils
from bpy_extras.object_utils import world_to_camera_view

V = mathutils.Vector
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PARTS = {}
SAVED = {}


def g2b(p):
    """glTF (x left, y up, z forward) to Blender (z up)."""
    return V((p[0], -p[2], p[1]))


def import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    return [o for o in bpy.data.objects if o not in before]


def load_kind(kind):
    v = json.load(open(f'{REPO}/Data/Vehicles/{kind}/vehicle.json'))
    for p in v['parts']:
        if p.get('instead') or p.get('fuel') == 'diesel' or p.get('addon') and not p.get('upgrade'):
            continue
        new = import_glb(f"{REPO}/Data/Vehicles/{kind}/{p['file']}")
        root = bpy.data.objects.new('P_' + p['id'], None)
        bpy.context.scene.collection.objects.link(root)
        for o in new:
            if o.parent is None:
                o.parent = root
        root.location = g2b(p['pivot'])
        PARTS[p['id']] = dict(root=root, meshes=[o for o in new if o.type == 'MESH'], spec=p)
    for pid, d in PARTS.items():
        for o in d['meshes']:
            SAVED[o.name] = [s.material for s in o.material_slots]
    return v


def mat(name, rgb, rough=0.6, metal=0.0, emit=0.0, holdout=False):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    if holdout:
        for n in list(nt.nodes):
            if n.type != 'OUTPUT_MATERIAL':
                nt.nodes.remove(n)
        h = nt.nodes.new('ShaderNodeHoldout')
        nt.links.new(h.outputs[0], nt.nodes['Material Output'].inputs['Surface'])
        return m
    b = nt.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*rgb, 1)
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    if emit:
        b.inputs['Emission Color'].default_value = (*rgb, 1)
        b.inputs['Emission Strength'].default_value = emit
    return m


def set_mat(pid, m):
    # slot by slot: clearing a mesh's materials would send every face to slot 0
    for o in PARTS[pid]['meshes']:
        if not len(o.data.materials):
            o.data.materials.append(m)
        for i in range(len(o.data.materials)):
            o.data.materials[i] = slot_copy(m, i)


def slot_copy(m, i):
    # A copy of the material per slot index: the cut-away's boolean merges equal slots, which would move every
    # face past the first slot onto the cut colour (whole wings came out red).
    if i == 0:
        return m
    name = f'{m.name}#{i}'
    c = bpy.data.materials.get(name)
    if c is None:
        c = m.copy()
        c.name = name
    return c


def reset_scene():
    for pid, d in PARTS.items():
        d['root'].location = g2b(d['spec']['pivot'])
        show(pid, not d['spec'].get('upgrade'))
        for o in d['meshes']:
            for i, m in enumerate(SAVED.get(o.name, [])):
                if i < len(o.data.materials):
                    o.data.materials[i] = m
    freestyle(False)


def show(pid, on=True):
    PARTS[pid]['root'].hide_render = not on
    for o in PARTS[pid]['meshes']:
        o.hide_render = not on
        o.hide_viewport = not on


def part_of(obj):
    while obj is not None:
        if obj.name.startswith('P_'):
            return obj.name[2:]
        obj = obj.parent
    return None


CUT = {}


def cutaway(tgt, point, width=0.42):
    """A cut-away: a box from just short of the target out past the camera is taken out of everything in the
    way (Blender's boolean), the cut faces in the cut colour, so the part shows inside what is round it."""
    sc = bpy.context.scene
    cam = sc.camera.location.copy()
    d = cam - point
    near = point + d.normalized() * 0.09
    far = cam + d.normalized() * 0.5
    mid, length = (near + far) / 2, (far - near).length
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=mid)
    cutter = bpy.context.active_object
    cutter.name = '_cutter'
    cutter.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
    cutter.scale = (width, width, length)
    cutter.data.materials.append(CUT['mat'])
    cutter.hide_render = True
    cutter.display_type = 'WIRE'
    bpy.context.view_layer.update()
    seg = far - near
    mods = []
    for pid, dd in PARTS.items():
        if pid in tgt or dd['root'].hide_render:
            continue
        for o in dd['meshes']:
            if o.hide_render:
                continue
            mn, mx = V((1e9,) * 3), V((-1e9,) * 3)
            for c in o.bound_box:
                w = o.matrix_world @ V(c)
                mn, mx = V(map(min, mn, w)), V(map(max, mx, w))
            c, r = (mn + mx) / 2, (mx - mn).length / 2
            t = max(0.0, min(1.0, (c - near).dot(seg) / seg.length_squared))
            if (near + seg * t - c).length > r + width:
                continue
            m = o.modifiers.new('_cut', 'BOOLEAN')
            m.operation = 'DIFFERENCE'
            m.object = cutter
            m.solver = 'EXACT'
            try:
                m.material_mode = 'TRANSFER'
            except Exception:
                pass
            mods.append((o, m))
    # A mesh that is not closed can come out of the boolean turned inside out, filling the cut box itself
    # (the view becomes a red tunnel). Such a result reaches outside the part's own bounds: drop that cut.
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    keep = []
    for o, m in mods:
        # bounds of the mesh as built (o.bound_box already includes the cut, so read the original vertices)
        mn, mx = V((1e9,) * 3), V((-1e9,) * 3)
        for v in o.data.vertices:
            w = o.matrix_world @ v.co
            mn, mx = V(map(min, mn, w)), V(map(max, mx, w))
        ev = o.evaluated_get(dg)
        bad = False
        try:
            me = ev.to_mesh()
            mw = o.matrix_world
            for v in me.vertices:
                w = mw @ v.co
                if any(w[i] < mn[i] - 0.01 or w[i] > mx[i] + 0.01 for i in range(3)):
                    bad = True
                    break
            ev.to_mesh_clear()
        except Exception:
            bad = True
        if bad:
            o.modifiers.remove(m)
        else:
            keep.append((o, m))
    return cutter, keep


def uncut(cutter, mods):
    for o, m in mods:
        o.modifiers.remove(m)
    bpy.data.objects.remove(cutter, do_unlink=True)


def clear_view(tgt, point, tries=10):
    """Hides whatever stands between the camera and `point` on the target, as a cut-away."""
    sc = bpy.context.scene
    cam = sc.camera.location
    for _ in range(tries):
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        d = point - cam
        hit, loc, nrm, idx, obj, mtx = sc.ray_cast(dg, cam, d.normalized(), distance=d.length - 0.005)
        if not hit:
            return
        pid = part_of(obj)
        if pid is None or pid in tgt:
            return
        show(pid, False)


def shown():
    return [p for p, d in PARTS.items() if not d['root'].hide_render]


BOX = {}


def bbox(ids):
    if ids == ['_box']:
        return BOX['lo'], BOX['hi']
    bpy.context.view_layer.update()
    mn, mx = V((1e9,) * 3), V((-1e9,) * 3)
    for i in ids:
        for o in PARTS[i]['meshes']:
            for c in o.bound_box:
                w = o.matrix_world @ V(c)
                mn = V(map(min, mn, w))
                mx = V(map(max, mx, w))
    return mn, mx


def centre(pid):
    mn, mx = bbox([pid])
    return (mn + mx) / 2


def setup():
    sc = bpy.context.scene
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
    sc.collection.objects.link(cam)
    sc.camera = cam
    for name, energy, rot in (('key', 3.2, (50, 0, 35)), ('fill', 0.9, (60, 0, -140)), ('rim', 0.6, (110, 0, 160))):
        s = bpy.data.objects.new(name, bpy.data.lights.new(name, 'SUN'))
        s.data.energy = energy
        s.data.angle = 0.25
        s.rotation_euler = tuple(math.radians(a) for a in rot)
        sc.collection.objects.link(s)
    w = bpy.data.worlds.new('w')
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[1].default_value = 1.15
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = 28
    sc.cycles.device = 'CPU'
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = 'Standard'
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    return cam


def aim(ids, direction, res=(1400, 900), lens=50, fill=0.92):
    """Frames the shown parts `ids` from `direction` so they fill the picture."""
    sc = bpy.context.scene
    cam = sc.camera
    sc.render.resolution_x, sc.render.resolution_y = res
    mn, mx = bbox(ids)
    c = (mn + mx) / 2
    d = V(direction).normalized()
    cam.data.type = 'PERSP'
    cam.data.lens = lens
    cam.data.clip_start, cam.data.clip_end = 0.01, 500
    corners = [V((x, y, z)) for x in (mn.x, mx.x) for y in (mn.y, mx.y) for z in (mn.z, mx.z)]
    dist = (mx - mn).length * 1.5 + 0.3
    for _ in range(6):
        cam.location = c + d * dist
        cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
        bpy.context.view_layer.update()
        pts = [world_to_camera_view(sc, cam, p) for p in corners]
        span = max(max(abs(p.x - 0.5) for p in pts) * 2, max(abs(p.y - 0.5) for p in pts) * 2)
        dist *= max(0.4, min(2.5, span / fill))
    cam.location = c + d * dist
    cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.view_layer.update()


def project(pid):
    sc = bpy.context.scene
    p = world_to_camera_view(sc, sc.camera, centre(pid))
    return [round(p.x, 4), round(1 - p.y, 4)]


def freestyle(on, thick=1.3, colour=(0.13, 0.11, 0.09)):
    sc = bpy.context.scene
    sc.render.use_freestyle = on
    if not on:
        return
    sc.render.line_thickness_mode = 'ABSOLUTE'
    sc.render.line_thickness = thick
    fs = sc.view_layers[0].freestyle_settings
    fs.crease_angle = math.radians(135)
    if not len(fs.linesets):
        fs.linesets.new('L')
    ls = fs.linesets[0]
    if ls.linestyle is None:
        ls.linestyle = bpy.data.linestyles.new('LS')
    ls.select_by_visibility = True
    ls.select_by_edge_types = True
    ls.select_silhouette = ls.select_border = ls.select_crease = True
    ls.linestyle.color = colour
    ls.linestyle.thickness = thick


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def depth(pid, base):
    d, cur, seen = 0, pid, set()
    while cur != base and cur in PARTS and cur not in seen:
        seen.add(cur)
        on = [o for o in PARTS[cur]['spec'].get('on', []) if o in PARTS]
        if not on:
            break
        cur, d = on[0], d + 1
    return max(d, 1)


def explode(ids, base, step, axes=(0, 1, 2)):
    mnb, mxb = bbox([base])
    bc, half = (mnb + mxb) / 2, (mxb - mnb) / 2
    moves = {}
    for pid in ids:
        if pid == base:
            continue
        d = centre(pid) - bc
        rel = [abs(d[i]) / max(half[i], 0.05) if i in axes else -1 for i in range(3)]
        a = max(range(3), key=lambda i: rel[i])
        v = V((0, 0, 0))
        v[a] = 1 if d[a] >= 0 else -1
        moves[pid] = v * step * depth(pid, base)
    for pid, m in moves.items():
        PARTS[pid]['root'].location += m


# Chapter pictures: what each shows, from where, and how its drawing comes apart.
FRONT_L_HIGH = (1.0, -1.1, 0.85)
UNDER = (1.0, -1.2, -0.55)
# Each drawing's parts drawn apart by hand (Blender metres: +x her left, +y back, +z up), from the base part.
def _each(ids, off):
    return {i: off for i in ids}


CHAPTER_VIEWS = {
    'engine': dict(base='engine', view=(1.0, -1.0, 0.75), offsets={
        'cylinderHead': (0, 0, 0.28), 'rockerCover': (0, 0, 0.5), 'sump': (0, 0, -0.32), 'sumpPlug': (0, 0.15, -0.55),
        'oilFilter': (0.38, 0, 0), 'oilPump': (-0.38, -0.05, -0.12), 'reliefValve': (-0.5, 0.15, -0.05),
        'rearSeal': (0, 0.4, 0)}),
    'cooling': dict(base='engine', view=(1.3, -0.75, 0.55), extra=['engine'], offsets={
        'radiator': (0, -0.95, 0), 'fan': (0, -0.62, 0), 'fanBelt': (0, -0.42, -0.3), 'waterPump': (0, -0.26, 0),
        'thermostat': (0, -0.2, 0.3), 'hoseTop': (0, -0.6, 0.38), 'hoseBottom': (0.3, -0.6, -0.15)}),
    'fuel': dict(base='engine', view=(0.75, -1.2, 0.75), extra=['engine'], drop=['fuelLine', 'tankGauze'], offsets={
        'carburettor': (0.4, 0, 0.05), 'fuelPump': (0.4, 0, -0.22), 'fuelFilter': (0.35, 0, 0.3),
        'airFilter': (-0.35, 0, 0.35), 'intakeHose': (-0.12, 0, 0.32)}),
    'ignition': dict(base='engine', view=(-1.0, -1.05, 0.8), extra=['engine'], offsets={
        'coil': (0, 0, 0.4), 'distributor': (-0.3, 0, 0), 'condenser': (-0.48, -0.12, -0.12),
        'points': (-0.46, 0, 0.14), 'rotor': (-0.36, 0, 0.26), 'distCap': (-0.3, 0, 0.42),
        **_each(['lead0', 'lead1', 'lead2', 'lead3'], (-0.1, 0, 0.5)),
        **_each(['plug0', 'plug1', 'plug2', 'plug3'], (0, 0, 0.26))}),
    'transmission': dict(base='gearbox', view=(1.25, -0.5, 0.45), extra=['gearbox'], offsets={
        'clutch': (0, -0.3, 0), 'releaseBearing': (0, -0.15, 0.0), 'shaft0': (0, -0.25, -0.28),
        'joint0': (0, -0.55, -0.32), 'shaft1': (0, 0.25, -0.28), 'joint1': (0, 0.55, -0.32)}),
    'axles': dict(base='axle1', view=(1.0, 1.15, 0.5),
                  only=['axle1', 'halfShaft2', 'halfShaft3', 'hub2', 'hub3', 'drum2', 'drum3', 'shoes2', 'shoes3',
                        'spring2', 'spring3', 'shackle2', 'shackle3', 'damper2', 'damper3', 'wheel2', 'wheel3'],
                  offsets={'wheel2': (0.75, 0, 0), 'wheel3': (-0.75, 0, 0), 'drum2': (0.5, 0, 0), 'drum3': (-0.5, 0, 0),
                           'hub2': (0.36, 0, 0), 'hub3': (-0.36, 0, 0), 'shoes2': (0.24, 0, 0), 'shoes3': (-0.24, 0, 0),
                           'halfShaft2': (0.12, 0, -0.18), 'halfShaft3': (-0.12, 0, -0.18),
                           'spring2': (0, 0, 0.3), 'spring3': (0, 0, 0.3), 'shackle2': (0, 0.25, 0.4),
                           'shackle3': (0, 0.25, 0.4), 'damper2': (0, 0, 0.62), 'damper3': (0, 0, 0.62)}),
    'brakes': dict(base='axle0', view=(1.35, -0.75, 0.4),
                   only=['axle0', 'hub0', 'drum0', 'shoes0', 'brakeHose0', 'wheel0'],
                   offsets={'wheel0': (0.8, 0, 0), 'drum0': (0.5, 0, 0), 'hub0': (0.34, 0, 0), 'shoes0': (0.2, 0, 0),
                            'brakeHose0': (0, 0, 0.3)}),
    'steering': dict(base='axle0', view=(0.6, -1.3, 0.8),
                     only=['axle0', 'steeringBox', 'trackRodEnd0', 'trackRodEnd1'],
                     offsets={'steeringBox': (0, -0.15, 0.25), 'trackRodEnd0': (0.2, 0, -0.18),
                              'trackRodEnd1': (-0.2, 0, -0.18)}),
    'electrics': dict(where=True, view=(1.0, -1.15, 0.75)),
    'wheels': dict(base='axle0', view=(1.3, -0.9, 0.35), only=['axle0', 'drum0', 'wheel0'],
                   offsets={'wheel0': (0.55, 0, 0)}),
}
BODY_HIDE = ['lid']


def main(data_path, out_dir, only=''):
    data = json.load(open(data_path))
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    load_kind(data['kind'])
    setup()
    pale = mat('pale', (0.80, 0.79, 0.76), rough=0.9)
    paper = mat('paper', (0.97, 0.96, 0.93), rough=1.0)
    orange = mat('di_orange', (0.95, 0.33, 0.04), rough=0.45, emit=0.9)
    hold = mat('hold', (0, 0, 0), holdout=True)
    CUT['mat'] = mat('di_cut', (0.42, 0.09, 0.06), rough=0.8)
    callouts = {}
    co_path = os.path.join(out_dir, 'callouts.json')
    if os.path.exists(co_path):
        callouts = json.load(open(co_path))
    want = lambda name: name.startswith(only)
    all_own = [p for p, d in PARTS.items() if not d['spec'].get('upgrade')]

    def frame_all():
        return [p for p in all_own if p not in ('fixed',) or True]

    # Hero and cover.
    if want('hero'):
        reset_scene()
        aim(all_own, (1.1, -1.35, 0.55), lens=40)
        render(f'{out_dir}/hero.png')
    if want('cover'):
        reset_scene()
        for p in PARTS:
            set_mat(p, hold)
        freestyle(True, 1.6, (0.86, 0.74, 0.45))
        aim(all_own, (1.25, -1.1, 0.42), lens=55, res=(1400, 1000))
        render(f'{out_dir}/cover.png')
    if want('side'):
        reset_scene()
        for p in PARTS:
            set_mat(p, paper)
        freestyle(True, 1.2)
        aim(all_own, (1, 0, 0.0001), lens=120, res=(1600, 800), fill=0.95)
        render(f'{out_dir}/side.png')

    jobs = data['jobs']
    # Chapters.
    for ch in data['chapters']:
        cid = ch['id']
        cv = CHAPTER_VIEWS.get(cid, {})
        ids = [p for j in ch['jobs'] for p in jobs[j]['parts'] if p in PARTS]
        if want('ch_'):
            reset_scene()
            for p in BODY_HIDE:
                show(p, False)
            under = cid in ('axles', 'brakes', 'steering', 'wheels', 'transmission')
            view, region = (UNDER, ids) if under else ((1.0, -1.1, 0.9), ids + ['engine'])
            below = bpy.data.objects.get('below')
            if below is None:
                below = bpy.data.objects.new('below', bpy.data.lights.new('below', 'SUN'))
                below.rotation_euler = (math.radians(180), 0, 0)
                bpy.context.scene.collection.objects.link(below)
            below.data.energy = 2.2 if under else 0.0
            aim(region, view, res=(1400, 900), lens=40, fill=0.6)
            render(f'{out_dir}/ch_{cid}.png')
            below.data.energy = 0.0
        if want('ex_'):
            reset_scene()
            for p in PARTS:
                set_mat(p, paper)
            freestyle(True, 1.6)
            if cv.get('where'):
                for p in PARTS:
                    if p in ids:
                        set_mat(p, orange)
                aim(all_own, cv['view'], lens=45)
                shown_ids = ids
            else:
                base = cv['base']
                show_ids = cv.get('only') or ([p for p in ids if p not in cv.get('drop', [])] + cv.get('extra', []))
                show_ids = list(dict.fromkeys(show_ids))
                for p in PARTS:
                    show(p, p in show_ids)
                homes = {p: centre(p).copy() for p in show_ids}
                for p, off in cv['offsets'].items():
                    if p in PARTS:
                        PARTS[p]['root'].location += V(off)
                aim(show_ids, cv['view'], lens=50)
                shown_ids = show_ids
            callouts[cid] = {}
            for p in shown_ids:
                pt = project(p)
                if not cv.get('where') and p in homes and (centre(p) - homes[p]).length > 0.02:
                    sc = bpy.context.scene
                    h = world_to_camera_view(sc, sc.camera, homes[p])
                    pt += [round(h.x, 4), round(1 - h.y, 4)]
                callouts[cid][p] = pt
            render(f'{out_dir}/ex_{cid}.png')
            json.dump(callouts, open(co_path, 'w'), indent=1)

    # Jobs: where the part is.
    if only.startswith('job_') or not only:
        below = bpy.data.objects.new('below2', bpy.data.lights.new('below2', 'SUN'))
        below.rotation_euler = (math.radians(180), 0, 0)
        bpy.context.scene.collection.objects.link(below)
        shard = os.environ.get('SHARD', '0/1').split('/')
        bpy.context.scene.cycles.samples = 12
        for k, (jid, j) in enumerate(jobs.items()):
            if k % int(shard[1]) != int(shard[0]):
                continue
            if os.environ.get('JOBS') and jid not in os.environ['JOBS'].split(','):
                continue
            reset_scene()
            for p in PARTS:
                set_mat(p, pale)
            tgt = [p for p in j['parts'] if p in PARTS]
            for p in tgt:
                set_mat(p, orange)
            for p in BODY_HIDE:
                show(p, False)
            focus = tgt[:1]
            tc = centre(focus[0])
            # parts that must come off first and sit close by are left off the picture, as they would be
            for bj in j['before']:
                for p in jobs[bj['job']]['parts']:
                    if p in PARTS and (centre(p) - tc).length < 0.7 and jid != 'engine':
                        show(p, False)
            low = tc.z < 0.6 and not j['bonnet']
            low = tc.z < 0.6 and not j['bonnet']
            side = 1.0 if tc.x > 0.12 else (-1.0 if tc.x < -0.12 else 0.75)
            view = (side * 1.1, -0.9, -0.6) if low else (side * 1.0, -1.0, 1.1)
            below.data.energy = 2.0 if low else 0.0
            freestyle(True, 0.7, (0.35, 0.33, 0.3))
            mn, mx = bbox(focus)
            half = V((0.5, 0.5, 0.4))
            if j['id'] in ('engine', 'gearbox', 'axles', 'springs', 'shafts', 'wheels', 'drums', 'shoes', 'hubs', 'dampers', 'shackles', 'brakeHoses', 'halfShafts'):
                half = V((0.35, 0.35, 0.3))
            lo, hi = V(map(min, mn, tc - half)), V(map(max, mx, tc + half))
            BOX['lo'], BOX['hi'] = lo, hi
            aim(['_box'], view, res=(760, 500), lens=40, fill=1.0)
            cutter, mods = cutaway(tgt, tc)
            for f in focus:
                clear_view(tgt, centre(f))
            render(f'{out_dir}/job_{jid}.png')
            uncut(cutter, mods)

    # Tools.
    if want('tool_'):
        for t in data['tools']:
            path = f"{REPO}/Data/Tools/{t['id']}/{t['id']}_LOD0.glb"
            if not os.path.exists(path):
                continue
            reset_scene()
            for p in PARTS:
                show(p, False)
            new = import_glb(path)
            meshes = [o for o in new if o.type == 'MESH']
            bpy.context.view_layer.update()
            mn, mx = V((1e9,) * 3), V((-1e9,) * 3)
            for o in meshes:
                for c in o.bound_box:
                    w = o.matrix_world @ V(c)
                    mn, mx = V(map(min, mn, w)), V(map(max, mx, w))
            PARTS['_tool'] = dict(root=new[0], meshes=meshes, spec={'pivot': [0, 0, 0]})
            aim(['_tool'], (0.7, -1.0, 0.8), res=(560, 400), lens=60)
            render(f"{out_dir}/tool_{t['id']}.png")
            del PARTS['_tool']
            for o in new:
                bpy.data.objects.remove(o, do_unlink=True)

    # Upgrades, a family at a time: one of each slot fitted.
    if want('upg_'):
        fams = {}
        for u in data['upgrades']:
            fams.setdefault(u['family'], []).append(u)
        for fam, us in fams.items():
            reset_scene()
            slots, fit = set(), []
            for u in us:
                if u['slot'] and u['slot'] in slots or u['id'] not in PARTS:
                    continue
                slots.add(u['slot'])
                fit.append(u['id'])
            for p in all_own:
                set_mat(p, pale)
            for p in fit:
                show(p, True)
                set_mat(p, orange)
            freestyle(True, 0.8, (0.35, 0.33, 0.3))
            aim(all_own + fit, (1.15, -1.3, 0.6), res=(1400, 900), lens=40)
            callouts['upg_' + fam] = {p: project(p) for p in fit}
            render(f'{out_dir}/upg_{fam}.png')
        json.dump(callouts, open(co_path, 'w'), indent=1)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else '')
