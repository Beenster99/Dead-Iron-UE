"""Dead Iron UE's player avatar (Docs/Avatar.md): a man in work clothes, made in Blender from this script
on the Unreal mannequin's bones, so the game poses him in code (Sim/Avatar) and a MetaHuman could be
retargeted onto the same skeleton later.

    python3.11 -m venv .bpy && .bpy/bin/pip install bpy
    .bpy/bin/python Tools/tools/../avatar/blender_avatar.py [--quick] [--no-render]
    blender -b --python Tools/avatar/blender_avatar.py -- [--quick] [--no-render]

The look (the person's rule: not cartoony, no balls at the elbows; simplified at the joints): one smooth
body, human proportions (1.78 m), in a work jacket (the player's colour), canvas trousers, leather
boots with rubber soles, leather work gloves and a knitted hat. The pieces are lofted along the bones as
clothes are cut (a sleeve is one tube from the shoulder to the cuff, a trouser leg one tube from the hip
to the hem), then voxel-remeshed into one closed surface and smoothed, so a joint is never a ball and
never a hinge: where the jacket's hem, a cuff or a collar meets the next piece there is a real step,
as clothes have.

Skinning is computed here, not by Blender's heat weights: each vertex belongs to the piece it came from
(a sleeve, a glove, a boot), only that piece's bones may move it, and their weights fall off with the
distance to each bone's line, so the blend across an elbow or a knee is about 3 cm wide (1 cm in the
fingers). The skeleton is the UE5 mannequin's (root, pelvis, spine_01..05, neck_01..02, head, clavicle,
upperarm, lowerarm, lowerarm_twist_01, hand, the four fingers' metacarpals and three phalanges each, the
thumb's three, thigh, calf, foot, ball) with the same names and parents, in an A pose.

Writes:
  Data/Avatar/worker.glb      the skinned mesh (one material: colour, ORM, normal baked; the jacket's
                              tint mask in the ORM's blue, since nothing on him is metal), LOD0
  Data/Avatar/avatar.json     the bones' rest points in his body frame (cm, x forward, y right, z up,
                              origin on the ground between his feet), his eye, height and triangle count;
                              SimTest/Avatar checks the poses on it
  Data/Avatar/Previews/*.png  renders (not kept in Git)
--quick: the shapes and weights only (no bake, no glb), with a preview.
"""
import json
import math
import os
import sys

import bpy
import bmesh  # (after bpy)
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import toolkit as K  # noqa: E402  (the hand tools' kit: materials, bake, renders)

OUT = os.path.join(ROOT, "Data", "Avatar")
VOXEL = 0.0042        # m: the remesh's cell (a finger is 19 mm across: four and a half cells)
LOD0_TRIS = 26000
TEX = 2048

# ---------------------------------------------------------------------------------------------
# His body frame: cm, f forward, r to his right, u up; Blender: metres, he faces -y, his right is -x.

def B(f, r, u):
    return Vector((-r / 100.0, -f / 100.0, u / 100.0))


def F(v):
    """Blender metres back to the body frame (f, r, u) cm."""
    return (-v.y * 100.0, -v.x * 100.0, v.z * 100.0)


def V(f, r, u):
    return Vector((f, r, u))


def norm(v):
    return v.normalized()


# ---------------------------------------------------------------------------------------------
# The skeleton (UE5 mannequin names), right side; the left mirrors it.

ARM_DIR = norm(V(0.12, 0.72, -0.68))     # A pose: 43 degrees down, a touch forward
UPPER, FORE, PALM = 29.0, 26.0, 9.5
SHOULDER = V(-1.0, 18.0, 143.0)
EYE = V(10.0, 0.0, 168.3)                 # midway between his eyes
HEIGHT = 178.0


def hand_frame(side):
    """At his wrist: d along the hand, n out of the palm (palms face in and down), a across to the thumb."""
    s = 1.0 if side == "r" else -1.0
    d = V(ARM_DIR.x, ARM_DIR.y * s, ARM_DIR.z)
    down = V(0, 0, -1)
    n = norm(down - d * down.dot(d))
    a = norm(d.cross(n))
    if a.x < 0:
        a = -a
    return d, n, a


