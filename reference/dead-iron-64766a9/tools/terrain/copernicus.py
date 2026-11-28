#!/usr/bin/env python3
"""
Gathers the ground for a place where there is no metre survey: the Copernicus GLO-30 surface
model (ESA, 1 arc-second, about 30 m; free to use with credit), in 1 degree tiles of latitude
and longitude, from the public store at copernicus-dem-30m.s3.amazonaws.com. It is a SURFACE
model: where there is forest it is the top of the trees, not the ground under them (there is no
open bare-earth model of this quality outside the countries with a national survey).

The tiles are laid onto the place's UTM grid (`field.utm`; south of the equator the northing has
its 10,000 km added, `field.south`) every `survey.spacing` m, by a smooth (Catmull-Rom) curve
through the 30 m points, so the ground has no facets at the survey's own spacing:

    python3 -I tools/terrain/copernicus.py tools/terrain/requests/yungas.json <folder>

It downloads into <folder> what is not there already and writes <folder>/survey.npy and
survey.json exactly as usgs.py does, which geo.mosaic reads. Needs numpy and tifffile.
"""
import json, math, os, sys, urllib.request
import numpy as np
import tifffile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import utm_to_wgs  # noqa: E402

req = json.load(open(sys.argv[1]))
out_dir = sys.argv[2]
F, SV = req['field'], req['survey']
step = SV['spacing']
pad = SV.get('pad', 8)
e0, n0, e1, n1 = F['e0'] - pad, F['n0'] - pad, F['e1'] + pad, F['n1'] + pad
w, h = int(round((e1 - e0) / step)), int(round((n1 - n0) / step))
os.makedirs(out_dir, exist_ok=True)
zone, south = F['utm'], F.get('south', False)

# Where each of the place's points lies in latitude and longitude.
E = e0 + (np.arange(w) + 0.5) * step
N = n1 - (np.arange(h) + 0.5) * step
EE, NN = np.meshgrid(E, N)
lat, lon = utm_to_wgs(EE, NN - (1e7 if south else 0), zone)


def tile(la, lo):
    """The 1 degree tile whose south-west corner is (la, lo): heights, row 0 the north edge, and its tie point (lon, lat of the first pixel's corner) and pixel size."""
    ns, ew = ('N' if la >= 0 else 'S'), ('E' if lo >= 0 else 'W')
    name = f'Copernicus_DSM_COG_10_{ns}{abs(la):02d}_00_{ew}{abs(lo):03d}_00_DEM'
    path = os.path.join(out_dir, name + '.tif')
    if not os.path.exists(path):
        url = SV['url'].format(name=name)
        print('fetching', url)
        urllib.request.urlretrieve(url, path + '.part'); os.replace(path + '.part', path)
    with tifffile.TiffFile(path) as tf:
        page = tf.pages[0]
        tags = {t.name: t.value for t in page.tags.values()}
        a = page.asarray().astype(np.float64)
        tie, scale = tags['ModelTiepointTag'], tags['ModelPixelScaleTag']
    return a, tie[3], tie[4], scale[0], scale[1]


def cubic(p0, p1, p2, p3, t):
    """Catmull-Rom between p1 and p2, `t` 0..1 of the way."""
    return p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)))


survey = np.full((h, w), np.nan)
for la in range(math.floor(lat.min()), math.floor(lat.max()) + 1):
    for lo in range(math.floor(lon.min()), math.floor(lon.max()) + 1):
        a, x0, y0, dx, dy = tile(la, lo)
        inside = (lat >= la) & (lat < la + 1) & (lon >= lo) & (lon < lo + 1)
        if not inside.any():
            continue
        # (Pixel centres are half a pixel in from the tie point's corner.)
        c = (lon[inside] - x0) / dx - 0.5
        r = (y0 - lat[inside]) / dy - 0.5
        ci, ri = np.floor(c).astype(int), np.floor(r).astype(int)
        tc, tr = c - ci, r - ri
        at = lambda rr, cc: a[np.clip(rr, 0, a.shape[0] - 1), np.clip(cc, 0, a.shape[1] - 1)]
        rows = [cubic(at(ri + k, ci - 1), at(ri + k, ci), at(ri + k, ci + 1), at(ri + k, ci + 2), tc) for k in (-1, 0, 1, 2)]
        survey[inside] = cubic(*rows, tr)
survey = survey.astype(np.float32)
assert np.isfinite(survey).all(), 'the tiles do not cover the field'
np.save(os.path.join(out_dir, 'survey.npy'), survey)
json.dump({'e0': e0, 'n1': n1, 'step': step, 'width': w, 'height': h}, open(os.path.join(out_dir, 'survey.json'), 'w'))
print(f'survey {w} x {h} at {step} m (from the 30 m surface model), {survey.min():.0f} to {survey.max():.0f} m')
