"""The preview panel's layout (Docs/Surfaces.md): a door skin, 100 x 60 cm, flanges folded back 3 cm on every
side, a pressed swage line across it, a dent low on its right. Its wear inputs (edge, cavity, low, dent) are
worked out from that layout here, as B1's bake will work them out from each part's model."""
import numpy as np

from field import spectral, smoothstep

W, H, F = 100.0, 60.0, 3.0          # face (cm) and flange depth
SWAGE_Y = F + H * 0.38               # the pressed line, from the top
DENT = (F + 72.0, F + 41.0, 7.5)     # centre x, y (cm) and radius


def dent_shape(X, Y):
    """A knock's dent (cm, negative in): not a smooth bowl but crumpled sheet. A few flat facets folding into
    each other (the soft upper envelope of tilted planes, so it stays one continuous sheet), a lumpy floor of
    smaller hollows and bulges, the knock's crease (a sharp V in two straight runs, about 1.4 times the
    dent's radius long, the same as the game's own, PR #420), and the sheet round it
    buckled up. dent_bend() says how sharply it is folded where."""
    cx, cy, R = DENT
    x, y = X - cx, Y - cy
    rng = np.random.default_rng(7)
    D = 2.0
    ax, ay = 0.2 * R, -0.12 * R                        # where the knock landed (the deepest point)
    planes = []
    for a in np.sort(rng.random(6) * 2 * np.pi):
        sl = D / R * (0.8 + 0.9 * rng.random())
        planes.append(sl * ((x - ax) * np.cos(a) + (y - ay) * np.sin(a)))
    soft = 0.06                                        # cm: the facets' folds are crisp but not knife edges
    m = np.max(planes, axis=0)
    env = m + soft * np.log(np.sum([np.exp((p - m) / soft) for p in planes], axis=0))
    h = -0.4 * np.logaddexp(0.0, (D - env) / 0.4)       # the hollow eases into the flat sheet at its rim
    inside = np.clip(-h / D, 0.0, 1.0)
    # The floor's lumps: smaller hollows and bulges pressed into the facets.
    for _ in range(7):
        bx, by = (rng.random(2) - 0.5) * 1.3 * R
        br = R * (0.15 + 0.2 * rng.random())
        h = h + (rng.random() - 0.55) * 0.7 * np.exp(-((x - bx) ** 2 + (y - by) ** 2) / (br * br)) * inside

    def seg_dist(px, py, a, b):
        ab = (b[0] - a[0], b[1] - a[1])
        t = np.clip(((px - a[0]) * ab[0] + (py - a[1]) * ab[1]) / (ab[0] ** 2 + ab[1] ** 2), 0.0, 1.0)
        return np.hypot(px - (a[0] + t * ab[0]), py - (a[1] + t * ab[1])), t

    def crease_v(pts, depth, width, kink_end):
        """A sharp linear V along one straight run, deepest at its kink end, nothing at its far end."""
        d, t = seg_dist(x, y, pts[0], pts[1])
        taper = t if kink_end == 1 else 1.0 - t
        return -depth * np.clip(1.0 - d / width, 0.0, 1.0) * taper

    # The crease, as the game draws it (Sim/Condition/Damage.cpp CreaseOf, PR #420): two straight runs A-K-B,
    # each 0.7 R, the kink a little off the middle and pushed sideways, a sharp linear V Wide = clamp(0.08 R,
    # 1.2 cm, 4 cm) either side, half the dent's depth at the kink, tapering to nothing at A and B.
    a0, half = 0.35, 0.7 * R
    ux, uy = np.cos(a0), np.sin(a0)
    mx, my = 0.1 * R, -0.08 * R
    kx = mx + ux * 0.15 * half - uy * 0.14 * half
    ky = my + uy * 0.15 * half + ux * 0.14 * half
    A = (mx - ux * half, my - uy * half)
    B = (mx + ux * half, my + uy * half)
    wide = min(max(0.08 * R, 1.2), 4.0)
    h = h + np.minimum(crease_v([A, (kx, ky)], 0.5 * D, wide, kink_end=1), crease_v([(kx, ky), B], 0.5 * D, wide, kink_end=0))
    # Buckled rim: the sheet pushed up round the hollow in a few ripples.
    r = np.sqrt(x * x + y * y)
    th = np.arctan2(y, x)
    ring = np.exp(-np.square((r - R * (1.05 + 0.12 * np.sin(3 * th + 1.0))) / (0.16 * R)))
    h = h + 0.18 * ring * (0.4 + 0.6 * np.sin(4 * th + 0.4))
    return h


def dent_bend(h, ppcm):
    """How sharply the sheet is folded at each texel of a dent's height field h (cm): its curvature, 0..1."""
    from field import blur_np
    lap = np.abs(np.roll(h, 1, 0) + np.roll(h, -1, 0) + np.roll(h, 1, 1) + np.roll(h, -1, 1) - 4 * h) * ppcm * ppcm
    lap = blur_np(lap, 0.15 * ppcm)                   # a fold cracks the paint a few mm either side of it
    return 0.5 * np.clip((lap - 0.6) / 2.0, 0.0, 1.0)   # a fold reads as half an edge: the wear noise decides where it cracks


def layout(ppcm):
    """Texel grid over the unfolded sheet ((W + 2F) x (H + 2F) cm, y down from the top edge), and the wear
    inputs: X, Y (cm), edge, cavity, low, dent, swage profile (mm, for the shape)."""
    nx, ny = int((W + 2 * F) * ppcm), int((H + 2 * F) * ppcm)
    X, Y = np.meshgrid((np.arange(nx) + 0.5) / ppcm, (np.arange(ny) + 0.5) / ppcm)
    def band(d, w):
        return np.exp(-np.square(d / w))
    # Convex edges: the four folds and the flanges' cut edges; the swage's crown.
    fold = np.minimum.reduce([np.abs(X - F), np.abs(X - (W + F)), np.abs(Y - F), np.abs(Y - (H + F))])
    cut = np.minimum.reduce([X, (W + 2 * F) - X, Y, (H + 2 * F) - Y])
    sw = Y - SWAGE_Y
    edge = np.clip(band(fold, 0.9) + 0.8 * band(cut, 0.5) + 0.6 * band(sw + 0.4, 0.35), 0, 1)
    # Cavities: the swage's lower valley, the inside corners of the folds where the flange meets the frame.
    cavity = np.clip(0.8 * band(sw - 0.9, 0.5) + 0.5 * band(fold - 1.2, 0.6) * (fold > 0.2), 0, 1)
    # Low: the bottom fifth of the face and its bottom flange, where water lies.
    face_y = np.clip((Y - F) / H, 0, 1)
    low = np.clip(smoothstep(0.72, 1.0, face_y) + (Y > H + F) * 1.0, 0, 1)
    wob = spectral(5, 256, 1.6, lo=2)
    low = np.clip(low + 0.15 * (np.interp(X / (W + 2 * F), np.linspace(0, 1, 256), wob[0]) - 0.5), 0, 1)
    # The dent: inside it the paint is stressed (A); along its creases and buckles the sheet was folded sharp,
    # which a curvature bake reads as edge: the paint cracks open there first and rusts (R).
    dh = dent_shape(X, Y)
    dent = np.clip(-dh / 0.8, 0, 1) ** 0.7
    edge = np.clip(edge + dent_bend(dh, ppcm), 0, 1)
    # The swage's shape: a 4 mm step, rounded.
    swage = 4.0 * smoothstep(-0.6, 0.6, -sw) * ((X > F) & (X < W + F) & (Y > F) & (Y < H + F))
    return X, Y, edge, cavity, low, dent, swage