def skeleton():
    """{name: (parent, head, tail)} in the body frame."""
    bones = {
        "root": (None, V(0, 0, 0), V(0, 0, 12)),
        "pelvis": ("root", V(0, 0, 97), V(-1, 0, 101)),
        "spine_01": ("pelvis", V(-1, 0, 101), V(-1.5, 0, 108)),
        "spine_02": ("spine_01", V(-1.5, 0, 108), V(-1.5, 0, 116)),
        "spine_03": ("spine_02", V(-1.5, 0, 116), V(-1, 0, 125)),
        "spine_04": ("spine_03", V(-1, 0, 125), V(-0.5, 0, 135)),
        "spine_05": ("spine_04", V(-0.5, 0, 135), V(-1, 0, 147)),
        "neck_01": ("spine_05", V(-1, 0, 147), V(0, 0, 152)),
        "neck_02": ("neck_01", V(0, 0, 152), V(1, 0, 157)),
        "head": ("neck_02", V(1, 0, 157), V(1.5, 0, 176)),
    }
    for side in ("r", "l"):
        s = 1.0 if side == "r" else -1.0
        m = lambda v: V(v.x, v.y * s, v.z)  # noqa: E731
        d, n, a = hand_frame(side)
        sh = m(SHOULDER)
        elbow = sh + d * UPPER
        wrist = elbow + d * FORE
        bones["clavicle_" + side] = ("spine_05", m(V(2, 3, 144)), sh)
        bones["upperarm_" + side] = ("clavicle_" + side, sh, elbow)
        bones["lowerarm_" + side] = ("upperarm_" + side, elbow, wrist)
        bones["lowerarm_twist_01_" + side] = ("lowerarm_" + side, elbow + d * 17.0, wrist)
        bones["hand_" + side] = ("lowerarm_" + side, wrist, wrist + d * PALM)
        # The fingers: knuckle across the hand (a), each splayed a little; lengths of a man's hand.
        fingers = {
            "index": (1.25, 3.0, 9.4, (4.2, 2.5, 2.2), 6.0),
            "middle": (0.4, 1.0, 9.9, (4.6, 2.9, 2.3), 1.0),
            "ring": (-0.4, -1.0, 9.5, (4.3, 2.7, 2.2), -4.0),
            "pinky": (-1.2, -2.9, 8.6, (3.4, 2.0, 1.9), -9.0),
        }
        for fname, (base_a, knuckle_a, knuckle_d, lens, splay) in fingers.items():
            mc0 = wrist + d * 1.5 + a * base_a
            kn = wrist + d * knuckle_d + a * knuckle_a + n * 0.2
            bones["%s_metacarpal_%s" % (fname, side)] = ("hand_" + side, mc0, kn)
            ang = math.radians(splay)
            fd = norm(d * math.cos(ang) + a * math.sin(ang))
            p = kn
            parent = "%s_metacarpal_%s" % (fname, side)
            for i, ln in enumerate(lens):
                # A relaxed hand: each joint bent a little towards the palm.
                fd = norm(fd + n * 0.10)
                q = p + fd * ln
                nm = "%s_%02d_%s" % (fname, i + 1, side)
                bones[nm] = (parent, p, q)
                parent, p = nm, q
        t0 = wrist + d * 2.2 + a * 2.2 + n * 1.0
        td = norm(d * 0.55 + a * 0.70 + n * 0.45)
        p, parent = t0, "hand_" + side
        for i, ln in enumerate((4.6, 3.2, 2.8)):
            q = p + td * ln
            nm = "thumb_%02d_%s" % (i + 1, side)
            bones[nm] = (parent, p, q)
            parent, p = nm, q
            td = norm(td + d * 0.12)
        hip = m(V(0, 9.5, 93))
        knee = m(V(1.5, 10.0, 50.5))
        ankle = m(V(-2.5, 10.5, 8.5))
        ball = m(V(12.0, 11.0, 2.5))
        bones["thigh_" + side] = ("pelvis", hip, knee)
        bones["calf_" + side] = ("thigh_" + side, knee, ankle)
        bones["foot_" + side] = ("calf_" + side, ankle, ball)
        bones["ball_" + side] = ("foot_" + side, ball, m(V(19.0, 11.0, 2.5)))
    return bones


# ---------------------------------------------------------------------------------------------
# Lofts: closed tubes through cross-sections (superellipses) along a path.

