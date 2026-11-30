#!/usr/bin/env python3
"""Catch, without Unreal, the C++ slips that UE 5.8's compiler on Si-Beast keeps stopping on (every stage-end
run since 0.2.0 has needed a dozen of these fixed by hand):

  * UE_LOG straight after a bare `if (...)` or `else` (5.8's UE_LOG is a block: "illegal else without
    matching if" or the if guarding only part of it). Brace it: `if (x) { UE_LOG(...); }`.
  * Two #includes run together on one line.
  * A namespace-scope or local `Tag`, a known engine global (C4459/C4456 hide warnings are errors there).
  * FString::Printf whose format isn't a TEXT("...") literal (C7595: the format must be constant).

    python3 Tools/ci/ue58_lint.py        # exits 1 and names file:line for each
"""
import os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Source")
BARE = re.compile(r'^\s*((else\s+)?if\s*\(.*\)|else)\s*$')
ONE_LINE = re.compile(r'^\s*((else\s+)?if\s*\(.*\)|else)\s+UE_LOG\(')
TWO_INCLUDES = re.compile(r'#include\s*["<][^">]*[">]\s*#include')
PRINTF_ARG = re.compile(r'FString::Printf\(\s*([^\s])')
TAG = re.compile(r'^\s*(static\s+)?(const\s+)?TCHAR\s*\*\s*(const\s+)?Tag\s*=')


def main():
    bad = []
    for dp, _, fs in os.walk(ROOT):
        for f in fs:
            if not f.endswith((".cpp", ".h", ".inl")):
                continue
            p = os.path.join(dp, f)
            L = open(p, encoding="utf-8", errors="replace").read().split("\n")
            rel = os.path.relpath(p, os.path.join(ROOT, ".."))
            for i, l in enumerate(L):
                if ONE_LINE.match(l):
                    bad.append("%s:%d: UE_LOG after a bare if/else: brace it" % (rel, i + 1))
                elif BARE.match(l) and i + 1 < len(L) and re.match(r'^\s*UE_LOG\(', L[i + 1]):
                    bad.append("%s:%d: UE_LOG after a bare if/else: brace it" % (rel, i + 2))
                if TWO_INCLUDES.search(l):
                    bad.append("%s:%d: two #includes on one line" % (rel, i + 1))
                for m in PRINTF_ARG.finditer(l):
                    if not l[m.start(1):].startswith("TEXT("):
                        bad.append("%s:%d: FString::Printf's format must be a TEXT(\"...\") literal (C7595)" % (rel, i + 1))
                if TAG.match(l):
                    bad.append("%s:%d: a TCHAR* named Tag hides the engine's (call it TestTag)" % (rel, i + 1))
    for b in bad:
        print(b)
    print("ue58 lint: %d problem(s)" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
