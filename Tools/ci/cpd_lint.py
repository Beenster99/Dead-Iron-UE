#!/usr/bin/env python3
"""Every custom primitive data index the game sets or a material reads is one Unreal draws (0-35).

Unreal sends a primitive's custom primitive data to the GPU as 36 floats (9 float4s); an index past 35 is
never drawn, and a material parameter there reads nothing (or is clamped onto another index). 0.8.0's mud
streaks read their wheel places from 36-43 and so never showed. This checks, without Unreal:

  * C++ (Source/): SetCustomPrimitiveDataFloat(I, ...) needs I <= 35; SetCustomPrimitiveDataVector2/3/4
    need I + 1/2/3 <= 35. I may be a literal or a constexpr int32 named in the same file.
  * Python material builders (Tools/): every CPD_* constant (single or in a tuple assignment) and every
    `"primitive_data_index", N` literal is 0..35; a CPD_* constant passed to a vector parameter helper
    (vec/_cpd_vec/cpd(vec...)) needs N + 3 <= 35.

    python3 Tools/ci/cpd_lint.py        # exits 1 and names file:line for each
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
MOST = 35

SET = re.compile(r'SetCustomPrimitiveData(Float|Vector2|Vector3|Vector4)\(\s*([A-Za-z_]\w*|\d+)')
CONST = re.compile(r'\b([A-Za-z_]\w*)\s*=\s*(\d+)\b')
WIDTH = {"Float": 0, "Vector2": 1, "Vector3": 2, "Vector4": 3}


def cpp(bad):
    for dp, _, fs in os.walk(os.path.join(REPO, "Source")):
        for f in fs:
            if not f.endswith((".cpp", ".h")):
                continue
            p = os.path.join(dp, f)
            text = open(p, encoding="utf-8", errors="replace").read()
            consts = {}
            for line in text.split("\n"):
                if "constexpr" in line and "int" in line:
                    for m in CONST.finditer(line):
                        consts[m.group(1)] = int(m.group(2))
            rel = os.path.relpath(p, REPO)
            for i, line in enumerate(text.split("\n")):
                for m in SET.finditer(line):
                    kind, arg = m.group(1), m.group(2)
                    if arg.isdigit():
                        idx = int(arg)
                    elif arg in consts:
                        idx = consts[arg]
                    else:
                        continue  # a loop variable (copying another primitive's data): not a fixed index
                    if idx < 0 or idx + WIDTH[kind] > MOST:
                        bad.append("%s:%d: custom primitive data %d..%d is past %d (Unreal never draws it)"
                                   % (rel, i + 1, idx, idx + WIDTH[kind], MOST))


PY_CONST = re.compile(r'^\s*((?:CPD_\w+\s*,\s*)*CPD_\w+)\s*=\s*([\d\s,]+)$')
PY_INDEX = re.compile(r'"primitive_data_index"\s*,\s*(\d+)')
PY_VEC = re.compile(r'(?:\bvec|_cpd_vec)\([^)]*?\b(CPD_\w+)')


def python(bad):
    for dp, _, fs in os.walk(os.path.join(REPO, "Tools")):
        for f in fs:
            if not f.endswith(".py"):
                continue
            p = os.path.join(dp, f)
            text = open(p, encoding="utf-8", errors="replace").read()
            rel = os.path.relpath(p, REPO)
            consts = {}
            for i, line in enumerate(text.split("\n")):
                m = PY_CONST.match(line)
                if m:
                    names = [n.strip() for n in m.group(1).split(",")]
                    vals = [v.strip() for v in m.group(2).split(",") if v.strip()]
                    for n, v in zip(names, vals):
                        consts[n] = (int(v), i + 1)
                        if not 0 <= int(v) <= MOST:
                            bad.append("%s:%d: %s = %s is past %d (Unreal never draws it)" % (rel, i + 1, n, v, MOST))
                for m in PY_INDEX.finditer(line):
                    if int(m.group(1)) > MOST:
                        bad.append("%s:%d: primitive_data_index %s is past %d" % (rel, i + 1, m.group(1), MOST))
            for i, line in enumerate(text.split("\n")):
                for m in PY_VEC.finditer(line):
                    n = m.group(1)
                    if n in consts and consts[n][0] + 3 > MOST:
                        bad.append("%s:%d: %s (%d) as a float4 runs past %d" % (rel, i + 1, n, consts[n][0], MOST))


def main():
    bad = []
    cpp(bad)
    python(bad)
    for b in bad:
        print(b)
    print("cpd lint: %d problem(s)" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