def loft(name, sections, ref, segs=40, caps=(True, True), cap_rings=4, cap_depth=0.9):
    """sections: [(centre (f,r,u), ra, rb, p[, ra_back])]; ra is along ref (projected onto each ring's
    plane), rb across it, ra_back (if given) along -ref (an egg: a face in front, a skull behind); p the
    superellipse power (2 an ellipse, more boxier). ref: a body-frame vector or a function of the
    section's index. Ends are domed shut over cap_rings rings, cap_depth times the smaller radius deep."""
    sections = [tuple(s) + ((s[1],) if len(s) == 4 else ()) for s in sections]
    bm = bmesh.new()
    pts = [V(*s[0]) for s in sections]
    rings = []

    def frame(i):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == len(pts) - 1:
            t = pts[-1] - pts[-2]
        else:
            t = norm(pts[i + 1] - pts[i]) + norm(pts[i] - pts[i - 1])
        t = norm(t)
        rv = ref(i) if callable(ref) else ref
        x = rv - t * rv.dot(t)
        if x.length < 1e-6:
            x = V(0, 0, 1) - t * t.z
        x = norm(x)
        y = t.cross(x)
        return t, x, y

    def ring(c, x, y, ra, rb, p, rn):
        out = []
        for k in range(segs):
            th = 2 * math.pi * k / segs
            cs, sn = math.cos(th), math.sin(th)
            ex = 2.0 / p
            px = (ra if cs >= 0 else rn) * math.copysign(abs(cs) ** ex, cs)
            py = rb * math.copysign(abs(sn) ** ex, sn)
            out.append(bm.verts.new(B(*(c + x * px + y * py))))
        return out

    for i, (c, ra, rb, p, rn) in enumerate(sections):
        t, x, y = frame(i)
        rings.append(ring(V(*c), x, y, ra, rb, p, rn))
    # Domed caps: rings shrinking round the end, then a point.
    def dome(i, sign):
        c, ra, rb, p, rn = sections[i]
        t, x, y = frame(i)
        depth = min(ra, rb, rn) * cap_depth
        made = []
        for k in range(1, cap_rings + 1):
            ang = (math.pi / 2) * k / (cap_rings + 1)
            sc = math.cos(ang)
            cc = V(*c) + t * (sign * depth * math.sin(ang))
            made.append(ring(cc, x, y, ra * sc, rb * sc, p, rn * sc))
        tip = bm.verts.new(B(*(V(*c) + t * (sign * depth))))
        return made, tip

    def bridge(r0, r1):
        for k in range(segs):
            k2 = (k + 1) % segs
            bm.faces.new((r0[k], r0[k2], r1[k2], r1[k]))

    for i in range(len(rings) - 1):
        bridge(rings[i], rings[i + 1])
    if caps[1]:
        made, tip = dome(len(sections) - 1, 1.0)
        prev = rings[-1]
        for r in made:
            bridge(prev, r)
            prev = r
        for k in range(segs):
            bm.faces.new((prev[k], prev[(k + 1) % segs], tip))
    if caps[0]:
        made, tip = dome(0, -1.0)
        prev = rings[0]
        for r in made:
            bridge(r, prev)
            prev = r
        for k in range(segs):
            bm.faces.new((prev[(k + 1) % segs], prev[k], tip))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return K.link(bpy.data.objects.new(name, me))


def blob(name, c, rf, rr, ru, segs=28):
    """An ellipsoid (nose, ears, brow)."""
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=segs // 2, radius=1.0)
    for v in bm.verts:
        p = v.co
        v.co = B(c[0] + (-p.y) * rf, c[1] + (-p.x) * rr, c[2] + p.z * ru)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return K.link(bpy.data.objects.new(name, me))


FWD, UP = V(1, 0, 0), V(0, 0, 1)


