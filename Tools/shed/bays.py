"""The shed floor's painted bays and the inspection pit, worked out from Data/Shed/layout.json (plain Python,
no Unreal): what Tools/shed/make_layout.py checks and writes into placed.json, what Tools/shed/ue_shed.py
builds, and the hole Tools/map/make_terrain.py leaves in the estate's ground under the pit (Docs/Shed.md
"Painted bays and the pit").

The person's ask (2026-11-30): "paint bays on the floor (not with 3D strips but paint on the floor) - add a
working pit in one of the bays which can be accessed for working underneath a vehicle".

Bays ("bays" in a shed's layout): yellow lines painted on the floor as decals (Unreal's projected paint,
nothing standing proud of the floor), down the sides of each bay from the front of the shed to a stop line
across the back. Their wear and the pit edge's yellow and black hatching are worked out in the paint's own
material from the floor's world position, so a stripe never stretches whatever the decal's size.

The pit ("pit"): a concrete-lined hole along the middle of the truck bay, under where an ordered truck
stands, narrower than any truck's wheels are apart (her tyres stand on the floor either side), with steps
down at its open-front end. The shed's floor slab (the shell block named by "cut") is built as four pieces
round it, and the estate's ground under it is cut away (estate_ground_holes), or the ground would fill it.
Trucks drive on the map's own ground (FEstateGround), so a wheel never drops into it.

Frame: the shed's own (Unreal cm, x east, y north into the shed, z up; the floor's top at "floor").
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

PAINT_DEPTH = 2.0      # cm the paint's decal reaches above and below the floor (thin: a tyre on a line barely takes it)
CAPSULE_R = 34.0       # cm, the player's capsule (Game/DICharacter.cpp)
STEP_MOST = 20.0       # cm a step may rise (the character steps up 40: comfortable, not a scramble)
TREAD_LEAST = 24.0     # cm


def rect_overlap(a, b, by=0.0):
    """Two [x0, y0, x1, y1] rectangles overlap by more than `by` both ways."""
    return min(a[2], b[2]) - max(a[0], b[0]) > by and min(a[3], b[3]) - max(a[1], b[1]) > by


# --- The paint ------------------------------------------------------------------------------------------

def paint(shed):
    """The decals: [{label, kind ("line" or "hatch"), centre [x, y], size [x, y] cm}] in the shed's frame."""
    out = []
    b = shed.get("bays")
    if b:
        w = float(b["width"])
        y0, y1 = float(b["front"]), float(b["back"])
        xs = [float(x) for x in b["lines"]]
        for k, x in enumerate(xs):
            # The side lines run up to the stop line (which they meet, not cross: no paint over paint).
            out.append({"label": "bay line %d" % (k + 1), "kind": "line", "centre": [x, (y0 + y1 - w) / 2.0], "size": [w, y1 - w - y0]})
        # The stop line across the back, on to "stop_to" past the last side line (the east bay's other side is
        # the wall's things).
        x0, x1 = xs[0] - w / 2.0, max(xs[-1] + w / 2.0, float(b.get("stop_to", xs[-1] + w / 2.0)))
        out.append({"label": "bay stop line", "kind": "line", "centre": [(x0 + x1) / 2.0, y1 - w / 2.0], "size": [x1 - x0, w]})
        # Each bay's number at its front as painted stencil strokes (plain line decals), 1 to 4 left to right
        # as you walk in. (Unreal's frame is left-handed: walking in, along +y, +x is on your LEFT, so bay 1 is
        # the east one, at the largest x. 0.7.1 had them the other way and each figure mirrored.)
        n = b.get("numbers")
        if n:
            mids = sorted(((xs[k] + xs[k + 1]) / 2.0 for k in range(len(xs) - 1)), reverse=True)
            for k, mx in enumerate(mids):
                out += figure_paint(k + 1, mx, float(n["y"]), float(n["across"]), float(n["height"]),
                                    float(n["stroke"]), "bay %d number" % (k + 1))
    p = pit(shed)
    if p:
        # The pit's edge (its walls' tops), yellow and black, all round.
        ox0, oy0, ox1, oy1 = p["outer"]
        ix0, iy0, ix1, iy1 = p["inner"]
        for label, r in (("pit edge west", [ox0, oy0, ix0, oy1]), ("pit edge east", [ix1, oy0, ox1, oy1]),
                         ("pit edge front", [ix0, oy0, ix1, iy0]), ("pit edge back", [ix0, iy1, ix1, oy1])):
            out.append({"label": label, "kind": "hatch", "centre": [(r[0] + r[2]) / 2.0, (r[1] + r[3]) / 2.0], "size": [r[2] - r[0], r[3] - r[1]]})
    out += delivery_paint(shed)
    for d in out:
        d["centre"] = [round(v, 2) for v in d["centre"]]
        d["size"] = [round(v, 2) for v in d["size"]]
        d["z"] = shed["floor"]
    return out


