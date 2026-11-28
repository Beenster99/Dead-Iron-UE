#!/usr/bin/env python3
"""
Makes a place for the game from real ground: Scotland's national LiDAR survey (a 50 cm
terrain model, bare ground with the trees taken off) for the shape of the land, and
OpenStreetMap for the lines of the tracks and roads.

    python3 -I tools/terrain/build.py tools/terrain/requests/saddell.json <folder of LiDAR tiles> <osm.xml> src/world/saddell.json

The LiDAR tiles are the 1 km GeoTIFFs named NR<EE><NN>_50cm_DTM_ScotlandNationalLiDAR.tif from
https://remotesensingdata.gov.scot (bucket srsp-open-data, lidar/national-lidar-programme/dtm/27700/gridded/),
saved as NR<EE><NN>.tif. The map is the OpenStreetMap API's XML for the area. Needs numpy and Pillow.

What it does (the request file holds every number):
  1. heights: the survey averaged onto the game's grid over the whole field;
  2. every mapped track and road graded in: each way's line, its heights smoothed along its
     length, and the ground levelled to that across its width and blended out over its
     shoulders (a track is a bench cut across a slope; at the game's grid it would be lost);
  3. the yard: a level pad at the slice's start;
  4. softness and surface: firm on the tracks and roads; off them the hill's own softness from
     the lie of the land (wet in dips and on flats, firm on slopes); and the slice's one soft
     stretch and one bog on its track, where the request says;
  5. what stands there: trees to winch from beside the tracks, gates, the shed, and the
     plantation's trees for the look of it (near the tracks, clear of them);
  6. where the truck and the workbench start, and where the drive ends.
Game coordinates: x east and z SOUTH of the field's middle, y up from the field's lowest point.
"""
import base64, json, math, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import load_osm, mosaic, projection

req = json.load(open(sys.argv[1]))
tiles, osm_path, out_path = sys.argv[2], sys.argv[3], sys.argv[4]
F = req['field']
e0, e1, n0, n1, cell, soft_cell = F['e0'], F['e1'], F['n0'], F['n1'], F['cell'], F['softCell']
assert soft_cell == cell, 'softness is kept on the heights grid'
SP = F.get('survey', 0.5)                               # the survey's own spacing (m): Scotland's 0.5, the US's 1
size_x, size_z = e1 - e0, n1 - n0
nx, nz = int(round(size_x / cell)) + 1, int(round(size_z / cell)) + 1
rng = np.random.default_rng(7)

# ---- 1. heights on the game's grid: each point the mean of the survey within half a cell ----
pad = max(4, 2 * SP)                                   # (m: at least two of the survey's points beyond the edge)
raw = mosaic(tiles, e0, n0, e1, n1).astype(np.float64)  # the survey's spacing, row 0 north
surv = raw.astype(np.float32)                           # (kept as it is, for moving the mapped lines onto the real tracks: 2a)
sea = np.isnan(raw)                                     # the survey has no return from open water
# (Its bed is put a little below the lowest land, so the sea's sheet lies clear above it.)
SEA_DEPTH = 1.5
shore = float(np.nanmin(raw))
raw = np.where(sea, shore - SEA_DEPTH, raw)
raw = np.pad(raw, int(pad / SP), mode='edge'); sea = np.pad(sea, int(pad / SP), mode='edge')
k = int(round(cell / SP))
csum = np.cumsum(np.cumsum(np.pad(raw, ((1, 0), (1, 0))), 0), 1)
rows = (pad / SP + np.arange(nz) * k).astype(int)
cols = (pad / SP + np.arange(nx) * k).astype(int)
h = k // 2
r0, r1, c0, c1 = rows - h, rows + h + 1, cols - h, cols + h + 1
H = (csum[np.ix_(r1, c1)] - csum[np.ix_(r0, c1)] - csum[np.ix_(r1, c0)] + csum[np.ix_(r0, c0)]) / ((2 * h + 1) ** 2)
del csum, raw
is_sea = sea[np.ix_(rows, cols)]
base = float(H.min())
to_game = lambda E, N: (E - (e0 + e1) / 2, (n0 + n1) / 2 - N)
gx = (np.arange(nx) * cell) - size_x / 2
gz = (np.arange(nz) * cell) - size_z / 2

