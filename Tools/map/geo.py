"""Map projections for the map tools: WGS84 (OpenStreetMap, Copernicus) to and from the British
National Grid (Scotland's LiDAR). wgs_to_osgb is Dead Iron's (reference/dead-iron-64766a9/tools/terrain/geo.py),
copied with the author's permission; osgb_to_wgs inverts it by Newton's method (to a millimetre)."""
import math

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


def osgb_to_wgs(e, n):
    """British National Grid (m) -> WGS84 (lat, lon) degrees: wgs_to_osgb run backwards."""
    lat, lon = 49.0 + (n + 100000.0) / 111200.0, -2.0 + (e - 400000.0) / (111200.0 * math.cos(math.radians(55)))
    for _ in range(20):
        E, N = wgs_to_osgb(lat, lon)
        de, dn = e - E, n - N
        if abs(de) < 1e-4 and abs(dn) < 1e-4:
            break
        d = 1e-5
        e1, n1 = wgs_to_osgb(lat + d, lon)
        e2, n2 = wgs_to_osgb(lat, lon + d)
        a, b, c, dd = (e1 - E) / d, (e2 - E) / d, (n1 - N) / d, (n2 - N) / d
        det = a * dd - b * c
        lat += (dd * de - b * dn) / det
        lon += (-c * de + a * dn) / det
    return lat, lon
