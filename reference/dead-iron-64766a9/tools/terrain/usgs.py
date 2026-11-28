#!/usr/bin/env python3
"""
Gathers the US survey for a place: the USGS 3DEP 1 m bare-earth terrain model, 10 km tiles in
UTM metres (NAD83), from the public store at prd-tnm.s3.amazonaws.com. Several surveys
(projects) cover the mountains in patches, flown in different years; this lays them into ONE
height map over the place's field (and `pad` m round it):

  - the request's `survey.projects` in order, the first the one trusted most: each later one only
    fills where the earlier ones have nothing;
  - each later survey is first moved up or down by the median of its difference from what is
    already laid where they overlap (they differ by 4 to 16 cm here), so no step shows at a seam;
  - and eased in over `survey.feather` m from the edge of what was there before.

    python3 -I tools/terrain/usgs.py tools/terrain/requests/alpine.json <folder>

It downloads into <folder> what is not there already and writes <folder>/survey.npy (float32,
row 0 the NORTH edge, `survey.spacing` m apart) and <folder>/survey.json (where it lies), which
geo.mosaic reads in place of Scotland's tiles. Needs numpy, tifffile and imagecodecs.
"""
import json, os, sys, urllib.request
import numpy as np
import tifffile

req = json.load(open(sys.argv[1]))
out_dir = sys.argv[2]
F, SV = req['field'], req['survey']
step = SV['spacing']
pad = SV.get('pad', 8)
e0, n0, e1, n1 = F['e0'] - pad, F['n0'] - pad, F['e1'] + pad, F['n1'] + pad
w, h = int(round((e1 - e0) / step)), int(round((n1 - n0) / step))
os.makedirs(out_dir, exist_ok=True)

def tile(project, x, y):
    """One 10 km tile of one project, as an array with its top-left corner (E, N)."""
    # (A project may be named with its own file names, [project, name], where they differ from the usual.)
    project, form = project if isinstance(project, list) else (project, SV['name'])
    name = form.format(zone=SV['zone'], x=x, y=y, project=project)
    path = os.path.join(out_dir, name)
    if not os.path.exists(path):
        url = SV['url'].format(project=project, name=name)
        print('fetching', url)
        try: urllib.request.urlretrieve(url, path + '.part'); os.replace(path + '.part', path)
        except Exception as err: print('  none:', err); return None
    with tifffile.TiffFile(path) as tf:
        page = tf.pages[0]
        tags = {t.name: t.value for t in page.tags.values()}
        a = page.asarray().astype(np.float32)
        tie, scale = tags['ModelTiepointTag'], tags['ModelPixelScaleTag']
    assert abs(scale[0] - step) < 1e-6 and abs(scale[1] - step) < 1e-6, f'{name}: not {step} m'
    a[~np.isfinite(a) | (a < -1000)] = np.nan
    return a, round(tie[3], 3), round(tie[4], 3)

survey = np.full((h, w), np.nan, np.float32)
xs = range(int(e0 // 10000), int((e1 - 1) // 10000) + 1)
ys = range(int(n0 // 10000) + 1, int((n1 - 1) // 10000) + 2)  # (a tile is named by its NORTH edge)
for project in SV['projects']:
    layer = np.full((h, w), np.nan, np.float32)
    for x in xs:
        for y in ys:
            got = tile(project, x, y)
            if got is None: continue
            a, te, tn = got
            # (Pixel centres: the tie point is the top-left corner of the first pixel.)
            c0 = int(round((e0 - te) / step)); r0 = int(round((tn - n1) / step))
            rs, cs = slice(max(0, r0), min(a.shape[0], r0 + h)), slice(max(0, c0), min(a.shape[1], c0 + w))
            if rs.start >= rs.stop or cs.start >= cs.stop: continue
            part = a[rs, cs]
            lr, lc = slice(rs.start - r0, rs.stop - r0), slice(cs.start - c0, cs.stop - c0)
            have = np.isfinite(part)
            layer[lr, lc][have] = part[have]
    got = np.isfinite(layer)
    if isinstance(project, list): project = project[0]
    if not got.any(): print(project, 'covers none of it'); continue
    had = np.isfinite(survey)
    both = got & had
    shift = float(np.median((survey - layer)[both])) if both.sum() > 1000 else 0.0
    layer += shift
    # Where the new survey fills a hole, the old survey's points just round the hole (where both
    # have the ground) are eased toward the new one's over `feather` m, so the two meet smoothly.
    fill = got & ~had
    if had.any() and fill.any():
        dist = np.where(fill, 0, 1e9).astype(np.float32)
        reach = max(1, int(SV.get('feather', 6) / step))
        for _ in range(reach):  # (a short distance by repeated spreading: cheap at a few metres)
            d = dist.copy()
            d[1:, :] = np.minimum(d[1:, :], dist[:-1, :] + 1); d[:-1, :] = np.minimum(d[:-1, :], dist[1:, :] + 1)
            d[:, 1:] = np.minimum(d[:, 1:], dist[:, :-1] + 1); d[:, :-1] = np.minimum(d[:, :-1], dist[:, 1:] + 1)
            dist = d
        wnew = np.clip(1 - dist / reach, 0, 1)
        ease = both & (wnew > 0)
        survey[ease] = survey[ease] * (1 - wnew[ease]) + layer[ease] * wnew[ease]
    survey[fill] = layer[fill]
    print(f'{project}: {got.mean():.0%} of the field, laid {shift:+.3f} m to agree, filled {fill.mean():.0%}')
gap = ~np.isfinite(survey)
if gap.any():
    # (Any hole left, a pond with no return or a gap between surveys: the mean of the ground round it.)
    print(f'holes: {gap.mean():.3%}, filled from round them')
    filled = np.where(gap, np.nanmean(survey), survey)
    for _ in range(64):
        sm = (np.roll(filled, 1, 0) + np.roll(filled, -1, 0) + np.roll(filled, 1, 1) + np.roll(filled, -1, 1)) / 4
        filled = np.where(gap, sm, filled)
    survey = filled.astype(np.float32)
np.save(os.path.join(out_dir, 'survey.npy'), survey)
json.dump({'e0': e0, 'n1': n1, 'step': step, 'width': w, 'height': h}, open(os.path.join(out_dir, 'survey.json'), 'w'))
print(f'survey {w} x {h} at {step} m, {np.nanmin(survey):.0f} to {np.nanmax(survey):.0f} m')
