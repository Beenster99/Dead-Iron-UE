"""The lighting's reference report (lighting plan L0, Docs/Lighting.md "Reference moments").

Reads what ADILightRef wrote (Tools/lights/light_ref.ps1: <id>_game.png, <id>_path.png, <id>_walk_<n>.png,
moments_<map>.json) and writes, in --out:
  <id>.jpg          game | path traced | where the game is darker (blue) or brighter (red) than the truth
  <id>_walk.png     the eye-adjustment walks: the picture's brightness against time
  index.html        all of it on one page, with the numbers
  report.json       the numbers, for tests and for later runs (--against: an earlier run's folder)

The numbers, per moment (all on the picture as shown, sRGB decoded to linear light):
  mean, crushed, clipped    average luminance; share of the picture near black (< 0.5%) and burnt out
  stops_off                 how far the game's brightness sits from the path tracer's (median of log2 ratios over
                            the lit parts): + brighter, - darker. dark_err: the same over the darkest third
  grit / grit_truth         fine-grain noise in the darker half of the picture (the part Lumen's few samples show
                            up in): the spread of luminance minus its 3x3 neighbourhood, in stops; the path
                            tracer's figure is the floor a perfectly clean picture of that scene reaches
  fps, fps_low1             from the game
  gpu_ms, game_ms, render_ms each frame's cost (GPU, game thread, render thread)
  albedo                    (with -Albedo) the view's base colour (the G-buffer's, every material as drawn): median
                            and mean luminance, share darker than any real dry surface but coal or fresh asphalt
                            (< 0.03 linear) and brighter than all but fresh snow (> 0.85), and the scene's colour
                            bias (mean albedo per channel over its luminance: what the bounced light is tinted by).
                            Real surfaces: concrete 0.2-0.4, grass 0.15-0.25, soil 0.1-0.3, weathered paint 0.1-0.5.
Walks: step (largest brightness change between pictures, stops), overshoot (beyond where it settles, stops) and
settle (seconds from arriving until within 1/6 stop of where it ends).

Needs numpy and Pillow (python -m pip install --user numpy pillow).
"""
import argparse
import glob
import html
import json
import math
import os
import sys

try:
    import numpy as np
    from PIL import Image, ImageDraw
except ImportError:
    print("light_ref_report: needs numpy and Pillow (python -m pip install --user numpy pillow)")
    sys.exit(2)

EPS = 1e-4


def load_linear(path, width=None):
    im = Image.open(path).convert("RGB")
    if width and im.width > width:
        im = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    a = np.asarray(im).astype(np.float32) / 255.0
    lin = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    return a, lin


def luma(lin):
    return lin[..., 0] * 0.2126 + lin[..., 1] * 0.7152 + lin[..., 2] * 0.0722


def box(a, r):
    """Mean over a (2r+1) square, edges clamped."""
    p = np.pad(a, r, mode="edge")
    c = p.cumsum(0).cumsum(1)
    c = np.pad(c, ((1, 0), (1, 0)))
    n = 2 * r + 1
    return np.maximum((c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) / (n * n), 0.0)


def grit(L):
    """Fine-grain noise in the darker half: the spread of log luminance about its 3x3 mean, stops."""
    lg = np.log2(L + EPS)
    hp = lg - box(lg, 1)
    dark = L <= np.median(L)
    if dark.sum() < 100:
        return 0.0
    return float(np.sqrt(np.mean(hp[dark] ** 2)))


def stats(srgb, lin):
    L = luma(lin)
    return {
        "mean": float(L.mean()),
        "crushed": float((L < 0.005).mean()),
        "clipped": float((srgb.max(axis=2) > 0.985).mean()),
        "grit": grit(L),
    }


def albedo_stats(lin):
    """The base colour's figures: how dark, how bright, how tinted the scene's surfaces are."""
    Y = luma(lin)
    m = lin.reshape(-1, 3).mean(0)
    my = float(m[0] * 0.2126 + m[1] * 0.7152 + m[2] * 0.0722)
    return {"median": float(np.median(Y)), "mean": my,
            "too_dark": float((Y < 0.03).mean()), "too_bright": float((Y > 0.85).mean()),
            "bias": [round(float(c) / max(my, EPS), 3) for c in m]}


def diff_picture(Lg, Lp):
    """Blue where the game is darker than the truth, red where brighter, by the stops (2 stops = full colour),
    over a grey copy of the truth."""
    r = max(2, Lg.shape[1] // 400)
    a, b = box(Lg, r), box(Lp, r)
    d = np.clip(np.log2((a + EPS) / (b + EPS)) / 2.0, -1, 1)
    base = np.clip(np.sqrt(Lp) * 0.6, 0, 1)
    out = np.stack([base, base, base], -1)
    hot = np.clip(d, 0, 1)[..., None] * np.array([1.0, 0.15, 0.1])
    cold = np.clip(-d, 0, 1)[..., None] * np.array([0.1, 0.35, 1.0])
    out = out * (1 - np.abs(d)[..., None]) + hot + cold
    return Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)), d


