import json, math, os, re
import numpy as np
from PIL import Image
Image.MAX_IMAGE_PIXELS = None

def wgs_to_osgb(lat, lon):
    """WGS84 degrees -> OSGB36 British National Grid (m), by the standard 7-parameter shift (good to about 5 m)."""
    a, b = 6378137.0, 6356752.3141
    e2 = 1 - b * b / (a * a)
    p, l = math.radians(lat), math.radians(lon)
    nu = a / math.sqrt(1 - e2 * math.sin(p) ** 2)
    x, y, z = nu * math.cos(p) * math.cos(l), nu * math.cos(p) * math.sin(l), nu * (1 - e2) * math.sin(p)
    tx, ty, tz, s = -446.448, 125.157, -542.060, 20.4894e-6
    rx, ry, rz = (math.radians(v / 3600) for v in (-0.1502, -0.2470, -0.8421))
    x2 = tx + (1 + s) * x - rz * y + ry * z
    y2 = ty + rz * x + (1 + s) * y - rx * z
    z2 = tz - ry * x + rx * y + (1 + s) * z
    a, b = 6377563.396, 6356256.909
    e2 = 1 - b * b / (a * a)
    pp = math.hypot(x2, y2)
    p = math.atan2(z2, pp * (1 - e2))
    for _ in range(8):
        nu = a / math.sqrt(1 - e2 * math.sin(p) ** 2)
        p = math.atan2(z2 + e2 * nu * math.sin(p), pp)
    l = math.atan2(y2, x2)
    F0, p0, l0, N0, E0 = 0.9996012717, math.radians(49), math.radians(-2), -100000.0, 400000.0
    n = (a - b) / (a + b)
    nu = a * F0 / math.sqrt(1 - e2 * math.sin(p) ** 2)
    rho = a * F0 * (1 - e2) * (1 - e2 * math.sin(p) ** 2) ** -1.5
    eta2 = nu / rho - 1
    M = b * F0 * ((1 + n + 1.25 * n * n + 1.25 * n ** 3) * (p - p0) - (3 * n + 3 * n * n + 21 / 8 * n ** 3) * math.sin(p - p0) * math.cos(p + p0) + (15 / 8 * n * n + 15 / 8 * n ** 3) * math.sin(2 * (p - p0)) * math.cos(2 * (p + p0)) - 35 / 24 * n ** 3 * math.sin(3 * (p - p0)) * math.cos(3 * (p + p0)))
    I = M + N0
    II = nu / 2 * math.sin(p) * math.cos(p)
    III = nu / 24 * math.sin(p) * math.cos(p) ** 3 * (5 - math.tan(p) ** 2 + 9 * eta2)
    IIIA = nu / 720 * math.sin(p) * math.cos(p) ** 5 * (61 - 58 * math.tan(p) ** 2 + math.tan(p) ** 4)
    IV = nu * math.cos(p)
    V = nu / 6 * math.cos(p) ** 3 * (nu / rho - math.tan(p) ** 2)
    VI = nu / 120 * math.cos(p) ** 5 * (5 - 18 * math.tan(p) ** 2 + math.tan(p) ** 4 + 14 * eta2 - 58 * math.tan(p) ** 2 * eta2)
    d = l - l0
    return E0 + IV * d + V * d ** 3 + VI * d ** 5, I + II * d * d + III * d ** 4 + IIIA * d ** 6

def wgs_to_utm(lat, lon, zone):
    """WGS84 degrees -> UTM metres in `zone` (north), by the Krueger series (to a millimetre). NAD83,
    which the US survey is in, lies within a metre or two of WGS84: well inside a mapped line's own error."""
    a, f = 6378137.0, 1 / 298.257223563
    n = f / (2 - f); A = a / (1 + n) * (1 + n * n / 4 + n ** 4 / 64)
    al = (n / 2 - 2 * n * n / 3 + 5 * n ** 3 / 16, 13 * n * n / 48 - 3 * n ** 3 / 5, 61 * n ** 3 / 240)
    p, l = math.radians(lat), math.radians(lon - (zone * 6 - 183))
    e = 2 * math.sqrt(n) / (1 + n)
    t = math.sinh(math.atanh(math.sin(p)) - e * math.atanh(e * math.sin(p)))
    xi, eta = math.atan2(t, math.cos(l)), math.atanh(math.sin(l) / math.sqrt(1 + t * t))
    E = eta + sum(al[j] * math.cos(2 * (j + 1) * xi) * math.sinh(2 * (j + 1) * eta) for j in range(3))
    N = xi + sum(al[j] * math.sin(2 * (j + 1) * xi) * math.cosh(2 * (j + 1) * eta) for j in range(3))
    return 500000 + 0.9996 * A * E, 0.9996 * A * N