def resample(pts, step=1.0):
    out, carry = [pts[0]], 0.0
    for a, b in zip(pts, pts[1:]):
        L = math.dist(a, b)
        if L < 1e-9: continue
        d = step - carry
        while d <= L:
            out.append((a[0] + (b[0] - a[0]) * d / L, a[1] + (b[1] - a[1]) * d / L)); d += step
        carry = L - (d - step)
    return np.array(out)

def height_at(x, z):
    fc = np.clip((x + size_x / 2) / cell, 0, nx - 1.001); fr = np.clip((z + size_z / 2) / cell, 0, nz - 1.001)
    c, r = np.floor(fc).astype(int), np.floor(fr).astype(int); u, v = fc - c, fr - r
    return (H[r, c] * (1 - u) + H[r, c + 1] * u) * (1 - v) + (H[r + 1, c] * (1 - u) + H[r + 1, c + 1] * u) * v

def near_line(line, reach):
    """For the grid points within `reach` of a line (points a metre apart): the window's slices, distance and index along."""
    lo = np.floor((line.min(0) - reach + [size_x / 2, size_z / 2]) / cell).astype(int)
    hi = np.ceil((line.max(0) + reach + [size_x / 2, size_z / 2]) / cell).astype(int) + 1
    cs = slice(max(0, lo[0]), min(nx, hi[0])); rs = slice(max(0, lo[1]), min(nz, hi[1]))
    X, Z = np.meshgrid(gx[cs], gz[rs])
    best = np.full(X.shape, 1e18); arg = np.zeros(X.shape, dtype=int)
    step = 3
    for i in range(0, len(line), step):
        px, pz = line[i]
        # (Only the patch of the window round this point: the rest is too far to matter.)
        c_lo = max(0, int((px - reach + size_x / 2) / cell) - cs.start); c_hi = max(0, int((px + reach + size_x / 2) / cell) + 2 - cs.start)
        r_lo = max(0, int((pz - reach + size_z / 2) / cell) - rs.start); r_hi = max(0, int((pz + reach + size_z / 2) / cell) + 2 - rs.start)
        sub = (slice(r_lo, r_hi), slice(c_lo, c_hi))
        d = (X[sub] - px) ** 2 + (Z[sub] - pz) ** 2
        m = d < best[sub]
        best[sub][m] = d[m]; arg[sub][m] = i
    for off in (-2, -1, 1, 2):  # the exact nearest of the points skipped
        j = np.clip(arg + off, 0, len(line) - 1)
        d = (X - line[j, 0]) ** 2 + (Z - line[j, 1]) ** 2
        m = (best < 1e17) & (d < best); best[m] = d[m]; arg[m] = j[m]
    return rs, cs, np.sqrt(best), arg