def compare(Lg, Lp):
    lit = (Lp > np.percentile(Lp, 5)) & (Lg > EPS)
    r = np.log2((box(Lg, 2) + EPS) / (box(Lp, 2) + EPS))
    dark = Lp <= np.percentile(Lp, 33)
    return {
        "stops_off": float(np.median(r[lit])) if lit.any() else 0.0,
        "dark_err": float(np.nanmedian(r[dark])) if dark.any() else 0.0,
        "abs_err": float(np.mean(np.abs(r[lit]))) if lit.any() else 0.0,
    }


def walk_numbers(series, arrive_t, hold):
    """series: [(t, stops)]. arrive_t: when the camera arrived. The settle within 1/6 stop of the hold's end."""
    if len(series) < 3:
        return {}
    t = np.array([s[0] for s in series])
    v = np.array([s[1] for s in series])
    step = float(np.max(np.abs(np.diff(v))))
    seg = (t >= arrive_t) & (t <= arrive_t + hold)
    if seg.sum() < 2:
        return {"step": step}
    final = float(v[seg][-1])
    start = float(v[t <= arrive_t][-1]) if (t <= arrive_t).any() else float(v[0])
    direction = math.copysign(1.0, final - start) if final != start else 1.0
    over = float(max(0.0, np.max((v[seg] - final) * direction)))
    settle = hold
    for ti, vi in zip(t[seg][::-1], v[seg][::-1]):
        if abs(vi - final) > 1.0 / 6.0:
            break
        settle = ti - arrive_t
    return {"step": step, "overshoot": over, "settle": float(settle), "change": final - start}


