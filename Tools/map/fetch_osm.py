#!/usr/bin/env python3
"""Fetch OpenStreetMap's data for the estate: tracks, roads, streams, woods, buildings, walls.

    python3 -I Tools/map/fetch_osm.py [Tools/map/estate.json] [--cache build/map/osm]

Calls the OpenStreetMap API's map call over the field (with 300 m to spare round it) in pieces,
halving any piece the API says is too big, and writes the ways the map tools use to
<cache>/osm.json: each way's id, tags and points in British National Grid metres. The raw XML is
kept beside it. (c) OpenStreetMap contributors, ODbL 1.0: not committed; build_ground.py writes
what it draws from it (lines and areas on the map's own grid) into Data/Maps/Estate, credited.
"""
import argparse, json, os, re, sys, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from geo import osgb_to_wgs, wgs_to_osgb  # noqa: E402

UA = "DeadIronUE-map-tools/1.0 (non-commercial game map build)"
KEEP = ("highway", "waterway", "natural", "landuse", "building", "barrier", "bridge", "ford",
        "man_made", "historic", "ruins", "wetland", "water", "place", "leisure", "power")
SPARE = 300.0


def get(url):
    for k in range(5):
        try:
            rq = urllib.request.Request(url, headers={"User-Agent": UA})
            with urllib.request.urlopen(rq, timeout=180) as r:
                return 200, r.read().decode("utf8")
        except urllib.error.HTTPError as ex:
            if ex.code in (400, 509):
                return ex.code, ""
            time.sleep(3 * 2 ** k)
        except Exception:
            time.sleep(3 * 2 ** k)
    raise RuntimeError("could not fetch " + url)


def fetch_box(tpl, w, s, e, n, out, depth=0):
    code, txt = get(tpl.format(w=w, s=s, e=e, n=n))
    if code != 200:
        if depth > 5:
            raise RuntimeError("OSM piece still too big at depth %d" % depth)
        mx, my = (w + e) / 2, (s + n) / 2
        for bw, bs, be, bn in ((w, s, mx, my), (mx, s, e, my), (w, my, mx, n), (mx, my, e, n)):
            fetch_box(tpl, bw, bs, be, bn, out, depth + 1)
        return
    out.append(txt)
    time.sleep(1.0)


def parse(texts):
    nodes, ways, rels = {}, {}, {}
    for txt in texts:
        for m in re.finditer(r'<node id="(-?\d+)"([^>]*?)(/>|>(.*?)</node>)', txt, re.S):
            at = m.group(2)
            la = float(re.search(r'lat="([-\d.]+)"', at).group(1))
            lo = float(re.search(r'lon="([-\d.]+)"', at).group(1))
            tags = dict(re.findall(r'<tag k="([^"]+)" v="([^"]*)"', m.group(4) or ""))
            nodes[m.group(1)] = (la, lo, tags)
        for m in re.finditer(r'<way id="(\d+)".*?</way>', txt, re.S):
            b = m.group(0)
            ways[m.group(1)] = (dict(re.findall(r'<tag k="([^"]+)" v="([^"]*)"', b)), re.findall(r'<nd ref="(-?\d+)"', b))
        for m in re.finditer(r'<relation id="(\d+)".*?</relation>', txt, re.S):
            b = m.group(0)
            rels[m.group(1)] = (dict(re.findall(r'<tag k="([^"]+)" v="([^"]*)"', b)),
                                re.findall(r'<member type="way" ref="(\d+)" role="([^"]*)"', b))
    return nodes, ways, rels


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("request", nargs="?", default=os.path.join(HERE, "estate.json"))
    ap.add_argument("--cache", default=os.path.join(REPO, "build", "map", "osm"))
    a = ap.parse_args()
    req = json.load(open(a.request))
    F, O = req["field"], req["osm"]
    os.makedirs(a.cache, exist_ok=True)
    raw = os.path.join(a.cache, "raw")
    os.makedirs(raw, exist_ok=True)
    texts = []
    files = sorted(f for f in os.listdir(raw) if f.endswith(".xml"))
    if files:
        texts = [open(os.path.join(raw, f), encoding="utf8").read() for f in files]
    else:
        s, w = osgb_to_wgs(F["e0"] - SPARE, F["n0"] - SPARE)
        n, e = osgb_to_wgs(F["e1"] + SPARE, F["n1"] + SPARE)
        s2, e2 = osgb_to_wgs(F["e1"] + SPARE, F["n0"] - SPARE)
        n2, w2 = osgb_to_wgs(F["e0"] - SPARE, F["n1"] + SPARE)
        w, e, s, n = min(w, w2), max(e, e2), min(s, s2), max(n, n2)
        k = int(O.get("pieces", 4))
        for i in range(k):
            for j in range(k):
                fetch_box(O["url"], w + (e - w) * i / k, s + (n - s) * j / k, w + (e - w) * (i + 1) / k,
                          s + (n - s) * (j + 1) / k, texts)
        for i, t in enumerate(texts):
            open(os.path.join(raw, "piece_%03d.xml" % i), "w", encoding="utf8").write(t)
    nodes, ways, rels = parse(texts)
    grid = {}

    def pt(r):
        if r not in grid:
            la, lo, _ = nodes[r]
            grid[r] = tuple(round(v, 2) for v in wgs_to_osgb(la, lo))
        return grid[r]

    out_ways = []
    for wid, (tags, refs) in ways.items():
        if not any(k in tags for k in KEEP):
            continue
        pts = [pt(r) for r in refs if r in nodes]
        if len(pts) >= 2:
            out_ways.append({"id": wid, "tags": tags, "pts": pts, "closed": len(refs) > 2 and refs[0] == refs[-1]})
    # Multipolygon relations (woods, lochs): their outer ways, joined, as closed areas.
    out_areas = []
    for rid, (tags, members) in rels.items():
        if tags.get("type") != "multipolygon" or not any(k in tags for k in KEEP):
            continue
        rings = []
        for ref, role in members:
            if ref in ways:
                pts = [pt(r) for r in ways[ref][1] if r in nodes]
                if len(pts) >= 2:
                    rings.append({"role": role or "outer", "pts": pts})
        out_areas.append({"id": rid, "tags": tags, "rings": rings})
    out_nodes = []
    for nid, (la, lo, tags) in nodes.items():
        if any(k in tags for k in KEEP):
            out_nodes.append({"id": nid, "tags": tags, "pt": pt(nid)})
    out = {"credits": "(c) OpenStreetMap contributors, ODbL 1.0", "ways": out_ways, "relations": out_areas, "nodes": out_nodes}
    json.dump(out, open(os.path.join(a.cache, "osm.json"), "w"))
    print("osm: %d ways, %d multipolygons, %d tagged nodes from %d pieces" % (len(out_ways), len(out_areas), len(out_nodes), len(texts)))


if __name__ == "__main__":
    main()
