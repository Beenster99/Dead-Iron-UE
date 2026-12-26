"""How the surface library ages a painted steel panel from New to Wreck (Docs/Surfaces.md): the reference
recipe in numpy. Tools/surfaces/age.hlsl is the same recipe for Unreal's M_DISurface; the previews
(Tools/surfaces/blender_preview.py) are drawn from this one, so what the person judges is what the game draws.

Layers, bottom to top, the way a real panel is built and decays:

  steel (blasted, or pitted where rust ate it) -> rust (light bloom, then heavy scale) -> primer -> topcoat
  -> blisters and rust runs -> grime and dust

Per texel the recipe takes the condition (0 New .. 1 Wreck) and what the part's own bake says about the spot
(the B1 recipe bakes these from each part's model, Docs/Surfaces.md "Per-part wear map"):

  edge     0..1   convex edges and corners: paint wears and chips here first
  cavity   0..1   folds, seams and recesses: grime and rust gather, wear does not reach
  low      0..1   where water lies: the bottom of doors and panels, floors, sills
  dent     0..1   inside a dent: the paint cracked off round it

Conditions (Docs/Condition.md's arrival looks): New 0.0, Rough runner 0.35, Non starter 0.6, Wreck 0.9.
"""
import json
import os

import numpy as np
from PIL import Image

from field import sample, smoothstep, from_srgb, mix, rgb

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
LIB = os.path.join(ROOT, "Data", "Surfaces")

CONDITIONS = {"new": 0.0, "rough_runner": 0.35, "non_starter": 0.6, "wreck": 0.9}
PAINT = {"lochaber_green": rgb("#3f5a3c"), "post_red": rgb("#8c1d18"), "cream": rgb("#d8cfb2"),
         "navy": rgb("#1f2c44"), "ochre": rgb("#b8862e")}
PRIMER = {"grey": rgb("#76766f"), "red_oxide": rgb("#7a3524")}


class Library:
    """The textures, loaded once, as float arrays (colour linear, height in mm)."""

    def __init__(self, root=LIB):
        self.root = root
        self.meta = json.load(open(os.path.join(root, "library.json")))
        self.cache = {}

    def _img(self, f):
        if f not in self.cache:
            self.cache[f] = np.asarray(Image.open(os.path.join(self.root, f)), dtype=np.float32) / 255.0
        return self.cache[f]

    def at(self, name, X, Y, offset=(0.0, 0.0)):
        """Sample a set at positions X, Y in cm: (colour, roughness, metallic, height mm, ao)."""
        m = self.meta["sets"][name]
        c = self._img(m["files"]["color"])
        a = self._img(m["files"]["armh"])
        n = c.shape[0]
        px = (X + offset[0]) / m["tile_cm"] * n
        py = (Y + offset[1]) / m["tile_cm"] * n
        col = from_srgb(np.stack([sample(c[..., i], px, py) for i in range(3)], -1))
        arm = [sample(a[..., i], px, py) for i in range(4)]
        lo, hi = m["height_mm"]
        return col, arm[1], arm[2], lo + arm[3] * (hi - lo), arm[0]

    def mask(self, name, X, Y):
        m = self.meta["masks"][name]
        t = self._img(m["files"]["mask"])
        n = t.shape[0]
        px = X / m["tile_cm"] * n
        py = Y / m["tile_cm"] * n
        return [sample(t[..., i], px, py) for i in range(4)]

# How often the flake and chip scans repeat per centimetre (Tools/ue_build_workshop.py oxide_uv, chip_uv).
FLAKE_PER_CM = 4.35 / 100.0
CHIP_PER_CM = 2.71 / 100.0


