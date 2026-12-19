#!/usr/bin/env python3
"""The map baker's own checks, offline (CI's mapbaker job; Docs/MapBaker.md):

  - the National Grid letters and the survey tiles' names give the right boxes, best survey first;
  - the shortening squashes and unsquashes exactly, and only the sizes and shortenings the menu offers bake;
  - a survey tile is sampled exactly (a plane stays a plane) and its no-data stays no survey;
  - the seam between LiDAR and the 30 m fill fades from 0 to 1 over SEAM metres;
  - the seed's detail is the same for the same seed and different for another;
  - the yard lands on level ground beside a track, not on it;
  - a whole bake, with the downloads stood in for by a made-up hillside, ends in a map pack the game reads:
    map.json baked into /Game/Maps/Baked, every ground chunk, the yard where the baker put it.

    python3 Tools/mapbaker/test_bake.py [--keep <dir>]

--keep leaves the whole bake's pack in <dir>/test-hill, for SimTest/Map/baked_pack_check.cpp to load with the
game's own readers (CI does).
"""
import json
import os
import sys
import tempfile
import types

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake as B  # noqa: E402

FAILS = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what, flush=True)
    if not ok:
        FAILS.append(what)


def grid():
    print("National Grid and survey tiles")
    check(B.square_origin("NR") == (100000, 600000), "NR is at 100 km, 600 km")
    check(B.square_origin("NO") == (300000, 700000), "NO is at 300 km, 700 km")
    check(B.square_origin("HY") == (300000, 1000000), "HY is at 300 km, 1000 km")
    check(B.tile_box("x/NR7633_50cm_DTM_ScotlandNationalLiDAR.tif") == (176000, 633000, 177000, 634000),
          "a national 1 km tile")
    check(B.tile_box("x/NN80SW_50CM_DTM_PHASE4.tif") == (280000, 700000, 285000, 705000), "a 5 km quarter")
    check(B.tile_box("x/HY20_1M_DTM_PHASE1.tif") == (320000, 1000000, 330000, 1010000), "a 10 km tile")
    check(B.tile_box("x/readme.txt") is None, "not a tile")
    check(B.tile_rank("lidar/national-lidar-programme/a.tif") < B.tile_rank("lidar/phase-4/NN80SW_50CM_DTM_PHASE4.tif")
          < B.tile_rank("lidar/phase-1/HY20_1M_DTM_PHASE1.tif"), "national first, then 50 cm, then 1 m")


def plan():
    print("The square and the shortening")
    p = B.Plan(315234, 791777, 6000, 0.5)
    check((p.ec, p.nc) == (315000, 792000), "centred on whole kilometres")
    check((p.e1 - p.e0, p.re1 - p.re0) == (6000, 12000), "6 km of game is 12 km of Britain at a half")
    e, n = p.squash(*p.real(317000.0, 790500.0))
    check(abs(e - 317000) < 1e-9 and abs(n - 790500) < 1e-9, "squash undoes real")
    check(p.squash(p.re1, p.rn0) == (p.e1, p.n0), "the real square's corner is the game square's")
    for size, k in ((5000, 1.0), (6000, 0.6)):
        try:
            B.Plan(300000, 700000, size, k)
            check(False, "%d m at %g refused" % (size, k))
        except B.Failed:
            check(True, "%d m at %g refused" % (size, k))
    check(B.ident_from("  My Grampians! ") == "my-grampians", "a map's id from its name")
    check(B.ident_from("!!!") == "map", "a name with no letters")
    check(len(B.ident_from("a" * 60)) == 40, "ids are at most 40 long")
    check(B.grid_ref("NO 150 910") == (315050.0, 791050.0), "a grid reference to 100 m")
    check(B.grid_ref("nr7633") == (176500.0, 633500.0), "a grid reference to 1 km, lower case")
    check(B.grid_ref("NO1") is None and B.grid_ref("Braemar") is None, "not grid references")
    e, n, _ = B.find_place("57.006, -3.395")
    check(abs(e - 315370) < 30 and abs(n - 791404) < 30, "latitude, longitude")


