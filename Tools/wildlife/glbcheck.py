"""--check for the wildlife's model makers (Tools/wildlife/make_birds.py, make_beasts.py): the .glb files in git are
what the maker makes now. Not byte for byte (numpy's float maths differs in the last bits between versions and
machines): the same primitives, every vertex attribute within a tolerance, the same triangles."""
import os
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "map"))
from glb import read_glb, accessor   # noqa: E402


def same(a, b, tol=0.005):
    ja, ba = read_glb(a)
    jb, bb = read_glb(b)
    pa, pb = ja["meshes"][0]["primitives"], jb["meshes"][0]["primitives"]
    if len(pa) != len(pb):
        return False
    for x, y in zip(pa, pb):
        if set(x["attributes"]) != set(y["attributes"]):
            return False
        for k in x["attributes"]:
            u, v = accessor(ja, ba, x["attributes"][k]), accessor(jb, bb, y["attributes"][k])
            if u.shape != v.shape:
                return False
            # (colours are bytes: one step of rounding either way is the same colour)
            if not np.allclose(u.astype(np.float64), v.astype(np.float64), atol=1.01 if u.dtype == np.uint8 else tol):
                return False
        if not np.array_equal(accessor(ja, ba, x["indices"]), accessor(jb, bb, y["indices"])):
            return False
    return True


def check(what, out, make):
    """make(folder) writes every model into folder; fails unless each matches the one in out."""
    with tempfile.TemporaryDirectory() as d:
        make(d)
        names = sorted(n for n in os.listdir(d) if n.endswith(".glb"))
        bad = [n for n in names if not os.path.exists(os.path.join(out, n)) or not same(os.path.join(d, n), os.path.join(out, n))]
        extra = sorted(n for n in os.listdir(out) if n.endswith(".glb") and n not in names) if os.path.isdir(out) else []
    if bad or extra:
        sys.exit("%s differ from their maker (run it): %s" % (what, ", ".join(bad + ["(not made) " + e for e in extra])))
    print("%s: %d, as made" % (what, len(names)))