def walk_plot(series, path, title, marks):
    W, H, P = 900, 320, 40
    im = Image.new("RGB", (W, H), (24, 24, 26))
    d = ImageDraw.Draw(im)
    if not series:
        im.save(path)
        return
    t = [s[0] for s in series]
    v = [s[1] for s in series]
    lo, hi = min(v) - 0.5, max(v) + 0.5
    T = max(t) or 1.0
    X = lambda x: P + (W - 2 * P) * x / T
    Y = lambda y: H - P - (H - 2 * P) * (y - lo) / (hi - lo)
    for s in range(math.floor(lo), math.ceil(hi) + 1):
        d.line([(P, Y(s)), (W - P, Y(s))], fill=(55, 55, 60))
        d.text((4, Y(s) - 6), "%+d" % s, fill=(150, 150, 150))
    for m in marks:
        d.line([(X(m), P), (X(m), H - P)], fill=(90, 70, 40))
    d.line([(X(a), Y(b)) for a, b in series], fill=(240, 200, 90), width=2)
    d.text((P, 8), title + "  (picture brightness, stops, against seconds)", fill=(220, 220, 220))
    im.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", required=True, help="the run's folder (pictures + moments_<map>.json)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--against", default="", help="an earlier run's folder: its report.json is compared")
    ap.add_argument("--width", type=int, default=1600, help="width the pictures are judged and shown at")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    moments = []
    for f in sorted(glob.glob(os.path.join(a.dir, "moments_*.json"))):
        moments += json.load(open(f, encoding="utf-8")).get("moments", [])
    if not moments:
        print("light_ref_report: no moments_*.json in %s" % a.dir)
        return 1
    before = {}
    if a.against and os.path.exists(os.path.join(a.against, "report", "report.json")):
        before = {m["id"]: m for m in json.load(open(os.path.join(a.against, "report", "report.json")))["moments"]}
    rows = []
    for m in moments:
        r = {k: m.get(k) for k in ("id", "title", "proves", "clock", "day", "weather", "fps", "fps_low1", "gpu_ms", "game_ms", "render_ms", "resolution", "failed", "path_seconds", "path_complete")}
        g = os.path.join(a.dir, m.get("game") or "")
        if m.get("walk"):
            series = []
            for e in m["walk"]:
                p = os.path.join(a.dir, e["file"])
                if os.path.exists(p):
                    _, lin = load_linear(p, 480)
                    series.append((e["t"], math.log2(float(luma(lin).mean()) + EPS)))
            if series:
                base = series[0][1]
                series = [(t, v - base) for t, v in series]
            # (the walk: there in S s, held H, back in S, held H)
            S, hold = float(m.get("walk_seconds", 10.0)), float(m.get("walk_hold", 8.0))
            r["walk_in"] = walk_numbers(series, S, hold)
            r["walk_back"] = walk_numbers(series, 2 * S + hold, hold)
            walk_plot(series, os.path.join(a.out, m["id"] + "_walk.png"), m.get("title", m["id"]), [S, S + hold, 2 * S + hold])
            r["walk_plot"] = m["id"] + "_walk.png"
        elif os.path.isfile(g):
            sg, lg = load_linear(g, a.width)
            r["game_stats"] = stats(sg, lg)
            tiles = [Image.fromarray((sg * 255).astype(np.uint8))]
            p = os.path.join(a.dir, m.get("path") or "")
            if os.path.isfile(p):
                sp, lp = load_linear(p, a.width)
                if sp.shape == sg.shape:
                    r["path_stats"] = stats(sp, lp)
                    r.update(compare(luma(lg), luma(lp)))
                    dp, _ = diff_picture(luma(lg), luma(lp))
                    tiles += [Image.fromarray((sp * 255).astype(np.uint8)), dp]
            al = os.path.join(a.dir, m.get("albedo") or "")
            if os.path.isfile(al):
                sa, la = load_linear(al, a.width)
                r["albedo_stats"] = albedo_stats(la)
                tiles.append(Image.fromarray((sa * 255).astype(np.uint8)))
            w = sum(t.width for t in tiles)
            sheet = Image.new("RGB", (w, tiles[0].height))
            x = 0
            for t in tiles:
                sheet.paste(t, (x, 0))
                x += t.width
            sheet.save(os.path.join(a.out, m["id"] + ".jpg"), quality=88)
            r["sheet"] = m["id"] + ".jpg"
            Image.fromarray((sg * 255).astype(np.uint8)).save(os.path.join(a.out, m["id"] + "_game.jpg"), quality=90)
        if r["id"] in before:
            b = before[r["id"]]
            r["before"] = {k: b.get(k) for k in ("stops_off", "dark_err", "fps", "fps_low1")}
            if b.get("game_stats"):
                r["before"]["grit"] = b["game_stats"].get("grit")
        rows.append(r)
    json.dump({"moments": rows}, open(os.path.join(a.out, "report.json"), "w"), indent=1)

    def f(x, fmt="%.2f"):
        return fmt % x if isinstance(x, (int, float)) else "-"
    out = ["<!DOCTYPE html><html><head><meta charset='utf-8'><title>Dead Iron light references</title><style>",
           "body{background:#151517;color:#ddd;font:14px system-ui;margin:20px}img{max-width:100%}h2{margin-top:36px}",
           "td,th{padding:3px 8px;border-bottom:1px solid #333;text-align:right}td:first-child,th:first-child{text-align:left}</style></head><body>",
           "<h1>Light references</h1><p>Each sheet: the game | path traced (the truth) | blue where the game is darker, red where brighter (2 stops = full colour) | (with -Albedo) the surfaces' base colour.</p>",
           "<table><tr><th>moment</th><th>fps</th><th>1% low</th><th>GPU ms</th><th>game ms</th><th>stops off</th><th>darks off</th><th>grit</th><th>grit (truth)</th><th>crushed</th><th>clipped</th><th>albedo median</th><th>albedo &lt;0.03</th><th>albedo bias r/g/b</th></tr>"]
    for r in rows:
        gs, ps = r.get("game_stats") or {}, r.get("path_stats") or {}
        al = r.get("albedo_stats") or {}
        out.append("<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>" % (
            html.escape(r.get("title") or r["id"]), f(r.get("fps"), "%.0f"), f(r.get("fps_low1"), "%.0f"), f(r.get("gpu_ms"), "%.1f"), f(r.get("game_ms"), "%.1f"), f(r.get("stops_off"), "%+.2f"), f(r.get("dark_err"), "%+.2f"),
            f(gs.get("grit"), "%.3f"), f(ps.get("grit"), "%.3f"), f((gs.get("crushed") or 0) * 100, "%.1f%%"), f((gs.get("clipped") or 0) * 100, "%.1f%%"),
            f(al.get("median"), "%.3f"), f((al.get("too_dark") or 0) * 100 if al else None, "%.0f%%"), "/".join("%.2f" % c for c in al.get("bias", [])) or "-"))
    out.append("</table>")
    for r in rows:
        out.append("<h2>%s</h2><p>%s. %s</p>" % (html.escape(r.get("title") or r["id"]), html.escape(r.get("proves") or ""), html.escape(r.get("failed") or "")))
        if r.get("sheet"):
            out.append("<img src='%s'>" % r["sheet"])
        if r.get("walk_plot"):
            out.append("<img src='%s'><p>in: %s<br>back: %s</p>" % (r["walk_plot"], html.escape(json.dumps(r.get("walk_in"))), html.escape(json.dumps(r.get("walk_back")))))
    out.append("</body></html>")
    open(os.path.join(a.out, "index.html"), "w", encoding="utf-8").write("\n".join(out))
    print("light_ref_report: %d moments -> %s" % (len(rows), os.path.join(a.out, "index.html")))
    for r in rows:
        print("  %-22s fps %s  stops off %s  grit %s/%s %s" % (r["id"], f(r.get("fps"), "%.0f"), f(r.get("stops_off"), "%+.2f"),
              f((r.get("game_stats") or {}).get("grit"), "%.3f"), f((r.get("path_stats") or {}).get("grit"), "%.3f"),
              json.dumps(r.get("walk_in")) if r.get("walk_in") else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