def patches(shape, scale):  # smooth random 0..1, in patches about `scale` cells across
    small = rng.random((shape[0] // scale + 3, shape[1] // scale + 3))
    r = np.arange(shape[0]) / scale; c = np.arange(shape[1]) / scale
    r0, c0 = r.astype(int), c.astype(int); u, v = (c - c0)[None, :], (r - r0)[:, None]
    a = small[np.ix_(r0, c0)]; b = small[np.ix_(r0, c0 + 1)]; cc = small[np.ix_(r0 + 1, c0)]; d = small[np.ix_(r0 + 1, c0 + 1)]
    return (a * (1 - u) + b * u) * (1 - v) + (cc * (1 - u) + d * u) * v

# ---- 2. the ways: every mapped track and road with enough of itself inside the field ----
T, RD, G, L = req['track'], req['road'], req['ground'], req['layout']
mapped = load_osm(osm_path, projection(req))
# The main route may be one mapped way (`osmWay`) or several in a row (`osmWays`, in order from
# its start: each turned round if need be to carry on from the last one's end), joined into one.
chain = req['route'].get('osmWays') or [req['route']['osmWay']]
main_id = 'route' if len(chain) > 1 else chain[0]
if len(chain) > 1:
    by_id = {wid: (tags, pts) for wid, tags, pts in mapped}
    joined = list(by_id[chain[0]][1])
    if math.dist(joined[0], by_id[chain[1]][1][0]) < 1 or math.dist(joined[0], by_id[chain[1]][1][-1]) < 1: joined.reverse()
    for wid in chain[1:]:
        pts = list(by_id[wid][1])
        if math.dist(pts[-1], joined[-1]) < math.dist(pts[0], joined[-1]): pts.reverse()
        assert math.dist(pts[0], joined[-1]) < 1, f'way {wid} does not carry on from the one before'
        joined += pts[1:]
    # (It is graded as its longest part is mapped: a track or a road.)
    longest = max(chain, key=lambda wid: sum(math.dist(a, b) for a, b in zip(by_id[wid][1], by_id[wid][1][1:])))
    # (Or as the request says, `route.kind`: the Yungas road is mapped a 'tertiary' road, but is a track's width.)
    tags = dict(by_id[longest][0], **({'highway': req['route']['kind']} if 'kind' in req['route'] else {}))
    mapped = [m for m in mapped if m[0] not in chain] + [('route', tags, joined)]

# ---- 2a. the mapped lines moved onto the real tracks ----
# A mapped line can lie some metres off the real track (Saddell's by up to 7 m): cut a bench on
# the mapped line and the real one is left beside it as a second ledge. So each line is moved
# first onto the track the survey shows. Across the line, every half metre out to `reach` m each
# side, a point is scored by how much it looks like a track: how much the ground falls ACROSS
# the line there (`slope`: a track is a bench, level across, however steep along), how uneven
# it is (`rough`, m), and `perMetre` for each metre moved. The way through these scores is the
# cheapest whole path along the line where each metre's change of offset costs `bend` times
# its square (so the line slides along the bench and never jumps between two), and that path is
# then averaged over `smooth` m. Done before anything is graded: the bench is cut on the real track.
LS = req.get('lineSnap')
def box_mean(a, r):
    p = np.pad(a, r, mode='edge'); c = np.cumsum(np.cumsum(np.pad(p, ((1, 0), (1, 0))), 0), 1); w = 2 * r + 1
    return (c[w:, w:] - c[:-w, w:] - c[w:, :-w] + c[:-w, :-w]) / (w * w)
if LS:
    sm = box_mean(surv.astype(np.float64), max(1, int(round(LS['across'] / 2 / SP))))
    s_dz, s_dx = np.gradient(sm, SP)                    # (rows run south: d/drow is d/dz in the game's frame)
    hp = surv - box_mean(surv.astype(np.float64), max(1, int(round(1 / SP))))
    s_rough = np.sqrt(np.maximum(box_mean(hp * hp, max(1, int(round(2 / SP)))), 0)).astype(np.float32)
    s_dz, s_dx = s_dz.astype(np.float32), s_dx.astype(np.float32)
    del sm, hp
    offs = np.arange(-LS['reach'], LS['reach'] + 1e-6, 0.5)
    bend = LS['bend'] * (offs[:, None] - offs[None, :]) ** 2
    moved_by = []
def snap_line(line):
    if not LS or len(line) < 8: return line
    d = np.gradient(line, axis=0); d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-9)[:, None]
    nrm = np.stack([-d[:, 1], d[:, 0]], 1)
    q = line[:, None, :] + nrm[:, None, :] * offs[None, :, None]
    c = np.clip(np.round((q[..., 0] + size_x / 2) / SP).astype(int), 0, surv.shape[1] - 1)
    r = np.clip(np.round((q[..., 1] + size_z / 2) / SP).astype(int), 0, surv.shape[0] - 1)
    across = np.abs(s_dx[r, c] * nrm[:, 0:1] + s_dz[r, c] * nrm[:, 1:2])
    cost = across * LS['slope'] + s_rough[r, c] * LS['rough'] + np.abs(offs)[None, :] * LS['perMetre']
    # (The cheapest path through the scores: each point's best total from the start, then back.)
    total = cost[0].copy(); back = np.zeros(cost.shape, np.int16)
    for i in range(1, len(line)):
        t = total[None, :] + bend
        back[i] = np.argmin(t, 1); total = cost[i] + t[np.arange(len(offs)), back[i]]
    path = np.zeros(len(line), int); path[-1] = int(np.argmin(total))
    for i in range(len(line) - 1, 0, -1): path[i - 1] = back[i, path[i]]
    o = offs[path]
    w = max(1, int(LS['smooth'])); o = np.convolve(np.pad(o, w, mode='edge'), np.ones(2 * w + 1) / (2 * w + 1), mode='valid')
    moved_by.append(np.abs(o))
    out = line + nrm * o[:, None]
    return resample([tuple(p) for p in out])

ways = []
for wid, tags, pts in mapped:
    kind = tags.get('highway')
    if kind != 'track' and kind not in RD['kinds']: continue
    line = resample([to_game(*p) for p in pts]) if len(pts) > 1 else np.zeros((0, 2))
    inside = (np.abs(line[:, 0]) < size_x / 2 - 12) & (np.abs(line[:, 1]) < size_z / 2 - 12) if len(line) else np.array([], bool)
    if inside.sum() < 40: continue
    # (The longest run of it inside the field.)
    idx = np.where(inside)[0]; runs = np.split(idx, np.where(np.diff(idx) > 1)[0] + 1); run = max(runs, key=len)
    first = int(run[0])
    line = line[run]
    for _ in range(3): line[1:-1] = (line[:-2] + 2 * line[1:-1] + line[2:]) / 4
    line = snap_line(line)
    if len(line) < 40: continue
    ways.append({'id': wid, 'kind': kind, 'track': kind == 'track', 'line': line, 'first': first})
if LS:
    m = np.concatenate(moved_by)
    print(f'mapped lines moved onto the real tracks: {np.percentile(m, 50):.1f} m at the middle, {np.percentile(m, 95):.1f} m for one in twenty, {m.max():.1f} m at most')
    del s_dx, s_dz, s_rough
del surv
ways.sort(key=lambda w: (w['track'], w['id'] == main_id))  # roads first, the main track last (it wins where they meet)
main = next(w for w in ways if w['id'] == main_id)
slice_from = int(req['route']['from']) - main['first']
slice_len = int(req['route']['to']) - int(req['route']['from'])
route = main['line'][slice_from:slice_from + slice_len + 1]

# The open hill's softness follows the lie of the land (the owner: off the tracks it is "quite
# likely to be boggy in low-lying areas like dips"). Two things are read from the heights:
#   - how far a point lies BELOW the ground round it (its height less the mean over a square
#     `dipAcross` m wide): water gathers in a hollow, and `dipDepth` m of it makes a bog;
#   - how FLAT it is: a slope drains, a flat holds water.
r_dip = int(G['dipAcross'] / 2 / cell)
dip = np.clip((box_mean(H, r_dip) - H) / G['dipDepth'], 0, 1)
Hs = box_mean(H, 2)
dz, dx = np.gradient(Hs, cell)
flat = np.clip(1 - np.hypot(dx, dz) / G['flatSlope'], 0, 1)
soft = G['firm'] + (patches((nz, nx), 6) - 0.5) * 2 * G['patch'] + G['flat'] * flat + G['dip'] * dip * (0.35 + 0.65 * flat)
soft = np.clip(soft, 0.15, 0.95)
soft[is_sea] = G['shore']
surface = np.zeros((nz, nx), dtype=np.uint8)            # 0 ground, 1 gravel, 2 tarmac, 3 a track's bare earth
way_dist = np.full((nz, nx), 1e9)                       # to the nearest way of any kind
track_dist = np.full((nz, nx), 1e9)                     # to the nearest track
noise = patches((nz, nx), 3)
bogs = []                                               # (way, index along) of each bog's far end, for trees to winch from
ramp = lambda s, a, b, edge: np.clip(np.minimum(s - a, b - s) / edge + 1, 0, 1)
for w in ways:
    line = w['line']; n = len(line)
    spec = T if w['track'] else RD
    half = spec['width'] / 2
    profile = height_at(line[:, 0], line[:, 1])
    sm = int(spec['smooth']); kern = np.ones(2 * sm + 1) / (2 * sm + 1)
    profile = np.convolve(np.pad(profile, sm, mode='edge'), kern, mode='valid')
    w['profile'] = profile
    rs, cs, dist, along = near_line(line, half + spec['shoulder'] + 6)
    blend = np.clip(1 - (dist - half) / spec['shoulder'], 0, 1); blend = blend * blend * (3 - 2 * blend)
    H[rs, cs] = H[rs, cs] * (1 - blend) + profile[along] * blend
    way_dist[rs, cs] = np.minimum(way_dist[rs, cs], dist)
    if w['track']: track_dist[rs, cs] = np.minimum(track_dist[rs, cs], dist)
    # Its own softness along its length: firm, with soft stretches and bogs.
    s = np.arange(n)
    own = np.full(n, T['softness'] if w['track'] else 0.02)
    if w is main and 'soft' in L:
        a = slice_from
        own = np.maximum(own, L['soft']['softness'] * ramp(s, a + L['soft']['from'], a + L['soft']['to'], 12))
        B = L['bog']
        own = np.maximum(own, B['shoulderSoftness'] * ramp(s, a + B['from'] - B['shoulder'], a + B['to'] + B['shoulder'], 8))
        own = np.maximum(own, B['softness'] * ramp(s, a + B['from'], a + B['to'], 5))
        bogs.append((w, a + B['to']))
    w['soft'] = own
    # (A soft stretch spreads a little wider than the firm track: mud does, and on this grid a
    # bog only as wide as the track would be thinned at its edges by the firmer verge.)
    wide = half + T.get('softSpread', 0) * (own[along] > 0.3)
    on = np.clip(1 - (dist - wide) / 1.5, 0, 1)
    verge = np.clip(1 - (dist - wide - 1.5) / 3.0, 0, 1)
    own_here = own[along] * (1 + (noise[rs, cs] - 0.5) * 0.3 * (own[along] > 0.3))
    blk = soft[rs, cs]
    blk = blk * (1 - verge) + G['verge'] * verge
    soft[rs, cs] = blk * (1 - on) + own_here * on
    surf = surface[rs, cs]
    surf[(on > 0.5) & (own[along] < 0.3)] = 1 if w['track'] else 2
    surf[(on > 0.5) & (own[along] >= 0.3)] = 3
    surface[rs, cs] = surf

# ---- 3. the yard: a level, firm pad round the slice's start ----
GX, GZ = np.meshgrid(gx, gz)
yard = route[int(L['yard']['at'])]
yard_h = main['profile'][slice_from + int(L['yard']['at'])]
yd = np.hypot(GX - yard[0], GZ - yard[1])
# (Blended into the ground over `blend` m: 8 on a forest road; on a mountain road's steep grade much further, so its edge is no wall.)
yb = np.clip(1 - (yd - L['yard']['radius']) / L['yard'].get('blend', 8), 0, 1); yb = yb * yb * (3 - 2 * yb)
H = H * (1 - yb) + yard_h * yb
in_yard = np.clip(1 - (yd - L['yard']['radius']) / 3, 0, 1)
soft = soft * (1 - in_yard) + 0.03 * in_yard
surface[in_yard > 0.5] = 1

# ---- 5. what stands there ----
def pose(line, at, side=0.0):
    i = int(np.clip(at, 1, len(line) - 2)); d = line[i + 1] - line[i - 1]; d = d / np.hypot(*d)
    left = np.array([d[1], -d[0]])  # to the left of the way she travels (x east, z south)
    p = line[i] + left * side
    return float(p[0]), float(p[1]), float(math.atan2(-d[0], -d[1]))  # yaw: 0 faces north (-z)
anchors = []
A = req['anchors']
def tree(line, at, side):
    x, z, _ = pose(line, at, side)
    if abs(x) > size_x / 2 - 10 or abs(z) > size_z / 2 - 10: return
    if math.hypot(x - yard[0], z - yard[1]) < L['yard']['radius'] + 6: return
    # (Above the tree line, `trees.below` m above the sea, a winching point is an old post: the miners' timber.)
    c = int(np.clip(round((x + size_x / 2) / cell), 0, nx - 1)); r = int(np.clip(round((z + size_z / 2) / cell), 0, nz - 1))
    # (Never on another way: where tracks meet or run side by side, a tree set off one could stand in the other.)
    if way_dist[r, c] < T['width'] / 2 + 2.5: return
    kind = 'tree' if H[r, c] < req['trees'].get('below', 1e9) else 'post'
    anchors.append({'id': f'{kind}-{len(anchors) + 1}', 'kind': kind, 'x': round(x, 2), 'z': round(z, 2)})
for w in ways:
    if not w['track']: continue
    for j, at in enumerate(np.arange(40, len(w['line']) - 20, A['every'])): tree(w['line'], at, A['off'] * (1 if j % 2 else -1))
for w, end in bogs:
    for at, side in ((end + 9, A['off']), (end + 9, -A['off']), (end + 24, A['off'] * 0.9)): tree(w['line'], at, side)
gates = []
for at, label in ((L['gate'], 'The yard gate'), (L['farGate'], 'The far gate')):
    x, z, yaw = pose(route, at); gates.append({'x': round(x, 2), 'z': round(z, 2), 'yaw': round(yaw, 3), 'width': 4.6, 'label': label})
# The plantation: trees on a jittered grid near the tracks, clear of every way and of the yard.
TR = req['trees']; trees = []
txs = np.arange(-size_x / 2 + 6, size_x / 2 - 6, TR['spacing']); tzs = np.arange(-size_z / 2 + 6, size_z / 2 - 6, TR['spacing'])
PX, PZ = np.meshgrid(txs, tzs)
PX = PX + rng.uniform(-0.4, 0.4, PX.shape) * TR['spacing']; PZ = PZ + rng.uniform(-0.4, 0.4, PZ.shape) * TR['spacing']
ci = np.clip(np.round((PX + size_x / 2) / cell).astype(int), 0, nx - 1); ri = np.clip(np.round((PZ + size_z / 2) / cell).astype(int), 0, nz - 1)
keep = (track_dist[ri, ci] < TR['within']) & (way_dist[ri, ci] > TR['clear']) & (np.hypot(PX - yard[0], PZ - yard[1]) > TR['yardClear']) & ~is_sea[ri, ci]
# (near_line only fills distances out to the ways' shoulders; "within" needs them further: a second, wider pass for tracks.)
far = np.full((nz, nx), 1e9)
for w in ways:
    if not w['track']: continue
    rs, cs, dist, _ = near_line(w['line'], TR['within'] + 4)
    far[rs, cs] = np.minimum(far[rs, cs], dist)
keep = (far[ri, ci] < TR['within']) & (way_dist[ri, ci] > TR['clear']) & (np.hypot(PX - yard[0], PZ - yard[1]) > TR['yardClear']) & ~is_sea[ri, ci]
# (Only below the tree line, where the request gives one: `below` m above the sea, thinning over the last `thin` m.)
if 'below' in TR:
    keep &= rng.random(PX.shape) < np.clip((TR['below'] - H[ri, ci]) / TR.get('thin', 1), 0, 1)
ax = np.array([[a['x'], a['z']] for a in anchors])
for px, pz in zip(PX[keep], PZ[keep]):
    if len(ax) and np.min(np.hypot(ax[:, 0] - px, ax[:, 1] - pz)) < 3: continue
    trees.append([round(float(px), 1), round(float(pz), 1), round(float(rng.uniform(0.75, 1.3)), 2)])
tx, tz, tyaw = pose(route, L['truck'])
bx, bz, _ = pose(route, L['bench']['at'], L['bench']['side'])
f = np.array([tx - bx, tz - bz]); f = f / np.hypot(*f)   # the shed's open front faces the truck
shed_yaw = float(math.atan2(-f[0], -f[1]))
fx, fz, _ = pose(route, L['farGate'])

# ---- packing ----
b64 = lambda a: base64.b64encode(a.tobytes()).decode()
# Heights in steps of `quantum` m above the lowest point. Each is stored as how far it is from
# a guess made from the three points already known beside it (west + north - north-west: the
# ground carried on as a plane), which leaves small numbers that pack far smaller. Two bytes
# each, all the low bytes first and then all the high bytes (the high ones are nearly all alike).
quantum = F.get('quantum', 0.04)
q = np.round((H - base) / quantum).astype(np.int64)
guess = np.zeros_like(q)
guess[1:, 1:] = q[1:, :-1] + q[:-1, 1:] - q[:-1, :-1]
guess[0, 1:] = q[0, :-1]; guess[1:, 0] = q[:-1, 0]
resid = q - guess
assert np.abs(resid).max() < 32767
r16 = resid.astype('<i2').view(np.uint8).reshape(-1, 2)
height_bytes = np.concatenate([r16[:, 0], r16[:, 1]])
# The ground: softness (0..63) and the surface (0..3) in one byte, each stored as its step from the point to its west.
packed = ((np.round(np.clip(soft, 0, 1) * 63).astype(np.uint8)) | (surface << 6)).astype(np.int64)
ground_bytes = (np.diff(packed, axis=1, prepend=0) % 256).astype(np.uint8)
out = {
    'id': req['id'], 'name': req['name'],
    'sizeX': size_x, 'sizeZ': size_z, 'cell': cell, 'nx': nx, 'nz': nz,
    'baseHeight': round(base, 2), 'seaLevel': round(shore - base + 0.3, 2) if is_sea.any() else None,
    'quantum': quantum, 'heightSteps': b64(height_bytes), 'ground': b64(ground_bytes),
    'anchors': anchors, 'gates': gates, 'signs': [], 'trees': trees,
    'start': {'x': round(tx, 2), 'z': round(tz, 2), 'yaw': round(tyaw, 3)},
    'bench': {'x': round(bx, 2), 'z': round(bz, 2), 'yaw': round(shed_yaw, 3)},
    'shed': {'x': round(float(bx + f[0] * 0.9), 2), 'z': round(float(bz + f[1] * 0.9), 2), 'yaw': round(shed_yaw, 3)},
    'finish': {'x': round(fx, 2), 'z': round(fz, 2), 'r': 14},
    'route': [[round(float(p[0]), 1), round(float(p[1]), 1)] for p in route[::5]],
    'ways': [{'kind': w['kind'], 'length': int(len(w['line']))} for w in ways],
    'credits': req.get('credits', 'Ground: Scottish Government LiDAR for Scotland (national programme, 50 cm DTM), Open Government Licence v3.0, Crown copyright. Tracks and roads: OpenStreetMap contributors, ODbL.'),
}
json.dump(out, open(out_path, 'w'), separators=(',', ':'))
tracks = sum(len(w['line']) for w in ways if w['track']); roads = sum(len(w['line']) for w in ways if not w['track'])
print(f'{req["name"]}: field {size_x} x {size_z} m, {nx} x {nz} heights, {H.max() - base:.0f} m of height, {len(trees)} trees, {len(anchors)} winch trees, {len(bogs)} bogs')
print(f'{len(ways)} ways graded in: {tracks / 1000:.1f} km of track, {roads / 1000:.1f} km of road; file {os.path.getsize(out_path) / 1e6:.2f} MB')
