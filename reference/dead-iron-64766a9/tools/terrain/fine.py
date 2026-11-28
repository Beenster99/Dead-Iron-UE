#!/usr/bin/env python3
"""
The second pass over a real place (the pilot of docs/REAL_PLACES_PLAN.md, stage R1): takes the
place file build.py made and gives it

  1. A BARN: the home base, on a level pad beside the main route near its start (the request's
     `barn`: the barn's size is the game's, CONFIG.made.barn). The place along the first `within`
     m of the route, and the side, where the ground under the pad is nearest level already.
  2. FINE GROUND, ONLY WHERE IT IS ROUGH (the owner, 27 Nov 2026: "if it's a general bumble along
     a forest road, that doesn't need a high resolution at all"). The field is cut into squares
     of `tile` grid cells. For each, the true survey (0.5 m in Scotland, 1 m in the US) is laid against the game's grid (what
     a wheel would feel there now) and the difference measured (root mean square, m): that is
     how much of the real ground the grid loses in that square. A square is held fine, on the
     survey's own points, when it loses more than `wayRough` and a track or road crosses it, or
     more than `openRough` on open ground no steeper than `steep`; at most `most` squares, the
     roughest first. Inside such a square the ground IS the survey (a track there is the real
     track, not the graded one); within `blend` m of a neighbour that is not fine it is eased
     into the grid's own ground, so the two meet without a step.

    python3 -I tools/terrain/fine.py tools/terrain/requests/saddell.json <folder of LiDAR tiles> src/world/saddell.json

  3. THE WAYS MOVED ONTO THE REAL TRACKS in those squares (2b below: the mapped lines lie some
     metres off the real benches, which the fine ground shows).

It needs no map of the tracks: where they are is read from the place file's own surface.
The place file is rewritten: its heights now in steps of 2 cm (the fine points and the grid's
points they share must be the very same numbers), with `barn` and `fine` added.
"""
import base64, json, math, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import mosaic

req = json.load(open(sys.argv[1]))
tiles_dir, path = sys.argv[2], sys.argv[3]
d = json.load(open(path))
F, FN, BN = req['field'], req['fine'], req['barn']
nx, nz, cell = d['nx'], d['nz'], d['cell']
size_x, size_z = d['sizeX'], d['sizeZ']
n = nx * nz

# ---- the place as build.py left it ----
raw = np.frombuffer(base64.b64decode(d['heightSteps']), np.uint8)
resid = (raw[:n].astype(np.int32) | (raw[n:].astype(np.int32) << 8)).astype(np.int16).astype(np.int64).reshape(nz, nx)
H = np.cumsum(np.cumsum(resid, 0), 1) * d['quantum']          # m above the field's lowest point
g = np.cumsum(np.frombuffer(base64.b64decode(d['ground']), np.uint8).reshape(nz, nx).astype(np.int64), 1) % 256
soft, surface = (g & 63).astype(np.int64), (g >> 6).astype(np.int64)
gx = np.arange(nx) * cell - size_x / 2
gz = np.arange(nz) * cell - size_z / 2
GX, GZ = np.meshgrid(gx, gz)

# ---- 1. the barn ----
route = np.array(d['route'])                                   # the main route, a point every 5 m
def frame(i, side):
    a, b = route[max(0, i - 1)], route[min(len(route) - 1, i + 1)]
    dx, dz = (b - a) / np.hypot(*(b - a))
    bx, bz = dz * side, -dx * side                             # away from the road, to its left or right
    x, z = route[i] + np.array([bx, bz]) * (BN['gap'] + BN['depth'] / 2)
    yaw = math.atan2(bx, bz)                                   # its open front faces the road
    return x, z, yaw, bx, bz
def out_of(x, z, yaw, bx, bz):
    """How far each grid point is outside the barn's floor (0 on it)."""
    ox, oz = GX - x, GZ - z
    lx = ox * math.cos(yaw) - oz * math.sin(yaw)
    lz = ox * bx + oz * bz
    return np.maximum(np.maximum(np.abs(lx) - BN['width'] / 2, np.abs(lz) - BN['depth'] / 2), 0)