def pieces(bones):
    """Every piece of him: (object, material key, bones that may move it, blend width cm)."""
    out = []
    spine = ["pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05"]

    # The jacket's body: hem at the hip (a little proud of the trousers), chest, shoulders, collar.
    torso = [((0.0, 0, 93.0), 13.6, 18.4, 2.6), ((0.0, 0, 96.0), 13.0, 17.9, 2.6),
             ((-0.5, 0, 104.0), 11.6, 16.2, 2.5), ((0.3, 0, 114.0), 12.0, 16.4, 2.5),
             ((0.8, 0, 125.0), 12.8, 17.2, 2.6), ((0.5, 0, 135.0), 12.4, 18.4, 2.7),
             ((-0.5, 0, 141.5), 10.6, 19.0, 2.8), ((-1.0, 0, 146.0), 8.4, 14.0, 2.4),
             ((-0.8, 0, 149.0), 7.2, 8.6, 2.1)]
    out.append((loft("jacket", torso, FWD, segs=56), "jacket",
                spine + ["neck_01", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r"], 3.5))
    # The collar: a band standing round his neck.
    collar = [((-0.6, 0, 146.5), 7.4, 7.6, 2.0), ((-0.2, 0, 150.5), 7.0, 7.0, 2.0), ((0.2, 0, 152.5), 7.0, 7.0, 2.0)]
    out.append((loft("collar", collar, FWD, segs=40, caps=(True, True)), "jacket", ["spine_05", "neck_01", "neck_02"], 2.5))
    # The trousers' seat and the legs, hip to hem.
    hips = [((-0.3, 0, 84.0), 10.6, 15.0, 2.3), ((-0.3, 0, 91.0), 11.8, 16.6, 2.4), ((-0.5, 0, 99.0), 11.4, 16.0, 2.4)]
    out.append((loft("seat", hips, FWD, segs=48), "trousers", ["pelvis", "spine_01", "thigh_l", "thigh_r"], 4.0))
    for side in ("r", "l"):
        s = 1.0 if side == "r" else -1.0
        hip, knee, ankle = bones["thigh_" + side][1], bones["calf_" + side][1], bones["foot_" + side][1]
        leg = []
        for t, ra, rb in ((-0.06, 9.2, 8.8), (0.0, 9.0, 8.6), (0.25, 8.2, 7.8), (0.55, 7.0, 6.6), (0.82, 6.1, 5.9), (1.0, 5.9, 5.8)):
            leg.append((tuple(hip.lerp(knee, t) + V(0, -0.8 * s * (1 - t), 0)), ra, rb, 2.0))
        for t, ra, rb in ((0.2, 6.1, 5.9), (0.45, 6.3, 6.0), (0.75, 5.9, 5.6), (0.93, 6.0, 5.8)):
            leg.append((tuple(knee.lerp(ankle, t)), ra, rb, 2.0))
        # The hem over the boot.
        leg.append((tuple(knee.lerp(ankle, 1.0) + V(0.5, 0, 2.5)), 6.3, 6.1, 2.0))
        out.append((loft("leg_" + side, leg, FWD, segs=36, caps=(True, True)), "trousers",
                    ["pelvis", "thigh_" + side, "calf_" + side, "foot_" + side], 3.0))
        # The boot: a shaft round the ankle and the foot, toe to heel; its sole is flattened later.
        a = bones["foot_" + side][1]
        shaft = [((a.x + 0.6, a.y, 2.0), 6.4, 5.6, 2.2), ((a.x + 0.3, a.y, 9.0), 5.9, 5.0, 2.2), ((a.x, a.y, 17.5), 5.5, 4.9, 2.1)]
        out.append((loft("bootshaft_" + side, shaft, FWD, segs=32, caps=(True, True)), "boots", ["foot_" + side, "calf_" + side], 3.0))
        y = a.y + 0.3 * s
        foot = [((-8.0, y, 5.0), 5.2, 4.6, 2.3), ((-4.0, y, 5.6), 6.2, 5.2, 2.4), ((2.0, y, 5.4), 6.0, 5.3, 2.5),
                ((8.0, y + 0.3 * s, 4.4), 4.8, 5.4, 2.6), ((14.0, y + 0.6 * s, 3.6), 4.0, 5.2, 2.6),
                ((19.0, y + 0.6 * s, 3.4), 3.4, 4.4, 2.4), ((21.3, y + 0.5 * s, 3.4), 2.6, 3.4, 2.2)]
        out.append((loft("boot_" + side, foot, UP, segs=36), "boots", ["foot_" + side, "ball_" + side], 3.0))

        # The sleeve, shoulder to cuff.
        d, n, a3 = hand_frame(side)
        sh = bones["upperarm_" + side][1]
        sleeve = [((sh + V(1.0, -4.5 * s, 1.0))[:], 6.4, 6.0, 2.0), (sh[:], 6.6, 6.2, 2.0)]
        for t, ra, rb in ((6, 6.0, 5.7), (13, 5.3, 5.1), (22, 4.8, 4.6), (29, 4.6, 4.5), (35, 4.8, 4.5), (44, 4.2, 3.9), (51.5, 4.1, 4.0), (54.0, 4.5, 4.4)):
            sleeve.append(((sh + d * t)[:], ra, rb, 2.0))
        out.append((loft("sleeve_" + side, sleeve, FWD, segs=36, caps=(True, True)), "jacket",
                    ["clavicle_" + side, "upperarm_" + side, "lowerarm_" + side, "lowerarm_twist_01_" + side, "hand_" + side], 3.0))
        # The glove: a cuff inside the sleeve, the back of the hand, the fingers and thumb.
        w = bones["hand_" + side][1]
        glove = [((w - d * 5.0)[:], 3.6, 3.4, 2.0), ((w - d * 0.5)[:], 3.3, 2.5, 2.0), ((w + d * 3.5)[:], 4.1, 1.95, 2.6),
                 ((w + d * 7.2 + n * 0.1)[:], 4.35, 1.65, 2.8), ((w + d * 9.6 + n * 0.25)[:], 4.1, 1.35, 2.6)]
        hb = ["hand_" + side, "lowerarm_twist_01_" + side]
        hb += [k for k in bones if k.endswith("_" + side) and (k.startswith(("index", "middle", "ring", "pinky", "thumb")))]
        out.append((loft("glove_" + side, glove, a3, segs=36), "gloves", hb, 1.2))
        for fname, r0 in (("index", 0.98), ("middle", 1.0), ("ring", 0.95), ("pinky", 0.84)):
            chain = [bones["%s_metacarpal_%s" % (fname, side)][2]]
            for i in range(3):
                chain.append(bones["%s_%02d_%s" % (fname, i + 1, side)][2])
            secs = [((chain[0] - d * 1.2)[:], r0 * 1.0, r0 * 0.92, 2.0)]
            for i, p in enumerate(chain):
                k = 1.0 - 0.1 * i
                secs.append((p[:], r0 * k, r0 * k * 0.9, 2.0))
            out.append((loft("finger_%s_%s" % (fname, side), secs, n, segs=16), "gloves", hb, 1.0))
        tchain = [bones["thumb_01_" + side][1]] + [bones["thumb_%02d_%s" % (i + 1, side)][2] for i in range(3)]
        secs = [((tchain[0] - d * 0.6)[:], 1.7, 1.5, 2.0)] + [(p[:], 1.25 - 0.08 * i, 1.1 - 0.08 * i, 2.0) for i, p in enumerate(tchain)]
        out.append((loft("thumb_" + side, secs, n, segs=16), "gloves", hb, 1.0))
        # His ear.
        out.append((blob("ear_" + side, (-1.2, 7.4 * s, 166.5), 2.5, 1.0, 3.1), "skin", ["head"], 2.0))

    neck = [((-1.4, 0, 144.0), 5.8, 6.0, 2.0), ((-0.6, 0, 151.0), 5.6, 5.7, 2.0), ((0.8, 0, 157.0), 5.9, 5.8, 2.0), ((1.5, 0, 160.0), 6.0, 6.0, 2.0)]
    out.append((loft("neck", neck, FWD, segs=32), "skin", ["spine_05", "neck_01", "neck_02", "head"], 2.5))
    # The head: chin to crown, an egg in plan (the face in front, the skull behind); nose; the hat.
    head = [((5.0, 0, 158.0), 3.6, 3.6, 2.0, 2.8), ((3.3, 0, 159.3), 6.2, 5.6, 2.0, 4.4),
            ((1.0, 0, 161.2), 9.0, 6.8, 2.2, 5.0), ((0.0, 0, 163.8), 10.4, 7.3, 2.3, 7.7),
            ((-0.5, 0, 166.5), 11.0, 7.5, 2.4, 9.0), ((-0.5, 0, 170.0), 10.9, 7.7, 2.4, 9.4),
            ((-0.5, 0, 173.0), 10.0, 7.5, 2.3, 9.2), ((-0.5, 0, 175.5), 8.2, 6.5, 2.2, 8.0),
            ((-0.5, 0, 177.2), 5.0, 4.2, 2.1, 5.0)]
    out.append((loft("head", head, FWD, segs=56, caps=(True, True), cap_depth=0.35), "skin", ["head", "neck_02"], 2.0))
    nose = [((9.4, 0, 169.4), 0.85, 1.05, 2.0), ((11.0, 0, 167.0), 1.1, 1.4, 2.0), ((11.6, 0, 165.7), 1.15, 1.55, 2.0)]
    out.append((loft("nose", nose, UP, segs=20), "skin", ["head"], 2.0))
    # (The hat's rolled brim stands 1.2 cm proud, its crown 0.7 cm over the head.)
    hat = [((-0.5, 0, 171.0), 12.0, 8.9, 2.4, 10.6), ((-0.5, 0, 173.0), 11.9, 8.8, 2.4, 10.5),
           ((-0.5, 0, 173.2), 10.7, 8.2, 2.3, 9.9), ((-0.5, 0, 175.5), 8.9, 7.2, 2.2, 8.7),
           ((-0.5, 0, 177.4), 5.8, 4.9, 2.1, 5.8)]
    out.append((loft("hat", hat, FWD, segs=56, caps=(True, True), cap_depth=0.4), "hat", ["head"], 2.0))
    # Eyes (dark, set into the face under the brow) and brows (standing 2 mm proud).
    for s in (1.0, -1.0):
        out.append((blob("eye_" + ("r" if s > 0 else "l"), (9.2, 3.2 * s, 167.8), 0.9, 1.3, 0.48), "eyes", ["head"], 2.0))
        out.append((blob("brow_" + ("r" if s > 0 else "l"), (9.65, 3.35 * s, 169.35), 1.0, 1.75, 0.34), "brows", ["head"], 2.0))
    # (A man's head is an eighth of his height or a little more: the head pieces scaled up about the jaw.)
    pivot = B(1.0, 0.0, 159.0)
    for ob, *_ in out:
        if ob.name.startswith(("head", "nose", "ear_", "hat", "eye_", "brow_")):
            for v in ob.data.vertices:
                d = v.co - pivot
                v.co = pivot + Vector((d.x * 1.08, d.y * 1.07, d.z * 1.06))
    return [p + (shell_of(p[0].name),) for p in out]


def shell_of(name):
    """The separate closed surfaces he is made of (each remeshed on its own, one cloth each): a glove
    goes into its sleeve and the neck into the collar as on a real man, so where one cloth meets the next
    the line is the clothes' own edge."""
    for pre, sh in (("jacket", "jacket"), ("collar", "jacket"), ("sleeve_", "jacket"), ("seat", "trousers"), ("leg_", "trousers"),
                    ("bootshaft_", "boot_"), ("boot_", "boot_"), ("glove_", "glove_"), ("finger_", "glove_"), ("thumb_", "glove_"),
                    ("head", "head"), ("nose", "head"), ("ear_", "head"), ("neck", "head"), ("hat", "hat"), ("eye_", "eye_"), ("brow_", "brow_")):
        if name.startswith(pre):
            return sh + name[-1] if sh.endswith("_") else sh
    raise ValueError(name)


# Each shell's remesh cell (m) and triangle budget (LOD0 about 26k in all).
SHELLS = {"jacket": (0.0060, 7000), "trousers": (0.0060, 4200), "boot_r": (0.0045, 1300), "boot_l": (0.0045, 1300),
          "glove_r": (0.0034, 2600), "glove_l": (0.0034, 2600), "head": (0.0036, 5200), "hat": (0.0050, 1400),
          "eye_r": (0.0025, 80), "eye_l": (0.0025, 80), "brow_r": (0.0025, 90), "brow_l": (0.0025, 90)}


# ---------------------------------------------------------------------------------------------
# Materials (procedural, baked to one set). Metallic carries the jacket's tint mask (1 on the jacket).

def m_cloth(name, tint, rough, weave, mask=0.0, wear=0.25):
    def fn(n):
        co = n.coord("Object")
        big = n.noise(6.0, 3.0, 0.55, co)
        mid = n.noise(60.0, 3.0, 0.6, co)
        cav = n.cavity(0.02)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.55, 1.0), wear)
        lo = (tint[0] * 0.82, tint[1] * 0.82, tint[2] * 0.82)
        hi = (min(1, tint[0] * 1.12), min(1, tint[1] * 1.12), min(1, tint[2] * 1.12))
        col = n.mix(n.ramp(big, 0.0, 1.0, 0.3, 0.7), lo, hi)
        col = n.mix(n.math("MULTIPLY", n.ramp(mid, 0.0, 1.0, 0.4, 0.8), 0.35), col, (tint[0] * 0.7, tint[1] * 0.7, tint[2] * 0.66))
        col = n.mix(dirt, col, (0.09, 0.075, 0.06))
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", mid, 0.5), 0.1), clamp=True)
        # A twill weave in the normal: two crossed fine stripes.
        sx = n.new("ShaderNodeTexWave", wave_type="BANDS", bands_direction="DIAGONAL")
        sx.inputs["Scale"].default_value = weave
        sx.inputs["Distortion"].default_value = 0.6
        n.link(co, sx.inputs["Vector"])
        h = n.math("ADD", n.math("MULTIPLY", sx.outputs["Fac"], 0.6), n.math("MULTIPLY", mid, 0.4))
        nn = n.bump(h, 0.18, 0.0004)
        return col, r, mask, nn
    return K.MAT(name, fn)


def m_leather(name, tint, rough=0.55, wear=0.4):
    def fn(n):
        co = n.coord("Object")
        grain = n.noise(900.0, 2.0, 0.6, co)
        crease = n.noise(25.0, 6.0, 0.7, co)
        cav = n.cavity(0.012)
        dirt = n.math("MULTIPLY", n.ramp(cav, 1.0, 0.0, 0.55, 1.0), wear)
        col = n.mix(n.ramp(crease, 0.0, 0.5, 0.45, 0.7), tint, (min(1, tint[0] * 1.45), min(1, tint[1] * 1.4), min(1, tint[2] * 1.3)))
        col = n.mix(dirt, col, (0.06, 0.045, 0.03))
        r = n.math("ADD", rough, n.math("MULTIPLY", n.math("SUBTRACT", crease, 0.5), 0.2), clamp=True)
        nn = n.bump(n.math("ADD", n.math("MULTIPLY", grain, 0.5), n.math("MULTIPLY", crease, 0.5)), 0.2, 0.0004)
        return col, r, 0.0, nn
    return K.MAT(name, fn)


def m_skin(name):
    def fn(n):
        co = n.coord("Object")
        blot = n.noise(30.0, 4.0, 0.6, co)
        pores = n.noise(2500.0, 2.0, 0.5, co)
        base = (0.56, 0.38, 0.29)
        col = n.mix(n.ramp(blot, 0.0, 0.35, 0.4, 0.75), base, (0.62, 0.33, 0.27))
        r = n.math("ADD", 0.52, n.math("MULTIPLY", n.math("SUBTRACT", blot, 0.5), 0.12))
        return col, r, 0.0, n.bump(pores, 0.06, 0.0002)
    return K.MAT(name, fn)


def m_knit(name, tint):
    def fn(n):
        co = n.coord("Object")
        rib = n.new("ShaderNodeTexWave", wave_type="BANDS", bands_direction="X")
        rib.inputs["Scale"].default_value = 140.0
        n.link(co, rib.inputs["Vector"])
        fuzz = n.noise(400.0, 3.0, 0.6, co)
        col = n.mix(n.math("MULTIPLY", rib.outputs["Fac"], 0.25), tint, (tint[0] * 0.6, tint[1] * 0.6, tint[2] * 0.6))
        return col, 0.92, 0.0, n.bump(n.math("ADD", rib.outputs["Fac"], n.math("MULTIPLY", fuzz, 0.3)), 0.35, 0.0006)
    return K.MAT(name, fn)


def materials():
    return {
        # The jacket is a pale neutral: Unreal multiplies it by the player's colour where the mask is.
        "jacket": m_cloth("jacket", (0.62, 0.62, 0.60), 0.82, 220.0, mask=1.0, wear=0.3),
        "trousers": m_cloth("trousers", (0.10, 0.11, 0.085), 0.86, 200.0, wear=0.45),
        "boots": m_leather("boots", (0.075, 0.045, 0.025), 0.5, 0.5),
        "sole": K.m_rubber("sole", (0.02, 0.02, 0.02), 0.9),
        "gloves": m_leather("gloves", (0.16, 0.095, 0.05), 0.6, 0.35),
        "skin": m_skin("skin"),
        "eyes": K.m_flat("eyes", (0.045, 0.03, 0.022), 0.55),
        "brows": m_knit("brows", (0.035, 0.025, 0.018)),
        "hat": m_knit("hat", (0.05, 0.055, 0.06)),
    }


# ---------------------------------------------------------------------------------------------
# One body: union, smooth, flatten the soles, decimate.

def build_shell(name, parts, bone_names, mats, bones):
    """One shell: its pieces joined, remeshed, smoothed, decimated to its budget; each vertex skinned by
    the bones of the piece it lies on; each face given its cloth."""
    voxel, budget = SHELLS[name]
    mine = [p for p in parts if p[4] == name]
    ob = K.join([p[0].copy() for p in mine], name)
    rm = ob.modifiers.new("remesh", "REMESH")
    rm.mode = "VOXEL"
    rm.voxel_size = voxel
    K.bake_mods(ob)
    sm = ob.modifiers.new("smooth", "SMOOTH")
    sm.factor = 0.5
    sm.iterations = 3
    K.bake_mods(ob)
    if name.startswith("boot_"):
        for v in ob.data.vertices:   # flat soles on the ground (z 0)
            if v.co.z < 0.004:
                v.co.z = 0.0
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    if tris > budget:
        dec = ob.modifiers.new("dec", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = budget / tris
        dec.use_collapse_triangulate = True
        K.bake_mods(ob)
    for p in ob.data.polygons:
        p.use_smooth = True
    # Which piece each vertex lies on.
    trees = []
    for p in mine:
        bm = bmesh.new()
        bm.from_mesh(p[0].data)
        trees.append(BVHTree.FromBMesh(bm))
        bm.free()
    which = []
    for v in ob.data.vertices:
        best, bi = 1e9, 0
        for i, t in enumerate(trees):
            hit = t.find_nearest(v.co, 0.05)
            if hit[0] is not None and hit[3] < best:
                best, bi = hit[3], i
        which.append(bi)
    # Skin: the piece's bones, falling off with the distance to each bone's line.
    groups = [ob.vertex_groups.new(name=b) for b in bone_names]
    index = {b: i for i, b in enumerate(bone_names)}
    segs = {n: (B(*h), B(*t)) for n, (_, h, t) in bones.items()}
    for vi, v in enumerate(ob.data.vertices):
        _, key, allowed, width, _ = mine[which[vi]]
        d = {b: seg_dist(v.co, *segs[b]) * 100.0 for b in allowed}
        dmin = min(d.values())
        w = {b: math.exp(-(x - dmin) / (width * 0.5)) for b, x in d.items()}
        top = sorted(w.items(), key=lambda kv: -kv[1])[:4]
        tot = sum(x for _, x in top)
        for b, x in top:
            if x / tot > 0.02:
                groups[index[b]].add([vi], x / tot, "REPLACE")
    # Cloth: the shell's own; a boot's sole is the flat underneath.
    ob.data.materials.clear()
    key = mine[0][1]
    ob.data.materials.append(mats[key])
    if name.startswith("boot_"):
        ob.data.materials.append(mats["sole"])
        for p in ob.data.polygons:
            if all(ob.data.vertices[i].co.z < 0.012 for i in p.vertices):
                p.material_index = 1
    return ob


def seg_dist(p, a, b):
    ab = b - a
    t = max(0.0, min(1.0, (p - a).dot(ab) / max(1e-12, ab.dot(ab))))
    return (p - (a + ab * t)).length


def build_body(parts, mats, bones):
    names = list(bones)
    shells = [build_shell(sh, parts, names, mats, bones) for sh in SHELLS]
    # One mesh: the shells' vertex groups share one order, so their weights carry over the join.
    me_groups = names
    body = K.join(shells, "worker")
    for n in me_groups:
        body.vertex_groups.new(name=n)
    return body


def armature(bones):
    arm = bpy.data.armatures.new("Armature")
    ob = K.link(bpy.data.objects.new("Armature", arm))
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    made = {}
    for name, (parent, h, t) in bones.items():
        eb = arm.edit_bones.new(name)
        eb.head = B(*h)
        eb.tail = B(*t)
        eb.use_deform = True
        made[name] = eb
    for name, (parent, h, t) in bones.items():
        if parent:
            made[name].parent = made[parent]
            made[name].use_connect = False
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob


# ---------------------------------------------------------------------------------------------

PREVIEW_JACKET = (0.09, 0.17, 0.32)   # a player's colour, as Unreal tints the jacket


def tint_preview(body, colour):
    """The jacket as the game shows it: base colour times the player's colour where the mask (metallic) is."""
    for m in body.data.materials:
        nt = m.node_tree
        bsdf = [x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"][0]
        col_in, met_in = bsdf.inputs["Base Color"], bsdf.inputs["Metallic"]
        src_c = col_in.links[0].from_socket if col_in.is_linked else None
        src_m = met_in.links[0].from_socket if met_in.is_linked else None
        mask = src_m if src_m is not None else met_in.default_value
        if src_m is None and float(mask) <= 0.0:
            continue
        mul = nt.nodes.new("ShaderNodeMix")
        mul.data_type = "RGBA"
        mul.blend_type = "MULTIPLY"
        fac = [x for x in mul.inputs if x.name == "Factor" and x.type == "VALUE"][0]
        a, b = [x for x in mul.inputs if x.type == "RGBA"][:2]
        if src_m is not None:
            nt.links.new(src_m, fac)
        else:
            fac.default_value = float(mask)
        if src_c is not None:
            nt.links.new(src_c, a)
        else:
            a.default_value = col_in.default_value
        b.default_value = (colour[0] / 0.62, colour[1] / 0.62, colour[2] / 0.62, 1.0)
        out = [x for x in mul.outputs if x.type == "RGBA"][0]
        nt.links.new(out, col_in)
        if met_in.is_linked:
            nt.links.remove(met_in.links[0])
        met_in.default_value = 0.0


def preview(body, path, quick):
    sc = bpy.context.scene
    K.studio(sc, size=(1200, 1400), samples=24 if quick else 64)
    K.light(sc, "AREA", (2.2, -3.0, 2.6), (0, 0, 1.1), 260, size=2.0)
    K.light(sc, "AREA", (-2.5, -1.0, 1.8), (0, 0, 1.1), 90, size=2.0, colour=(0.85, 0.9, 1.0))
    K.light(sc, "AREA", (0.0, 2.5, 2.4), (0, 0, 1.3), 160, size=1.5)
    tint_preview(body, PREVIEW_JACKET)
    floor = bpy.data.meshes.new("floor")
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=4.0)
    bm.to_mesh(floor)
    fl = K.link(bpy.data.objects.new("floor", floor))
    fl.data.materials.append(K.m_flat("floor", (0.12, 0.11, 0.1), 0.8))
    cam = K.camera(sc, (1.6, -4.2, 1.25), (0, 0, 0.92), lens=50)
    for name, loc, tgt, lens in (("front", (1.6, -4.2, 1.25), (0, 0, 0.92), 50), ("back", (-1.8, 4.0, 1.4), (0, 0, 0.92), 50),
                                 ("head", (0.35, -0.95, 1.72), (0, 0, 1.66), 70), ("hand", (-0.80, -0.55, 1.12), (-0.58, -0.07, 1.03), 70)):
        cam.location = loc
        cam.data.lens = lens
        cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = path.replace(".png", "_%s.png" % name)
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(fl)


def main(argv):
    quick = "--quick" in argv
    render = "--no-render" not in argv
    K.reset()
    bones = skeleton()
    parts = pieces(bones)
    mats = materials()
    body = build_body(parts, mats, bones)
    for ob, *_ in parts:
        ob.hide_render = True
        ob.hide_viewport = True
    arm_ob = armature(bones)
    mod = body.modifiers.new("armature", "ARMATURE")
    mod.object = arm_ob
    body.parent = arm_ob
    tris = sum(len(p.vertices) - 2 for p in body.data.polygons)
    zmax = max(v.co.z for v in body.data.vertices) * 100.0
    print("[avatar] %d triangles, %.1f cm tall, %d bones" % (tris, zmax, len(bones)))
    os.makedirs(OUT, exist_ok=True)
    if not quick:
        K.unwrap(body, margin=0.003)
        K.bake_tool(body, TEX, samples=12, margin=8, tool_id="worker")
        for ob, *_ in parts:
            bpy.data.objects.remove(ob)
        K.export_glb([arm_ob, body], os.path.join(OUT, "worker.glb"))
        # (export_glb selects the meshes; the armature goes with its skin.)
        rec = {
            "_note": "Made by Tools/avatar/blender_avatar.py. His body frame: cm, x forward, y to his right, z up, origin on the ground between his feet; A pose. Each bone's head (where it turns) and tail (its child or tip); parent as the UE5 mannequin's.",
            "height": round(zmax, 2),
            "eye": [EYE.x, EYE.y, EYE.z],
            "triangles": tris,
            "bones": [{"name": n, "parent": p, "head": [round(c, 3) for c in h], "tail": [round(c, 3) for c in t]} for n, (p, h, t) in bones.items()],
        }
        with open(os.path.join(OUT, "avatar.json"), "w") as f:
            json.dump(rec, f, indent=1)
            f.write("\n")
    if render:
        os.makedirs(os.path.join(OUT, "Previews"), exist_ok=True)
        preview(body, os.path.join(OUT, "Previews", "worker.png"), quick)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)
