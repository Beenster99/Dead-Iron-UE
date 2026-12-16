"""Runs the ageing recipe (compose.py) over the test panel at every condition and workshop step and checks
it behaves (Docs/Surfaces.md): New is all sound paint, each condition down shows more wear, rust and grime
than the one before, only a Wreck rusts through, and the workshop's blast leaves no paint or rust.

    python3 Tools/surfaces/check_recipe.py
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compose  # noqa: E402
import panel  # noqa: E402

fails = []


def check(ok, msg):
    print(("ok   " if ok else "FAIL ") + msg)
    if not ok:
        fails.append(msg)


def main():
    lib = compose.Library()
    X, Y, edge, cavity, low, dent, _ = panel.layout(3)
    paint = compose.PAINT["lochaber_green"]
    stats = {}
    for name, c in compose.CONDITIONS.items():
        col, rough, metal, h, op = compose.age(lib, X, Y, edge, cavity, low, dent, c)
        # "Not paint": how far each texel's colour is from the paint's own.
        off = np.linalg.norm(col / (col.mean(-1, keepdims=True) + 1e-4) - paint / paint.mean(), axis=-1)
        stats[name] = dict(worn=float((off > 0.35).mean()), holes=float((op < 0.5).mean()),
                           rough=float(rough.mean()), metal=float(metal.mean()))
        print("     %-13s worn %.3f  holes %.4f  roughness %.2f" % (name, stats[name]["worn"], stats[name]["holes"], stats[name]["rough"]))
    s = [stats[k] for k in ("new", "rough_runner", "non_starter", "wreck")]
    check(s[0]["worn"] < 0.02, "New is sound paint all over")
    check(all(s[i]["worn"] < s[i + 1]["worn"] for i in range(3)), "each condition down shows more wear")
    check(all(s[i]["rough"] <= s[i + 1]["rough"] + 1e-6 for i in range(3)), "and duller paint")
    check(s[0]["holes"] == 0 and s[1]["holes"] == 0 and s[2]["holes"] == 0, "only a Wreck rusts through")
    check(0.0005 < s[3]["holes"] < 0.08, "a Wreck has some holes, low down (not most of the panel)")
    check(s[3]["worn"] < 0.85, "even a Wreck keeps some of its paint")
    col, rough, metal, h, op = compose.age(lib, X, Y, edge, cavity, low, dent, 0.9, stage="blasted")
    check(float(metal[op > 0.5].mean()) > 0.7, "blasted: bare steel all over")
    col, rough, metal, h, op = compose.age(lib, X, Y, edge, cavity, low, dent, 0.9, stage="painted")
    check(float(metal[op > 0.5].max()) < 0.05 and 0.4 < float(rough.mean()) < 0.7, "painted: a fresh satin coat (a works enamel, not a mirror)")
    check(float((op < 0.5).mean()) > 0, "and the holes are still there (filler or a plate closes them)")
    if fails:
        print("check_recipe: FAIL (%d)" % len(fails))
        sys.exit(1)
    print("check_recipe: PASS")


if __name__ == "__main__":
    main()