# A figure's strokes: a = top, b = top right, c = bottom right, d = bottom, e = bottom left, f = top left,
# g = middle. Read from the shed's open front, looking in (+y): its top is towards the back wall, and (the frame
# being left-handed) its left is +x, east; so "right" below is -x.
FIGURES = {1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc", 5: "afgcd", 6: "afgedc", 7: "abc", 8: "abcdefg", 9: "abfgcd"}


def figure_paint(digit, cx, cy, across, height, stroke, label):
    """A painted figure (1 to 9) as line decals, its middle at (cx, cy) cm, `across` wide and `height` tall."""
    hx, hy, s = -across / 2.0, height / 2.0, stroke   # (hx < 0: the figure's right is -x)
    up = (hy - s / 2.0) / 2.0   # an upright's middle: between the middle bar and the top (or bottom) one
    seg = {
        "a": (cx, cy + hy - s / 2, across, s), "g": (cx, cy, across, s), "d": (cx, cy - hy + s / 2, across, s),
        # (hx is negative, so these put the right-hand uprights at the smaller x.)
        # The uprights fit between the bars, so no paint lies over paint.
        "f": (cx - hx - s / 2, cy + up, s, hy - s * 1.5), "b": (cx + hx + s / 2, cy + up, s, hy - s * 1.5),
        "e": (cx - hx - s / 2, cy - up, s, hy - s * 1.5), "c": (cx + hx + s / 2, cy - up, s, hy - s * 1.5),
    }
    out = []
    strokes = FIGURES[digit]
    for k in strokes:
        x, y, sx, sy = seg[k]
        if digit == 1:
            x = cx   # a one stands in the middle
        if k in "bcef":
            # An upright runs on through a bar the figure hasn't got (the 4's open top, the 1, the 7's foot).
            top, bot = y + sy / 2, y - sy / 2
            if k in "bf" and "a" not in strokes:
                top = cy + hy
            if k in "ce" and "d" not in strokes:
                bot = cy - hy
            if k in "bf" and "g" not in strokes:
                bot = cy
            if k in "ce" and "g" not in strokes:
                top = cy
            y, sy = (top + bot) / 2, top - bot
        out.append({"label": "%s %s" % (label, k), "kind": "line", "centre": [x, y], "size": [sx, sy]})
    return out


def figures_read_right(name, decals, errors):
    """The bay numbers read the right way round from the open front, looking in along +y, where +x is on your
    left (Unreal's left-handed frame): numbered 1, 2, 3... left to right (falling x), each figure's top-right
    upright ("b") to the right of its top-left one ("f") and of its middle, so none is mirrored (0.7.1's were)."""
    figs = {}
    for d in decals:
        parts = d["label"].split()
        if len(parts) == 4 and parts[0] == "bay" and parts[2] == "number":
            figs.setdefault(int(parts[1]), {})[parts[3]] = d
    if not figs:
        return
    mids = {k: sum(s["centre"][0] for s in f.values()) / len(f) for k, f in figs.items()}
    order = sorted(figs)
    if any(mids[a] <= mids[b] for a, b in zip(order, order[1:])):
        errors.append("%s: the bay numbers don't run 1 upward from left to right walking in (left is +x)" % name)
    for k, f in figs.items():
        for right, left in (("b", "f"), ("c", "e")):
            if right in f and left in f and not f[right]["centre"][0] < f[left]["centre"][0]:
                errors.append("%s: bay %d's figure is mirrored (its %s isn't to the right of its %s)" % (name, k, right, left))
            if right in f and "a" in f and len(f) > 2 and not f[right]["centre"][0] < f["a"]["centre"][0]:
                errors.append("%s: bay %d's figure is mirrored (its right-hand upright is on its left)" % (name, k))


def delivery_paint(shed):
    """The delivery area ("delivery" in a shed's layout): a yellow box outside the shed, hatched inside. All
    "line" decals: four round its edge and the hatching as lines turned 45 degrees ("yaw", degrees about
    the vertical: a decal's long side, its size's y, then runs along (1, 1)), each cut square short of the
    edge lines so no paint lies over paint."""
    d = shed.get("delivery")
    if not d:
        return []
    x0, y0, x1, y1 = [float(v) for v in d["box"]]
    w, pitch = float(d["width"]), float(d["pitch"])
    out = [
        {"label": "delivery edge west", "kind": "line", "centre": [x0 + w / 2, (y0 + y1) / 2], "size": [w, y1 - y0]},
        {"label": "delivery edge east", "kind": "line", "centre": [x1 - w / 2, (y0 + y1) / 2], "size": [w, y1 - y0]},
        {"label": "delivery edge front", "kind": "line", "centre": [(x0 + x1) / 2, y0 + w / 2], "size": [x1 - x0 - 2 * w, w]},
        {"label": "delivery edge back", "kind": "line", "centre": [(x0 + x1) / 2, y1 - w / 2], "size": [x1 - x0 - 2 * w, w]},
    ]
    # Inside the edge lines, with a gap: the hatch lines along (1, 1), stepped along (1, -1).
    gap = 3.0
    ax, ay = (x1 - x0) / 2 - w - gap, (y1 - y0) / 2 - w - gap
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    r2 = math.sqrt(2.0)
    n = int((ax + ay) / r2 / pitch)
    k = 0
    for i in range(-n, n + 1):
        c = i * pitch                       # how far this line is from the middle, across the hatch
        # The line through (cx, cy) + c * (1, -1) / sqrt 2 along (1, 1): how much of it is inside the inner
        # box, less its own width so its square ends stay inside too.
        px, py = c / r2, -c / r2
        lo = max((-ax - px) * r2, (-ay - py) * r2)
        hi = min((ax - px) * r2, (ay - py) * r2)
        length = hi - lo - w
        if length < 2 * w:
            continue
        mid = (lo + hi) / 2
        k += 1
        out.append({"label": "delivery hatch %d" % k, "kind": "line", "yaw": -45.0,
                    "centre": [cx + px + mid / r2, cy + py + mid / r2], "size": [w, length]})
    return out


def decal_rect(d):
    """A decal's [x0, y0, x1, y1] on the floor (a turned one: the box round it)."""
    (cx, cy), (sx, sy) = d["centre"], d["size"]
    t = math.radians(d.get("yaw", 0.0))
    hx = (abs(math.cos(t)) * sx + abs(math.sin(t)) * sy) / 2
    hy = (abs(math.sin(t)) * sx + abs(math.cos(t)) * sy) / 2
    return [cx - hx, cy - hy, cx + hx, cy + hy]


# --- The pit --------------------------------------------------------------------------------------------

def pit(shed):
    """The pit's whole build, or None: its inner and outer rectangles, the blocks (engine cubes: centre, size,
    skin) of its walls, floor and steps, its lights and its two spots (the top of the steps, the middle of its
    floor), and the hole the ground needs."""
    p = shed.get("pit")
    if not p:
        return None
    F = float(shed["floor"])
    ix0, iy0, ix1, iy1 = [float(v) for v in p["inner"]]
    D, T = float(p["depth"]), float(p["wall"])
    n, tread = int(p["steps"]), float(p["tread"])
    rise = D / (n + 1)
    skin = p["skin"]
    bottom = F - D            # the pit floor's top
    ox0, oy0, ox1, oy1 = ix0 - T, iy0 - T, ix1 + T, iy1 + T
    blocks = []

    def block(label, x0, y0, z0, x1, y1, z1):
        blocks.append({"label": "Pit " + label, "centre": [round((x0 + x1) / 2, 2), round((y0 + y1) / 2, 2), round((z0 + z1) / 2, 2)],
                       "size": [round(x1 - x0, 2), round(y1 - y0, 2), round(z1 - z0, 2)], "skin": skin})

    # The long walls run the pit's whole outer length; the end walls fit between them. Every wall's top is
    # the floor's (it is the floor there: the slab stops at the walls' outsides, so no two tops overlap).
    block("west wall", ox0, oy0, bottom - T, ix0, oy1, F)
    block("east wall", ix1, oy0, bottom - T, ox1, oy1, F)
    block("front wall", ix0, oy0, bottom - T, ix1, iy0, F)
    block("back wall", ix0, iy1, bottom - T, ix1, oy1, F)
    block("floor", ix0, iy0, bottom - T, ix1, iy1, bottom)
    # Steps down from the front end (the open front of the shed: walk in from the yard side), each a solid
    # block on the pit's floor; the last step down is onto the floor itself.
    for k in range(1, n + 1):
        block("step %d" % k, ix0, iy0 + (k - 1) * tread, bottom, ix1, iy0 + k * tread, F - k * rise)
    foot = iy0 + n * tread
    mid = (ix0 + ix1) / 2.0
    lights = []
    for k, y in enumerate(p.get("lights", [])):
        # In the west wall's face (a bulkhead lamp's light, 3 cm out of the wall), half way down.
        lights.append({"label": "pit lamp %d" % (k + 1), "at": [ix0 + 3.0, float(y), round(F - D * 0.45, 2)],
                       "lumens": float(p.get("lumens", 350.0))})
    return {
        "inner": [ix0, iy0, ix1, iy1], "outer": [ox0, oy0, ox1, oy1], "floor": F, "bottom": bottom, "depth": D,
        "rise": round(rise, 3), "tread": tread, "foot": foot, "blocks": blocks, "lights": lights, "cut": p["cut"],
        # The top of the steps (on the shed floor, facing in, +y) and the middle of the pit floor past the steps.
        "spots": [{"label": "pit steps", "tag": "DIPitSteps", "at": [mid, oy0 - 40.0, F], "yaw": 90.0},
                  {"label": "pit work", "tag": "DIPitWork", "at": [mid, round((foot + iy1) / 2.0, 2), bottom], "yaw": 90.0}],
        # Where the ground must not be: the whole outer box, and a margin.
        "hole": [ox0 - 10.0, oy0 - 10.0, ox1 + 10.0, oy1 + 10.0],
        "bay_at": p.get("bay_at"),
    }


def cut_shell(shell, built):
    """The shell with its floor block ("cut") rebuilt as four pieces round the pit's outer rectangle."""
    if not built:
        return shell
    out = []
    ox0, oy0, ox1, oy1 = built["outer"]
    for b in shell:
        if b["label"] != built["cut"]:
            out.append(b)
            continue
        cx, cy, cz = b["centre"]
        sx, sy, sz = b["size"]
        x0, y0, x1, y1 = cx - sx / 2, cy - sy / 2, cx + sx / 2, cy + sy / 2
        for label, r in (("front", [x0, y0, x1, oy0]), ("back", [x0, oy1, x1, y1]),
                         ("west", [x0, oy0, ox0, oy1]), ("east", [ox1, oy0, x1, oy1])):
            out.append(dict(b, label="%s %s" % (b["label"], label), centre=[round((r[0] + r[2]) / 2, 2), round((r[1] + r[3]) / 2, 2), cz],
                            size=[round(r[2] - r[0], 2), round(r[3] - r[1], 2), sz]))
    return out


def check(name, shed, actors, shell_before, errors):
    """The paint and the pit against the shed: what make_layout.py --check fails on."""
    ins = shed["inside"]
    F = shed["floor"]
    # What stands on the floor: anything whose bottom is within 3 cm of it, but the shed's own frame.
    # (The pit's cover plates lie over it until the pit is bought: Data/Upgrades, "instead_of".)
    standing = [a for a in actors if a["box"][2] < F + 3.0 and a["group"] == "inside" and not a["prop"].startswith("shed_frame")
                and "DIUpgradeNot_inspection_pit" not in a.get("tags", [])]
    decals = paint(shed)
    built = pit(shed)
    area = shed.get("delivery")
    if area:
        # The delivery area: outside the shed, on concrete where the shed lays its own floor (the estate: all of
        # it on one slab whose top is the floor; the Yard map's level builder lays its pad), its marker at its
        # middle, and nothing standing on it.
        bx = [float(v) for v in area["box"]]
        if not (bx[3] <= ins[1] or bx[1] >= ins[3] or bx[2] <= ins[0] or bx[0] >= ins[2]):
            errors.append("%s: the delivery area is inside the shed" % name)
        slabs = [b for b in shell_before if abs(b["centre"][2] + b["size"][2] / 2 - F) < 0.01]
        if any(b["label"].startswith("Barn floor") for b in slabs) and not any(b["centre"][0] - b["size"][0] / 2 <= bx[0] and b["centre"][1] - b["size"][1] / 2 <= bx[1]
                                    and bx[2] <= b["centre"][0] + b["size"][0] / 2 and bx[3] <= b["centre"][1] + b["size"][1] / 2 for b in slabs):
            errors.append("%s: the delivery area isn't all on one of the shed's concrete slabs" % name)
        spot = [a for a in actors if a.get("marker") == "DIShopDelivery"]
        if len(spot) != 1 or abs(spot[0]["loc"][0] - (bx[0] + bx[2]) / 2) > 20 or abs(spot[0]["loc"][1] - (bx[1] + bx[3]) / 2) > 20:
            errors.append("%s: the shop delivery marker isn't at the middle of the delivery area" % name)
        for a in actors:
            if a.get("box") and not a.get("marker") and not a.get("overlap_ok") and a["box"][2] < F + 3.0 and rect_overlap(bx, [a["box"][0], a["box"][1], a["box"][3], a["box"][4]]):
                errors.append("%s: %s stands on the delivery area" % (name, a["label"]))
    figures_read_right(name, decals, errors)
    for d in decals:
        r = decal_rect(d)
        if d["label"].startswith("delivery "):
            continue
        if r[0] < ins[0] or r[1] < ins[1] or r[2] > ins[2] or r[3] > ins[3]:
            errors.append("%s/%s: paint outside the shed's floor" % (name, d["label"]))
        if d["kind"] == "line":
            for a in standing:
                if rect_overlap(r, [a["box"][0], a["box"][1], a["box"][3], a["box"][4]]):
                    errors.append("%s/%s: runs under %s (paint would be projected onto it)" % (name, d["label"], a["label"]))
            if built and rect_overlap(r, built["outer"]):
                errors.append("%s/%s: crosses the pit" % (name, d["label"]))
    if not built:
        return
    ix0, iy0, ix1, iy1 = built["inner"]
    # Room for a person: wider than the player by 10 cm either side, steps they walk up and down.
    if ix1 - ix0 < 2 * CAPSULE_R + 20:
        errors.append("%s: the pit is %.0f cm wide, too narrow for the player (%.0f)" % (name, ix1 - ix0, 2 * CAPSULE_R + 20))
    if built["rise"] > STEP_MOST or built["tread"] < TREAD_LEAST:
        errors.append("%s: the pit's steps rise %.1f cm on %.0f cm treads (at most %.0f on at least %.0f)" % (name, built["rise"], built["tread"], STEP_MOST, TREAD_LEAST))
    if built["foot"] > iy1 - 300:
        errors.append("%s: the pit's floor past the steps is under 3 m long" % name)
    # Inside the shed and in the truck bay (where an ordered truck stands over it).
    o = built["outer"]
    if o[0] < ins[0] or o[1] < ins[1] or o[2] > ins[2] or o[3] > ins[3]:
        errors.append("%s: the pit is outside the shed" % name)
    bay = next((c for c in shed.get("clear", []) if c["name"] == "truck bay"), None)
    if not bay or not (bay["box"][0] <= o[0] and bay["box"][1] <= o[1] and o[2] <= bay["box"][2] and o[3] <= bay["box"][3]):
        errors.append("%s: the pit isn't inside the truck bay" % name)
    for a in standing:
        if rect_overlap(built["hole"], [a["box"][0], a["box"][1], a["box"][3], a["box"][4]], -0.5):
            errors.append("%s: %s stands on the pit" % (name, a["label"]))
    # Every truck's tyres, standing on the bay, are on the floor either side of the pit, not over it.
    if built["bay_at"]:
        bx = float(built["bay_at"][0])
        for kind, inner in tyre_gaps().items():
            if inner - 5.0 < max(bx - ix0, ix1 - bx):
                errors.append("%s: a %s's tyres (inside edges %.0f cm either side of her middle) would stand over the pit" % (name, kind, inner))
        # Her nose (along -y from the bay) clear of the top two steps, so a person ducks under her going down.
        by = float(built["bay_at"][1])
        clear = iy0 + 2.0 * float(shed["pit"]["tread"])
        for kind, reach in nose_reach().items():
            if by - reach < clear - 0.01:
                errors.append("%s: a %s on the bay has her nose at y %.0f, over the pit's top steps (to y %.0f): no one can get down past her"
                              % (name, kind, by - reach, clear))
    else:
        errors.append("%s: the pit has no bay_at (where the truck stands)" % name)
    # The floor block it cuts: there, and the pit inside it with a margin.
    cut = [b for b in shell_before if b["label"] == built["cut"]]
    if len(cut) != 1:
        errors.append("%s: the pit cuts %s, which isn't one of the shell's blocks" % (name, built["cut"]))
    else:
        b = cut[0]
        x0, y0 = b["centre"][0] - b["size"][0] / 2, b["centre"][1] - b["size"][1] / 2
        x1, y1 = x0 + b["size"][0], y0 + b["size"][1]
        if not (x0 + 50 < o[0] and y0 + 50 < o[1] and o[2] < x1 - 50 and o[3] < y1 - 50):
            errors.append("%s: the pit is within 50 cm of the floor slab's edge" % name)
        if abs(b["centre"][2] + b["size"][2] / 2 - shed["floor"]) > 0.01:
            errors.append("%s: %s's top isn't the floor (%s)" % (name, built["cut"], shed["floor"]))
    # No two pieces overlap (pit blocks and the cut slab): solid blocks meet face to face.
    pieces = built["blocks"] + [s for s in cut_shell(shell_before, built) if s["label"].startswith(built["cut"])]
    boxes = [(s["label"], [s["centre"][k] - s["size"][k] / 2 for k in range(3)] + [s["centre"][k] + s["size"][k] / 2 for k in range(3)]) for s in pieces]
    for i, (la, A) in enumerate(boxes):
        if min(A[3] - A[0], A[4] - A[1], A[5] - A[2]) <= 0:
            errors.append("%s: %s has no size" % (name, la))
        for lb, B in boxes[i + 1:]:
            if min(min(A[3], B[3]) - max(A[0], B[0]), min(A[4], B[4]) - max(A[1], B[1]), min(A[5], B[5]) - max(A[2], B[2])) > 0.01:
                errors.append("%s: %s and %s overlap" % (name, la, lb))


def nose_reach():
    """Each truck kind's nose ahead of her middle (cm): the front of her body (the rub box's front end)."""
    out = {}
    d = os.path.join(ROOT, "Data", "Sim", "Vehicles")
    for f in sorted(os.listdir(d)):
        if not f.endswith(".json") or f.startswith("_"):
            continue
        v = json.load(open(os.path.join(d, f)))
        # (A kind too long for the bay is never stood on it: the noticeboard stands her beside it.)
        if (v.get("shedBay") or {}).get("on", True) is False:
            continue
        ends = ((v.get("body") or {}).get("rub") or {}).get("ends")
        if ends:
            out[f[:-5]] = -100.0 * float(min(ends))
    return out


def tyre_gaps():
    """Each truck kind's inside tyre edges from her middle (cm): the narrowest axle's half track less half its tyre."""
    out = {}
    d = os.path.join(ROOT, "Data", "Sim", "Vehicles")
    for f in sorted(os.listdir(d)):
        if not f.endswith(".json") or f.startswith("_"):
            continue
        v = json.load(open(os.path.join(d, f)))
        ax = v.get("axles") or {}
        tracks = [a["halfTrack"] for a in ax.values() if isinstance(a, dict) and "halfTrack" in a]
        if not tracks or not v.get("wheel"):
            continue
        out[f[:-5]] = 100.0 * (min(tracks) - v["wheel"]["width"] / 2.0)
    return out


# --- The estate's ground under the pit --------------------------------------------------------------------

def shed_to_sim(item, x, y):
    """A point in the estate shed's frame (cm) to sim metres (x, z): where ue_shed.py puts it (anchor_of:
    sites.json's x, z and yaw)."""
    a = math.radians(float(item["yaw"]))
    X = item["x"] * 100.0 + x * math.cos(a) - y * math.sin(a)
    Y = item["z"] * 100.0 + x * math.sin(a) + y * math.cos(a)
    return X / 100.0, Y / 100.0


def estate_ground_holes(root=ROOT):
    """The estate's ground must not be under the pit: [(x0, z0, x1, z1)] in sim metres, each the bounding box
    of a pit's hole (with its margin) at the estate shed's spot. make_terrain.py drops every 2 m cell that
    touches one (the slab covers the ragged edge)."""
    placed = json.load(open(os.path.join(root, "Data", "Shed", "placed.json")))
    sites = json.load(open(os.path.join(root, "Data", "Maps", "Estate", "sites.json")))["items"]
    out = []
    for name, shed in placed["sheds"].items():
        p = shed.get("pit")
        if not p or shed.get("rig_tag") or not shed.get("anchor", {}).get("sites_id"):
            continue   # (a baked map's ground is cut at load: ADIBakedGround)
        hits = [i for i in sites if i["id"] == shed["anchor"]["sites_id"]]
        if not hits:
            continue
        h = p["hole"]
        pts = [shed_to_sim(hits[0], x, y) for x in (h[0], h[2]) for y in (h[1], h[3])]
        out.append((min(q[0] for q in pts), min(q[1] for q in pts), max(q[0] for q in pts), max(q[1] for q in pts)))
    return out


def cells_cut(meta, holes):
    """The (i, j) ground cells (meta's grid: x0, z0, cell) that touch any hole."""
    c = meta["cell"]
    out = set()
    for x0, z0, x1, z1 in holes:
        for i in range(int(math.floor((x0 - meta["x0"]) / c)), int(math.floor((x1 - meta["x0"]) / c)) + 1):
            for j in range(int(math.floor((z0 - meta["z0"]) / c)), int(math.floor((z1 - meta["z0"]) / c)) + 1):
                out.add((i, j))
    return out


def check_estate_ground(placed_sheds, errors, root=ROOT):
    """Every ground cell cut away under the estate's pit lies under the shed's floor slab (the slab's other
    pieces), at least 20 cm in from its edges, so no hole in the ground shows round the shed."""
    path = os.path.join(root, "Data", "Maps", "Estate", "estate_ground.json")
    sites_path = os.path.join(root, "Data", "Maps", "Estate", "sites.json")
    if not (os.path.exists(path) and os.path.exists(sites_path)):
        return
    meta = json.load(open(path))
    sites = json.load(open(sites_path))["items"]
    for name, shed in placed_sheds.items():
        p = shed.get("pit")
        if not p or shed.get("rig_tag") or not shed.get("anchor", {}).get("sites_id"):
            continue
        hits = [i for i in sites if i["id"] == shed["anchor"]["sites_id"]]
        if not hits:
            errors.append("%s: no %s in sites.json" % (name, shed["anchor"]["sites_id"]))
            continue
        item = hits[0]
        slab = [b for b in shed.get("shell", []) if b["label"].startswith(p["cut"])]
        x0 = min(b["centre"][0] - b["size"][0] / 2 for b in slab)
        x1 = max(b["centre"][0] + b["size"][0] / 2 for b in slab)
        y0 = min(b["centre"][1] - b["size"][1] / 2 for b in slab)
        y1 = max(b["centre"][1] + b["size"][1] / 2 for b in slab)
        a = math.radians(float(item["yaw"]))
        h = p["hole"]
        pts = [shed_to_sim(item, x, y) for x in (h[0], h[2]) for y in (h[1], h[3])]
        hole = (min(q[0] for q in pts), min(q[1] for q in pts), max(q[0] for q in pts), max(q[1] for q in pts))
        c = meta["cell"]
        for i, j in sorted(cells_cut(meta, [hole])):
            for di in (0, 1):
                for dj in (0, 1):
                    # The cell's corner back into the shed's frame.
                    X = (meta["x0"] + (i + di) * c) * 100.0 - item["x"] * 100.0
                    Y = (meta["z0"] + (j + dj) * c) * 100.0 - item["z"] * 100.0
                    lx, ly = X * math.cos(a) + Y * math.sin(a), -X * math.sin(a) + Y * math.cos(a)
                    if not (x0 + 20 < lx < x1 - 20 and y0 + 20 < ly < y1 - 20):
                        errors.append("%s: the ground cut away under the pit (cell %d, %d) reaches past the floor slab at (%.0f, %.0f)" % (name, i, j, lx, ly))
                        return


def terrain_cut_ok(root=ROOT):
    """Whether the estate's tiles on this PC (build/map/terrain, Tools/map/make_terrain.py) leave out the
    ground under the pit as it is now: (ok, why). 0.5.0 shipped a pit full of ground."""
    path = os.path.join(root, "build", "map", "terrain", "terrain.json")
    if not os.path.exists(path):
        return False, "no build/map/terrain/terrain.json: run python Tools/map/make_terrain.py, then the estate builder"
    meta = json.load(open(os.path.join(root, "Data", "Maps", "Estate", "estate_ground.json")))
    want = sorted([list(c) for c in cells_cut(meta, estate_ground_holes(root))])
    have = json.load(open(path)).get("pit_cells")
    if have != want:
        return False, ("the estate's ground tiles were made %s: re-run python Tools/map/make_terrain.py, then the estate builder, then this"
                       % ("before the pit" if have is None else "for a pit somewhere else"))
    return True, "%d ground cells left out under the pit" % len(want)