def sampling():
    print("Sampling a survey tile")
    # A plane on a 2 m tile: bilinear is exact on it.
    yy, xx = np.mgrid[0:50, 0:60].astype(np.float32)
    arr = 100 + 0.5 * xx * 2 - 0.25 * yy * 2
    tie_e, tie_n = 1000.0, 2000.0
    E = np.array([1010.0, 1050.3, 1101.0]); N = np.array([1990.0, 1951.7, 1910.0])
    v = B.sample_tile(arr, tie_e, tie_n, 2.0, E, N)
    want = 100 + 0.5 * ((E - tie_e) - 1) - 0.25 * ((tie_n - N) - 1)
    check(np.allclose(v, want, atol=1e-3), "a plane stays a plane")
    off = B.sample_tile(arr, tie_e, tie_n, 2.0, np.array([900.0, 1300.0]), np.array([1990.0, 1990.0]))
    check(np.isnan(off).all(), "off the tile: no survey")
    arr[20, 20] = -9999
    hole = B.sample_tile(arr, tie_e, tie_n, 2.0, np.array([1041.5]), np.array([1958.5]))
    check(np.isnan(hole).all(), "next to no-data: no survey")
    # Wider than tall (Copernicus north of 50 degrees).
    w = B.sample_tile(arr, 0.0, 0.0, 2.0, np.array([21.0]), np.array([-5.0]), 1.0)
    check(abs(w[0] - (100 + 0.5 * 2 * 10 - 0.25 * 2 * 4.5)) < 1e-3, "pixels wider than tall")


def seam():
    print("The seam between survey and fill")
    gap = np.zeros((600, 600), bool)
    gap[:, 300:] = True
    t = B.seam_fade(gap)
    check((t[gap] == 0).all(), "nothing of the survey in the gap")
    check((t[:, :150] == 1).all(), "all survey well away from it")
    row = t[300, :300][::-1]
    check(bool(np.all(np.diff(row) >= -1e-6)), "rises steadily away from the gap")
    mid = t[300, 300 - int(B.SEAM / 2) - 10]
    check(0.2 < mid < 0.8, "half way across the seam, about half (%.2f)" % mid)
    step = np.abs(np.diff(t[300, :300])).max()
    check(step < 0.05, "no step anywhere in it (largest %.3f per metre)" % step)


def detail():
    print("Detail from the seed")
    a, b, c = B.detail((300, 400), 5), B.detail((300, 400), 5), B.detail((300, 400), 6)
    check(np.array_equal(a, b), "the same seed, the same ground")
    check(not np.allclose(a, c), "another seed, other ground")
    check(0.2 < a.std() < 3.0 and np.abs(a).max() < 8, "metres of it, not tens (sd %.2f)" % a.std())
    check(np.abs(np.diff(a, axis=1)).max() < 0.5, "smooth: under 0.5 m from one metre to the next")


def hillside(p, seed=3):
    """A made-up square: a slope with a level shelf beside a track, a burn down it."""
    W = int(p.size)
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    H = 80 + 0.06 * xx + 0.04 * yy + B.detail((W, W), seed) * 4
    cx, cy = W // 2 + 200, W // 2 - 150
    shelf = (np.abs(xx - cx) < 90) & (np.abs(yy - cy) < 90)
    H[shelf] = 80 + 0.06 * cx + 0.04 * cy
    track = [(p.e0 + 300 + k * 20.0, p.n1 - (cy + 52.0)) for k in range(int((W - 600) / 20))]
    burn = [(p.e0 + 400.0, p.n1 - 300 - k * 20.0) for k in range(int((W - 600) / 20))]
    osm = {"credits": "test", "ways": [
        {"id": 1, "tags": {"highway": "track"}, "pts": track, "closed": False},
        {"id": 2, "tags": {"waterway": "stream"}, "pts": burn, "closed": False},
        # (A hill path over the burn: Docs/Trails.md.)
        {"id": 3, "tags": {"highway": "path", "sac_scale": "mountain_hiking"},
         "pts": [(p.e0 + 250.0 + k * 15.0, p.n1 - 900.0 - k * 6.0) for k in range(60)], "closed": False}],
        "relations": [], "nodes": []}
    return H, osm, (p.e0 + cx, p.n1 - cy)


def yard():
    print("The yard")
    p = B.Plan(250000, 750000, 4000, 1.0)
    H, osm, (se, sn) = hillside(p)
    ye, yn, toward, fall = B.find_yard(p, H, osm)
    check(abs(ye - se) < 100 and abs(yn - sn) < 100, "on the level shelf (%.0f, %.0f from its middle)" % (ye - se, yn - sn))
    d = min(np.hypot(e - ye, n - yn) for e, n in osm["ways"][0]["pts"])
    check(40 <= d <= 65, "beside the track, not on it (%.0f m)" % d)
    check(fall < 2.0, "level across its pad (%.1f m)" % fall)
    check(abs(toward[1] - (sn - 52)) < 15, "facing the way out onto the track")