best = None
for i in range(int(BN['from'] / 5), int(BN['within'] / 5)):
    for side in (-1, 1):
        f = frame(i, side)
        if abs(f[0]) > size_x / 2 - 60 or abs(f[1]) > size_z / 2 - 60: continue
        on = out_of(*f) <= 2
        floor = H[int(round((route[i][1] + size_z / 2) / cell)), int(round((route[i][0] + size_x / 2) / cell))]
        # (What is in its way: how far the ground under it is from the road's level there, and any way under it.)
        bad = float(np.abs(H[on] - floor).max()) + 3.0 * float((surface[on] > 0).mean() > 0.02)
        if best is None or bad < best[0]: best = (bad, f, floor, i)
bad, (bx_, bz_, byaw, ax, az), floor, bi = best
out = out_of(bx_, bz_, byaw, ax, az)
flat_to = cell * 1.5
blend = np.clip(1 - (out - flat_to) / BN['margin'], 0, 1); blend = blend * blend * (3 - 2 * blend)
H = H * (1 - blend) + floor * blend
soft[out <= cell] = 2; surface[out <= cell] = 1
d['barn'] = {'x': round(float(bx_), 2), 'z': round(float(bz_), 2), 'yaw': round(byaw, 3)}
print(f'barn {BN["gap"]} m off the route {bi * 5} m along it, the ground under it within {bad:.1f} m of level before')

# ---- the grid in 2 cm steps ----
Q = FN['quantum']
q = np.round(H / Q).astype(np.int64)