def age(lib, X, Y, edge, cavity, low, dent, cond, paint=PAINT["lochaber_green"], primer=PRIMER["grey"],
        stage="aged"):
    """The panel's surface: (colour linear, roughness, metallic, height mm, opacity, ao).

    stage: "aged" as it arrives; or the workshop's steps over the aged panel: "blasted" (paint and rust
    gone, pits left where the rust was), "primed", "painted"."""
    c = float(cond)
    wear_r, scr, streak, blis = lib.mask("masks_wear", X, Y)
    chalk, craze, pits, lace = lib.mask("masks_age", X, Y)
    # The same scans again at the size of a flake and a chip: Grain and Fleck in
    # age.hlsl. (Its GrainN and PeelN only bend the normal, which this recipe doesn't draw.)
    fine = FLAKE_PER_CM * lib.meta["sets"]["rust_heavy"]["tile_cm"]
    grain = lib.at("rust_heavy", X * fine, Y * fine)[0]
    chip = CHIP_PER_CM * lib.meta["masks"]["masks_age"]["tile_cm"]
    fleck = lib.mask("masks_age", X * chip, Y * chip)

    # How far wear has cut down through the coats here: deeper with age, on edges, where water lies, in
    # dents (and most of all along a dent's creases, where the folded paint cracks open). Compared with the chip noise so each cut has a ragged edge; the layers it passes through give
    # the paint -> primer -> steel -> rust rings round every chip.
    edge = edge * (0.35 + 1.1 * chalk)               # edge wear comes and goes along an edge
    cut = (c * 0.42 + edge * (0.15 + 0.75 * c) * c ** 0.5 + low * 0.45 * c + dent * 0.12 * c
           + edge * smoothstep(0.05, 0.3, dent) * (0.6 + 0.2 * c + craze * (0.35 + 0.3 * c)) - cavity * 0.25 * c)
    # Enamel holds in panel centres; scale spreads unevenly from the seams.
    sheltered = (1.0 - np.clip(np.maximum(edge, dent * 4.0), 0, 1)) * (1.0 - np.clip(low, 0, 1))
    active = smoothstep(0.08, 0.48, c)
    grain_v = np.clip(grain[..., 0] * 2.6 + grain[..., 1] * 2.0 + grain[..., 2] * 0.9, 0, 1)
    fissure = np.clip(fleck[1] + 0.75 * fleck[2], 0, 1)
    d = (cut - wear_r - sheltered * c * 0.058        # > 0: the topcoat is gone here
         + active * (0.038 + 0.105 * (fissure - 0.35) + 0.085 * (grain_v - 0.42)
                     + 0.085 * cavity + 0.07 * low + 0.045 * streak))
    tide = active * (1.0 - smoothstep(0.01, 0.095, np.abs(d))) * (0.3 + 0.7 * fleck[0])
    scr_on = scr * smoothstep(0.15, 0.7, c)
    d = np.maximum(d, (scr_on - 0.7) * (0.04 + 0.15 * c))   # most scratches reach primer only
    top_gone = smoothstep(0.0, 0.012, d)
    primer_gone = smoothstep(0.022, 0.034, d)
    # Exposed steel rusts: bloom straight away, heavy scale where it has been open longest (deep cuts),
    # where water lies and in cavities; the rust also creeps under the paint round a chip (undercut).
    rust_l = primer_gone * smoothstep(0.15, 0.5, c + (pits - 0.5) * 0.6 + low * 0.3 + (d - 0.05) * 2.0)
    rust_h = smoothstep(0.12, 0.2, d + low * 0.12 * c + cavity * 0.05 * c) * smoothstep(0.35, 0.7, c + low * 0.2)
    under = smoothstep(-0.04, 0.0, d) * (1.0 - top_gone) * smoothstep(0.4, 0.8, c)
    # Blisters: rust lifting sound paint, then bursting.
    bl = smoothstep(0.3, 0.7, blis * (0.3 + low * 0.8 + edge * 0.4 + c * 0.4)) * smoothstep(0.35, 0.6, c) * (1.0 - top_gone)
    burst = bl * smoothstep(0.7, 0.85, c + blis * 0.2)
    # Rust-through: the perforation lace opens where water lies longest, only on a wreck.
    hole_lv = smoothstep(0.75, 1.0, c) * (low * 0.9 + edge * 0.15 + dent * 0.3) * 0.75
    hole = smoothstep(0.0, 0.01, hole_lv - lace)
    rim = smoothstep(0.0, 0.08, hole_lv + 0.12 - lace) * smoothstep(0.7, 0.9, c)
    rust_h = np.maximum(rust_h, rim)
    top_gone = np.maximum(top_gone, rim)
    primer_gone = np.maximum(primer_gone, rim)

    sb_c, sb_r, sb_m, sb_h, _ = lib.at("steel_blasted", X, Y)
    sp_c, sp_r, sp_m, sp_h, _ = lib.at("steel_pitted", X, Y)
    rl_c, rl_r, rl_m, rl_h, _ = lib.at("rust_light", X, Y)
    rh_c, rh_r, rh_m, rh_h, _ = lib.at("rust_heavy", X, Y)
    pr_c, pr_r, pr_m, pr_h, _ = lib.at("primer", X, Y)
    pg_c, pg_r, pg_m, pg_h, _ = lib.at("paint_gloss", X, Y)
    po_c, po_r, po_m, po_h, _ = lib.at("paint_old", X, Y)
    gr_c, gr_r, gr_m, gr_h, _ = lib.at("grime", X, Y)
    md_c, md_r, md_m, md_h, _ = lib.at("mud_dust", X, Y)

    PRIMER_MM, PAINT_MM = 0.05, 0.09                 # coat thicknesses: the steps at a chip's edge
    # The workshop's fresh primer is dead matt, unsanded (the person, 0.13.0: "should have a grey matte finish").
    FRESH_PRIMER_ROUGH = 0.9

    if stage == "aged":
        # Steel, already pitted wherever heavy rust has been working on it.
        pitted = np.maximum(rust_h, smoothstep(0.5, 0.9, c) * pits * primer_gone)
        col = mix(sb_c, sp_c, pitted)
        rough = mix(sb_r, sp_r, pitted)
        metal = mix(sb_m, sp_m, pitted)
        h = mix(sb_h, sp_h, pitted)
        # Rust over the steel.
        col = mix(col, rl_c, rust_l)
        rough = mix(rough, rl_r, rust_l)
        metal = mix(metal, rl_m, rust_l)
        h = h + rust_l * (rl_h + 0.02)
        col = mix(col, rh_c, rust_h)
        rough = mix(rough, rh_r, rust_h)
        metal = mix(metal, rh_m, rust_h)
        h = h + rust_h * (rh_h + 0.25 + 0.3 * c)
        # Dense scale stays dark at the bottom of pits, dry outer flakes catch the light.
        depth = np.clip(0.5 * pits + 0.3 * cavity + 0.2 * low, 0, 1)
        scale_c = mix(np.array([1.17, 0.94, 0.73]), np.array([0.48, 0.38, 0.33]), depth)
        col = col * mix(np.ones(3), scale_c, rust_h)
        h = h - 0.19 * pits * rust_h
        rough = mix(rough, 0.76 + 0.18 * depth, rust_h)
        oxide = np.clip(rust_h + rust_l, 0, 1)
        col = mix(col, grain * np.array([1.18, 0.94, 0.8]), oxide * (0.32 + 0.23 * rust_h))
        col = col * (1.0 - oxide * 0.36 * fissure)[..., None]
        rough = np.clip(rough + oxide * (grain_v - 0.5) * 0.28, 0, 1)
        h = h + oxide * (0.38 * grain_v - 0.24 * fissure)
        # Primer where it survives.
        keep_pr = 1.0 - primer_gone
        col = mix(col, primer[None, :] * pr_c, keep_pr)
        rough = mix(rough, pr_r, keep_pr)
        metal = mix(metal, pr_m, keep_pr)
        h = h + keep_pr * (pr_h + PRIMER_MM)
        # Topcoat: gloss when new, chalky, faded and crazed with age.
        keep = 1.0 - top_gone
        oldness = smoothstep(0.05, 0.55, c)
        pc = mix(paint[None, :] * pg_c, paint[None, :] * po_c, oldness)
        # (Gentler than it was: build 29's rough and wreck Scouts chalked to near white, 8 Dec 2026.)
        fade = smoothstep(0.25, 0.95, c) * (0.12 + 0.3 * chalk)
        chalky = mix(pc, (pc * 0.75 + np.mean(pc, -1, keepdims=True) * 0.25) * 1.15 + 0.012, fade * 0.8)
        pc = mix(pc, chalky, fade)
        pc = pc * (1.0 - 0.35 * craze * oldness)[..., None]
        # Gloss varies over the panel, and exposed edges polish before they wear through.
        polish = edge * (1.0 - cavity) * (1.0 - low)
        enamel = np.clip(0.345 + (pg_r - 0.35) * 0.5, 0.26, 0.48)
        oxidised = np.clip(0.56 + (po_r - 0.6) * 0.65, 0.42, 0.77)
        pcr = mix(enamel, oxidised, oldness) + fade * 0.18 + 0.085 * (chalk - 0.5) - 0.085 * polish
        pc = pc * ((1.0 - cavity * (0.08 + 0.13 * c)) * (1.0 + 0.04 * polish))[..., None]
        pc = mix(pc, pc * np.array([1.12, 0.84, 0.66]), under * oldness * 0.45)
        ph = mix(pg_h, po_h, oldness) - 0.01 * craze * oldness
        # Undercut rust stains the paint orange-brown at a chip's edge, blisters bulge.
        pc = mix(pc, rl_c * 0.8, under * 0.55)
        col = mix(col, pc, keep)
        rough = mix(rough, np.clip(pcr, 0.05, 0.95), keep)
        metal = mix(metal, 0.0, keep)
        # Scuffs and rust-stained tide lines on the old paint (Fin.w = 0 in age.hlsl: not the workshop's finish).
        streaking = smoothstep(0.44, 0.85, streak) * (0.18 + 0.82 * low)
        scuff = active * np.clip(craze * 0.6 + fleck[1] * 0.5 + streaking * 0.5, 0, 1)
        col = col * (1.0 - keep * (0.04 + 0.20 * scuff + 0.11 * cavity))[..., None]
        col = mix(col, rl_c * 0.62, keep * np.clip(0.72 * tide + 0.26 * scuff, 0, 1))
        rough = rough + keep * (0.1 * (fleck[0] - 0.5) + 0.11 * scuff)
        h = h + keep * (ph + PAINT_MM + under * 0.04 + bl * (0.35 + 0.2 * blis))
        h = h + keep * (0.15 * tide - 0.085 * scuff)
        col = mix(col, rh_c, burst * 0.85)
        rough = mix(rough, rh_r, burst)
        # Rust runs streak down from rusty spots and the water line, onto the paint below.
        runs = smoothstep(0.55, 0.85, streak) * smoothstep(0.35, 0.8, c) * (0.35 + 0.65 * low)
        col = mix(col, rl_c * 0.7, runs * 0.45 * keep)
        rough = mix(rough, 0.8, runs * 0.4 * keep)
    else:
        # The workshop: blasting takes paint and rust off; pits stay wherever rust had been.
        had_rust = np.clip(np.maximum(rust_h, rust_l * 0.5) + burst, 0, 1)
        col = mix(sb_c, sp_c, had_rust)
        rough = mix(sb_r, sp_r, had_rust)
        metal = mix(sb_m, sp_m, had_rust)
        h = mix(sb_h, sp_h, had_rust)
        if stage in ("primed", "painted"):
            col = primer[None, :] * pr_c
            rough = np.maximum(pr_r, FRESH_PRIMER_ROUGH)   # fresh primer: dead matt grey (0.13.0)
            metal = pr_m * 0
            h = h * 0.7 + pr_h + PRIMER_MM          # primer fills the pits only partly: they still read
        if stage == "painted":
            col = paint[None, :] * pg_c
            rough = pg_r
            h = h * 0.85 + pg_h + PAINT_MM
        hole = hole * 0 + (hole > 0.5)                 # holes stay holes until filled or plated

    # Grime in cavities and low down, dust on everything, more with age (none on the workshop's fresh work).
    if stage == "aged":
        g = np.clip(smoothstep(0.25, 0.9, cavity * 0.9 + low * 0.5 + streak * 0.25 - 0.15) * (0.2 + 0.8 * c)
                    + c * 0.12, 0, 1)
        col = mix(col, gr_c, g * 0.85)
        rough = mix(rough, gr_r, g * 0.7)
        metal = mix(metal, 0.0, g * 0.8)
        h = h + g * gr_h * 0.5
        mud = smoothstep(0.55, 0.8, low * 0.75 + (1.0 - wear_r) * 0.45 + streak * 0.35 - 0.3) * smoothstep(0.2, 0.6, c) * 0.85 * (1.0 - 0.6 * rust_h)
        col = mix(col, md_c, mud * 0.8)
        rough = mix(rough, md_r, mud)
        metal = mix(metal, 0.0, mud)
        h = h + mud * md_h * 0.6
    opacity = 1.0 - hole
    return col, np.clip(rough, 0.02, 1.0), np.clip(metal, 0, 1), h, opacity