def regions():
    print("Tree regions")
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "map"))
    import make_trees as MT
    for name, e, n, want in (("Saddell", 176000, 632000, "west"), ("Braemar", 315000, 791000, "east"),
                             ("Aviemore", 289000, 812000, "east"), ("Fort William", 210000, 774000, "west"),
                             ("Galloway", 250000, 580000, "west"), ("Rannoch", 250000, 750000, "east")):
        check(MT.region_of(e, n) == want, "%s: %s" % (name, want))


def whole_bake(keep=None):
    print("A whole bake (downloads stood in for)")
    with tempfile.TemporaryDirectory() as tmp:
        maps = keep or os.path.join(tmp, "Maps")
        p0 = B.Plan(250000, 750000, 4000, 1.0)
        H, osm, _ = hillside(p0)
        osm = with_buildings(p0, osm)

        def fake_osm(plan, cache):
            d = os.path.join(cache, "osm")
            os.makedirs(d, exist_ok=True)
            json.dump(osm, open(os.path.join(d, "osm.json"), "w"))
            return osm

        def fake_survey(plan, cache, seed, progress):
            C = np.ones(H.shape, np.uint8)
            return H.copy(), C, {"national"}
        # The canopy map stood in for: a plantation block west of the middle, a few lone trees.
        cache = os.path.join(tmp, "cache", "%d_%d_%d_%g" % (p0.ec, p0.nc, p0.size, p0.k))
        os.makedirs(cache, exist_ok=True)
        n = int(p0.size / 2) + 1
        canopy = np.zeros((n, n), np.uint8)
        canopy[400:700, 200:500] = 14
        canopy[1200:1600:37, 1200:1600:41] = 9
        np.save(os.path.join(cache, "canopy_2m.npy"), canopy)
        def fake_weather(pack, lat, lon, cache):
            os.makedirs(os.path.join(pack, "Weather"), exist_ok=True)
            open(os.path.join(pack, "Weather", "records.bin"), "wb").write(b"DIWR")
            return True
        real = (B.fetch_osm, B.survey, B.fetch_weather)
        B.fetch_osm, B.survey, B.fetch_weather = fake_osm, fake_survey, fake_weather
        try:
            args = types.SimpleNamespace(lat=None, lon=None, e=250000.0, n=750000.0, size=4000, shorten=1.0, seed=11,
                                         name="Test Hill", place="", id="", out=maps,
                                         cache=os.path.join(tmp, "cache"))
            out = B.bake(args)
        finally:
            B.fetch_osm, B.survey, B.fetch_weather = real
        check(os.path.basename(out) == "test-hill" and not os.path.exists(out + ".baking"), "landed in Maps/test-hill")
        mp = json.load(open(os.path.join(out, "map.json")))
        check(mp["id"] == "test-hill" and mp["baked"] and mp["level"] == "/Game/Maps/Baked" and mp["format"] == 1,
              "map.json: a baked map drawn in /Game/Maps/Baked")
        check(mp["seed"] == 11 and mp["shorten"] == 1.0 and mp["place"]["size"] == 4000, "keeps its seed and square")
        check(any("LiDAR" in c for c in mp["credits"]) and any("OpenStreetMap" in c for c in mp["credits"]),
              "credits the survey and OpenStreetMap")
        check(any("ERA5" in c for c in mp["credits"]) and os.path.exists(os.path.join(out, "Weather", "records.bin")),
              "the place's weather records, credited")
        t = json.load(open(os.path.join(out, "Trees", "trees.json")))
        tc = sorted(f for f in os.listdir(os.path.join(out, "Trees")) if f.startswith("t_"))
        check(len(tc) == 16 and t["counts"]["total"] > 1000, "trees in every chunk's file (%d of them)" % t["counts"]["total"])
        # (The test square is by Loch Rannoch: east of the Great Glen, so pinewood rules.)
        cn = t["counts"]
        check(cn.get("spruce", 0) + cn.get("pine", 0) > cn["total"] / 2, "the block planted mostly with conifers")
        check(cn.get("pine", 0) > cn["total"] / 5, "east of the Great Glen, much of it pine (%d of %d)" % (cn.get("pine", 0), cn["total"]))
        fol = json.load(open(os.path.join(out, "Foliage", "foliage.json")))
        check(len([f for f in os.listdir(os.path.join(out, "Foliage")) if f.startswith("c_")]) == 16 and fol["species"],
              "a ground plant cover map, the estate's plants")
        check(any("canopy" in c for c in mp["credits"]), "credits the canopy map")
        # (16 Dec 2026) The estate's terrain pass: rocks, walls and fences, the ground's look pictures.
        r = json.load(open(os.path.join(out, "Rocks", "rocks.json")))
        check(r["counts"]["total"] > 0 and os.path.exists(os.path.join(out, "Rocks", "trees.json")), "rocks (%d)" % r["counts"]["total"])
        # (17 Dec 2026, E3) Dead wood beside them, from the same tool: what a wheel climbs is flagged.
        dw = json.load(open(os.path.join(out, "DeadWood", "deadwood.json")))
        check(dw["counts"]["total"] > 0 and dw["counts"]["ride"] > 0 and os.path.exists(os.path.join(out, "DeadWood", "trees.json")),
              "dead wood (%d: %s)" % (dw["counts"]["total"], dw["counts"]["kinds"]))
        b = json.load(open(os.path.join(out, "Barriers", "barriers.json")))
        check(b["format"] == 1 and b["models"] and all(0 <= it[0] < len(b["models"]) for it in b["items"]),
              "walls and fences (%d pieces, %s m)" % (len(b["items"]), b["counts"]["metres"]))
        check(b["counts"]["ruins"] == 0, "no ruins of its own (the places are make_places')")
        # (18 Dec 2026, E6) The story scenes and landmarks: Docs/EstateScenes.md.
        sc = json.load(open(os.path.join(out, "Scenes", "barriers.json")))
        check(sc["format"] == 1 and sc["items"] and all(0 <= it[0] < len(sc["models"]) for it in sc["items"])
              and sc["counts"].get("trig point") == 1, "story scenes and landmarks (%d pieces)" % len(sc["items"]))
        from PIL import Image
        sizes = [Image.open(os.path.join(out, n)).size for n in ("Weights_A.png", "Weights_B.png", "Macro.png")]
        check(sizes[0] == sizes[1] == (2048, 2048) and sizes[2] == (1024, 1024), "the ground's weights with ecotones and its macro picture")
        places(out, p0)
        mapfiles(out, tmp)
        g = json.load(open(os.path.join(out, "estate_ground.json")))
        chunks = sorted(os.listdir(os.path.join(out, "Ground")))
        check(len(chunks) == 16 and "g_3_3.bin" in chunks, "16 ground chunks for 4 km")
        check(g.get("heightQuantum") in (0.01, 0.02), "says its height step")
        f = json.load(open(os.path.join(out, "features.json")))
        y = f.get("sites", {}).get("yard") or {}
        ye, yn = B.find_yard(p0, H, osm)[:2]
        check(bool(y) and abs(y["x"] - (ye - p0.ec)) < 1 and abs(y["z"] - (p0.nc - yn)) < 1,
              "the yard is in features.json where the baker put it")
        check(os.path.isfile(os.path.join(out, "Types", "ground_types.json")), "the ground types are baked (Docs/GroundTypes.md)")
        tr = json.load(open(os.path.join(out, "Trails", "trails.json")))
        c = tr.get("counts", {})
        check(c.get("sheep", 0) >= 10 and c.get("km_sheep", 0) > 2, "sheep trails are baked over the hill (Docs/Trails.md): %s" % c)
        check(c.get("osm", 0) >= 1 and any(x["trail"] < c["osm"] for x in tr["crossings"]), "OpenStreetMap's path is in, crossing its burn")
        check(all(0.3 <= t["width"] <= 3.0 and len(t["line"]) == len(t["y"]) == len(t["rocky"]) for t in tr["trails"]),
              "every trail has its width, heights and rocky along it")
        ty = json.load(open(os.path.join(out, "Types", "ground_types.json")))
        check(ty.get("share", {}).get("path", 0) > 0, "and they are worn into the ground's types")
        ep = json.load(open(os.path.join(out, "episodes.json")))
        check(len(ep.get("sites", [])) >= 50, "off-road places are baked for the director (Docs/Episodes.md)")
        wl = json.load(open(os.path.join(out, "Wildlife", "wildlife.json")))
        kinds = wl.get("kinds", {})
        check(kinds.get("sheep", 0) > 0 and kinds.get("buzzard", 0) > 0 and len(wl.get("midges", [])) > 0,
              "wildlife's homes are baked (sheep %d, buzzards %d, midge spots %d: Docs/Wildlife.md)"
              % (kinds.get("sheep", 0), kinds.get("buzzard", 0), len(wl.get("midges", []))))