# ---- 2. fine ground where it is rough ----
k = int(round(cell / FN['cell']))                              # fine points to a grid cell
T = FN['tile']                                                 # grid cells to a square
across, down = (nx - 1) // T, (nz - 1) // T
assert FN['cell'] == F.get('survey', 0.5), 'fine ground is held on the survey\'s own points'
S = mosaic(tiles_dir, F['e0'], F['n0'], F['e1'], F['n1']).astype(np.float32) - np.float32(d['baseHeight'])
no_return = np.isnan(S)                                        # open water
fn = (nx - 1) * k + 1
S = np.pad(S, ((0, 1), (0, 1)), mode='edge'); no_return = np.pad(no_return, ((0, 1), (0, 1)), mode='edge')
def grid_at_fine(rows, cols):
    """The grid's ground (blended between its points) at fine points."""
    c = np.minimum(cols // k, nx - 2); u = ((cols - c * k) / k)[None, :]
    r = np.minimum(rows // k, nz - 2); v = ((rows - r * k) / k)[:, None]
    Hq = q * Q
    return (Hq[np.ix_(r, c)] * (1 - u) + Hq[np.ix_(r, c + 1)] * u) * (1 - v) + (Hq[np.ix_(r + 1, c)] * (1 - u) + Hq[np.ix_(r + 1, c + 1)] * u) * v
side = T * k + 1
rough = np.zeros((down, across)); water = np.zeros((down, across)); ways = np.zeros((down, across), bool); slope = np.zeros((down, across))
sz, sx = np.gradient(q * Q, cell); steepness = np.hypot(sx, sz)
for tr in range(down):
    for tc in range(across):
        rows = tr * T * k + np.arange(side); cols = tc * T * k + np.arange(side)
        s = S[np.ix_(rows, cols)]; miss = no_return[np.ix_(rows, cols)]
        water[tr, tc] = miss.mean()
        diff = np.where(miss, 0, s - grid_at_fine(rows, cols))
        rough[tr, tc] = math.sqrt(float((diff ** 2).mean()))
        blk = (slice(tr * T, tr * T + T + 1), slice(tc * T, tc * T + T + 1))
        ways[tr, tc] = bool((surface[blk] > 0).any()); slope[tr, tc] = float(steepness[blk].mean())
# (Never the barn's own ground nor the old yard's pad: those are level because they were made so.)
tx = (np.arange(across) + 0.5) * T * cell - size_x / 2; tz = (np.arange(down) + 0.5) * T * cell - size_z / 2
TX, TZ = np.meshgrid(tx, tz)
reach = T * cell * 0.75
made = (np.hypot(TX - bx_, TZ - bz_) < math.hypot(BN['width'], BN['depth']) / 2 + BN['margin'] + reach) | (np.hypot(TX - d['start']['x'], TZ - d['start']['z']) < 20 + reach)
want = ((ways & (rough > FN['wayRough'])) | (~ways & (rough > FN['openRough']) & (slope < FN['steep']))) & (water < 0.01) & ~made
order = np.argsort(-np.where(want, rough * np.where(ways, FN['wayFirst'], 1), -1), axis=None)[:FN['most']]
sel = np.zeros(down * across, bool); sel[order] = True; sel &= want.reshape(-1); sel = sel.reshape(down, across)
print(f'fine squares: {sel.sum()} of {down * across} ({ways.sum()} have a way; {int((sel & ways).sum())} of the fine ones); loss in a square, m: median {np.median(rough):.2f}, the fine ones {rough[sel].min() if sel.any() else 0:.2f} to {rough[sel].max() if sel.any() else 0:.2f}')

# ---- 2b. the ways moved onto the real tracks ----
# The mapped line of a track can lie some metres off the real one. On the grid that did not
# show (build.py cut its own bench on the mapped line). In a fine square the real bench is
# there to see, so there the PAINT of the ways (surface and softness), the route, the gates and
# the winch trees are moved onto it. For each grid point of a way, the place within `reach` m
# that looks most like a track in the survey: nearly level over a wheel track's width, and
# smooth (a made surface, not furrows and tussocks), with a small price per metre moved. Those
# moves are averaged over `smooth` m along the way, so the paint slides and never tears.
SN = req['snap']
def box(a, r):
    p = np.pad(a, r, mode='edge'); c = np.cumsum(np.cumsum(np.pad(p, ((1, 0), (1, 0))), 0), 1); w = 2 * r + 1
    return c[w:, w:] - c[:-w, w:] - c[w:, :-w] + c[:-w, :-w]
def mean(a, r): return box(a, r) / ((2 * r + 1) ** 2)
Sf = np.where(no_return, np.nanmin(S), S).astype(np.float64)
sy, sx2 = np.gradient(mean(Sf, 4), FN['cell'])
hp = Sf - mean(Sf, 2)
cost = np.hypot(sx2, sy) * SN['slope'] + np.sqrt(np.maximum(mean(hp * hp, 4), 0)) * SN['rough']
del sy, sx2, hp, Sf
rr, cc = np.nonzero(surface > 0)
best = np.full(len(rr), 1e9); move = np.zeros((len(rr), 2))
steps = int(SN['reach'] / FN['cell'])
for dz in range(-steps, steps + 1, 2):
    for dx in range(-steps, steps + 1, 2):
        dist = math.hypot(dx, dz) * FN['cell']
        if dist > SN['reach']: continue
        c = cost[np.clip(rr * k + dz, 0, fn - 1), np.clip(cc * k + dx, 0, fn - 1)] + SN['perMetre'] * dist
        m = c < best; best[m] = c[m]; move[m] = [dx * FN['cell'], dz * FN['cell']]
del cost
mx = np.zeros((nz, nx)); mz = np.zeros((nz, nx)); cnt = np.zeros((nz, nx))
mx[rr, cc] = move[:, 0]; mz[rr, cc] = move[:, 1]; cnt[rr, cc] = 1
r_s = int(SN['smooth'] / cell)
cnt = mean(cnt, r_s); mx = np.where(cnt > 1e-4, mean(mx, r_s) / np.maximum(cnt, 1e-9), 0); mz = np.where(cnt > 1e-4, mean(mz, r_s) / np.maximum(cnt, 1e-9), 0)
# (Only in the fine squares, coming in over `ease` m from their edge: outside them the bench is build.py's, on the mapped line.)
in_fine = np.zeros((nz, nx))
for tr in range(down):
    for tc in range(across):
        if sel[tr, tc]: in_fine[tr * T:tr * T + T + 1, tc * T:tc * T + T + 1] = 1
ease = np.clip(2 * mean(in_fine, int(SN['ease'] / cell)) - 1, 0, 1)
mx *= ease; mz *= ease
# The paint: each grid point takes what was painted where it came from.
src_c = np.clip(np.round(np.arange(nx)[None, :] - mx / cell).astype(int), 0, nx - 1)
src_r = np.clip(np.round(np.arange(nz)[:, None] - mz / cell).astype(int), 0, nz - 1)
soft, surface = soft[src_r, src_c], surface[src_r, src_c]
def moved(x, z):
    c = int(np.clip(round((x + size_x / 2) / cell), 0, nx - 1)); r = int(np.clip(round((z + size_z / 2) / cell), 0, nz - 1))
    return round(float(x + mx[r, c]), 2), round(float(z + mz[r, c]), 2)
d['route'] = [list(moved(*p)) for p in d['route']]
for thing in d['anchors'] + d['gates'] + [d['finish']]: thing['x'], thing['z'] = moved(thing['x'], thing['z'])
shift = np.hypot(mx, mz)[rr, cc]
if (shift > 0.1).any(): print(f'ways moved onto the real tracks in the fine squares: by {np.percentile(shift[shift > 0.1], 50):.1f} m at the middle, {shift.max():.1f} m at most')

is_fine = lambda tr, tc: 0 <= tr < down and 0 <= tc < across and sel[tr, tc]
E = FN['blend'] / FN['cell']                                   # the easing's width, in fine points
ramp1 = np.arange(side, dtype=np.float64)
packed = []; index = []
for tr in range(down):
    for tc in range(across):
        if not sel[tr, tc]: continue
        rows = tr * T * k + np.arange(side); cols = tc * T * k + np.arange(side)
        base = grid_at_fine(rows, cols)
        # How far each point is from the nearest neighbouring square that is not fine (edges and corners).
        far = np.full((side, side), 1e9)
        R, C = np.meshgrid(ramp1, ramp1, indexing='ij')
        dr = {-1: R, 0: np.zeros_like(R), 1: side - 1 - R}; dc = {-1: C, 0: np.zeros_like(C), 1: side - 1 - C}
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                if (a or b) and not is_fine(tr + a, tc + b): far = np.minimum(far, np.hypot(dr[a], dc[b]))
        w = np.clip(far / E, 0, 1); w = w * w * (3 - 2 * w)
        # (Where the survey has no return, a pool or a burn's water, the grid's own ground stands.)
        survey = np.where(no_return[np.ix_(rows, cols)], base, S[np.ix_(rows, cols)].astype(np.float64))
        fq = np.round((base + w * (survey - base)) / Q).astype(np.int64)
        # The grid's own points in the square take the fine ground's heights there.
        q[tr * T:tr * T + T + 1, tc * T:tc * T + T + 1] = fq[::k, ::k]
        guess = np.zeros_like(fq)
        guess[1:, 1:] = fq[1:, :-1] + fq[:-1, 1:] - fq[:-1, :-1]; guess[0, 1:] = fq[0, :-1]; guess[1:, 0] = fq[:-1, 0]
        packed.append((fq - guess).reshape(-1)); index.append(tr * across + tc)
# (A shared edge of two fine squares was written by both: by the same rule from the same survey, so alike. Checked:)
fine_all = np.concatenate(packed) if packed else np.zeros(0, np.int64)
assert np.abs(fine_all).max(initial=0) < 32767

def split16(a):
    r16 = a.astype('<i2').view(np.uint8).reshape(-1, 2)
    return base64.b64encode(np.concatenate([r16[:, 0], r16[:, 1]]).tobytes()).decode()
guess = np.zeros_like(q)
guess[1:, 1:] = q[1:, :-1] + q[:-1, 1:] - q[:-1, :-1]; guess[0, 1:] = q[0, :-1]; guess[1:, 0] = q[:-1, 0]
resid = q - guess
assert np.abs(resid).max() < 32767
d['quantum'] = Q
d['heightSteps'] = split16(resid.reshape(-1))
pk = (soft | (surface << 6)).astype(np.int64)
d['ground'] = base64.b64encode((np.diff(pk, axis=1, prepend=0) % 256).astype(np.uint8).tobytes()).decode()
# Each fine square: its heights in the same 2 cm steps, each stored as its step from the same
# guess as the grid's (west + north - north-west, within the square), low bytes then high.
d['fine'] = {'cell': FN['cell'], 'tile': T, 'across': int(across), 'squares': [int(i) for i in index], 'steps': split16(fine_all)}
json.dump(d, open(path, 'w'), separators=(',', ':'))
print(f'file {os.path.getsize(path) / 1e6:.2f} MB')