def utm_to_wgs(E, N, zone):
    """UTM metres in `zone` (north; for the south take the 10,000 km off N first) -> WGS84 degrees, by
    the Krueger series. Works on numpy arrays as on numbers."""
    import numpy as np
    a, f = 6378137.0, 1 / 298.257223563
    n = f / (2 - f); A = a / (1 + n) * (1 + n * n / 4 + n ** 4 / 64)
    be = (n / 2 - 2 * n * n / 3 + 37 * n ** 3 / 96, n * n / 48 + n ** 3 / 15, 17 * n ** 3 / 480)
    de = (2 * n - 2 * n * n / 3 - 2 * n ** 3, 7 * n * n / 3 - 8 * n ** 3 / 5, 56 * n ** 3 / 15)
    xi = np.asarray(N, dtype=np.float64) / (0.9996 * A)
    eta = (np.asarray(E, dtype=np.float64) - 500000) / (0.9996 * A)
    xp = xi - sum(be[j] * np.sin(2 * (j + 1) * xi) * np.cosh(2 * (j + 1) * eta) for j in range(3))
    ep = eta - sum(be[j] * np.cos(2 * (j + 1) * xi) * np.sinh(2 * (j + 1) * eta) for j in range(3))
    chi = np.arcsin(np.sin(xp) / np.cosh(ep))
    lat = chi + sum(de[j] * np.sin(2 * (j + 1) * chi) for j in range(3))
    lon = (zone * 6 - 183) + np.degrees(np.arctan2(np.sinh(ep), np.cos(xp)))
    return np.degrees(lat), lon

def projection(req):
    """The request's grid: British National Grid unless it names a UTM zone (`field.utm`; `field.south`:
    south of the equator, the northing with its 10,000 km added, as the zone's own maps give it)."""
    zone = req['field'].get('utm')
    south = 1e7 if req['field'].get('south') else 0
    if not zone: return wgs_to_osgb
    def to(lat, lon):
        e, n = wgs_to_utm(lat, lon, zone)
        return e, n + south
    return to

def load_osm(path, to_grid=wgs_to_osgb):
    """Ways with a highway tag: (kind, name, [(E, N)...])."""
    txt = open(path, encoding='utf8').read()
    nodes = {m.group(1): to_grid(float(m.group(2)), float(m.group(3))) for m in re.finditer(r'<node id="(\d+)"[^>]*? lat="([-\d.]+)" lon="([-\d.]+)"', txt)}
    ways = []
    for m in re.finditer(r'<way id="(\d+)".*?</way>', txt, re.S):
        body = m.group(0)
        tags = dict(re.findall(r'<tag k="([^"]+)" v="([^"]*)"', body))
        pts = [nodes[r] for r in re.findall(r'<nd ref="(\d+)"', body) if r in nodes]
        ways.append((m.group(1), tags, pts))
    return ways

def mosaic(tiles_dir, e0, n0, e1, n1, step=1):
    """Heights over [e0, e1) x [n0, n1) from the 1 km tiles, every `step` of their 0.5 m cells. Row 0 is the NORTH edge.
    A folder with a survey.npy (made by usgs.py) is read instead: its own spacing, cut to the field."""
    if os.path.exists(f'{tiles_dir}/survey.json'):
        m = json.load(open(f'{tiles_dir}/survey.json'))
        a = np.load(f'{tiles_dir}/survey.npy', mmap_mode='r')
        c0, r0 = int(round((e0 - m['e0']) / m['step'])), int(round((m['n1'] - n1) / m['step']))
        w, h = int(round((e1 - e0) / m['step'])), int(round((n1 - n0) / m['step']))
        assert c0 >= 0 and r0 >= 0 and c0 + w <= m['width'] and r0 + h <= m['height'], 'the survey does not cover the field'
        return np.array(a[r0:r0 + h:step, c0:c0 + w:step], dtype=np.float32)
    w, h = int((e1 - e0) / 0.5 / step), int((n1 - n0) / 0.5 / step)
    out = np.full((h, w), np.nan, dtype=np.float32)
    for te in range(int(e0 // 1000), int((e1 - 1) // 1000) + 1):
        for tn in range(int(n0 // 1000), int((n1 - 1) // 1000) + 1):
            name = f'{tiles_dir}/NR{te - 100:02d}{tn - 600:02d}.tif'
            try: a = np.array(Image.open(name))
            except FileNotFoundError: continue
            a = np.where(a < -1000, np.nan, a)
            # tile: origin top-left (te*1000, tn*1000+1000), 0.5 m
            for_r = np.arange(h); for_c = np.arange(w)
            E = e0 + (for_c + 0.5) * 0.5 * step; N = n1 - (for_r + 0.5) * 0.5 * step
            cs = np.where((E >= te * 1000) & (E < te * 1000 + 1000))[0]; rs = np.where((N >= tn * 1000) & (N < tn * 1000 + 1000))[0]
            if not len(cs) or not len(rs): continue
            ci = ((E[cs] - te * 1000) / 0.5).astype(int); ri = ((tn * 1000 + 1000 - N[rs]) / 0.5).astype(int)
            out[np.ix_(rs, cs)] = a[np.ix_(ri, ci)]
    return out