def rect(e, n, L, W, a=0.3):
    c, s = np.cos(a), np.sin(a)
    pts = [(e + u * c - v * s, n + u * s + v * c) for u, v in ((-L / 2, -W / 2), (L / 2, -W / 2), (L / 2, W / 2), (-L / 2, W / 2))]
    return [tuple(round(float(q), 2) for q in pt) for pt in pts + pts[:1]]


def with_buildings(p, osm):
    """The made-up square's buildings: a lone ruin, a fank, a farm (house and barn), a village of twelve."""
    osm = dict(osm, ways=list(osm["ways"]), nodes=list(osm["nodes"]))
    w = osm["ways"]
    w.append({"id": 10, "tags": {"building": "ruins"}, "pts": rect(p.e0 + 800, p.n1 - 1000, 8, 5), "closed": True})
    w.append({"id": 11, "tags": {"building": "barn"}, "pts": rect(p.e0 + 3000, p.n1 - 3000, 20, 9), "closed": True})
    w.append({"id": 12, "tags": {"building": "house"}, "pts": rect(p.e0 + 3040, p.n1 - 3010, 9, 7), "closed": True})
    for k in range(12):
        w.append({"id": 100 + k, "tags": {"building": "house", "name": "Village"},
                  "pts": rect(p.e0 + 1200 + (k % 4) * 25, p.n1 - 3200 - (k // 4) * 25, 9, 7), "closed": True})
    osm["nodes"].append({"id": 20, "tags": {"man_made": "sheepfold", "name": "Fank"}, "pt": (p.e0 + 3200.0, p.n1 - 800.0)})
    return osm


def places(pack, p):
    print("Places")
    import make_places as MP
    pl = json.load(open(os.path.join(pack, "places.json")))["items"]
    f = json.load(open(os.path.join(pack, "features.json")))
    st = f["sites"]
    real = {k: v for k, v in st.items() if k.startswith("place_")}
    finds = {k: v for k, v in st.items() if k.startswith("find_")}
    n_places, n_finds = MP.counts(p.size)
    check(1 <= len(real) <= n_places, "a few places, sparse (%d of at most %d)" % (len(real), n_places))
    check({v["kind"] for v in real.values()} <= {"ruin", "fold"}, "the ruin and the fank first: %s" % sorted(v["kind"] for v in real.values()))
    vx, vz = p.e0 + 1240 - p.ec, p.nc - (p.n1 - 3225)
    check(all(np.hypot(v["x"] - vx, v["z"] - vz) > 300 for v in st.values() if v is not st["yard"]), "nothing in the village")
    check(1 <= len(finds) <= n_finds, "a few finds by the track (%d)" % len(finds))
    check(all(v.get("name", "").startswith("the ") for k, v in st.items() if k != "yard"), "each says its name to the director")
    check(len(pl) > 10 and all(i["set"] == "FredDibnah" and i["asset"].startswith("SM_") for i in pl), "%d models, the environment set's" % len(pl))
    check(set(i["site"] for i in pl) <= set(st), "every model belongs to a site")
    ob = json.load(open(os.path.join(pack, "obstacles_places.json")))["obstacles"]
    check(len(ob) > 0, "the trucks meet them (%d obstacle circles)" % len(ob))
    yd = st["yard"]
    check(all(np.hypot(i["x"] - yd["x"], i["z"] - yd["z"]) > 300 for i in pl), "none near the yard")
    check(MP.counts(4000) == (2, 2) and MP.counts(10000) == (6, 8), "two places and two finds on 4 km, six and eight on 10 km")


def mapfiles(pack, tmp):
    import zipfile
    import mapfile as MF
    print("Map files")
    f = MF.export(pack, os.path.join(tmp, "out", "test-hill.dimap"))
    dest = os.path.join(tmp, "friend")
    os.makedirs(dest)
    got = MF.import_(f, dest)
    check(MF.same_contents(pack, got), "exported and imported, every file the same")
    check(MF.import_(f, dest) == got, "importing the same map again is fine")
    open(os.path.join(got, "features.json"), "a").write(" ")
    try:
        MF.import_(f, dest)
        check(False, "a different map of the same id isn't overwritten")
    except MF.Failed:
        check(True, "a different map of the same id isn't overwritten")
    bad = os.path.join(tmp, "bad.dimap")
    with zipfile.ZipFile(bad, "w") as z:
        z.writestr("evil/map.json", "{}")
        z.writestr("evil/../../x.txt", "x")
    try:
        MF.import_(bad, dest)
        check(False, "a file with paths out of its folder is refused")
    except MF.Failed:
        check(True, "a file with paths out of its folder is refused")
    check(not os.path.exists(os.path.join(tmp, "x.txt")), "and nothing was written outside")


def main():
    keep = sys.argv[sys.argv.index("--keep") + 1] if "--keep" in sys.argv else None
    for f in (grid, plan, sampling, seam, detail, yard, regions):
        f()
    whole_bake(keep)
    print("map baker: %s" % ("PASS" if not FAILS else "FAIL (%d)" % len(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
