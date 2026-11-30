#!/usr/bin/env python3
"""Every sound placed in the world carries only so far (Docs/Sound.md "How far sounds carry").

0.5.2: a truck's gear change was heard from 200 yards. The recorded one-offs were played with Unreal's
PlaySoundAtLocation and no attenuation, and an imported sound has none of its own, so it was heard everywhere at
full volume. This fails on any play of a sound in Source/DeadIron that neither goes through Game/DISoundReach nor
passes an attenuation of its own, and on any audio component made without one. A sound meant to have no place (the
world round you, thunder, a sound in your own ear) says so on its line: `// sound-reach: 2D, <why>` (or `own`, for a
voice that falls with distance itself).

    python3 Tools/sound/check_reach.py
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "Source" / "DeadIron"
HELPER = SRC / "Game" / "DISoundReach.cpp"
# Each call, and which argument (0-based) is its attenuation.
CALLS = {"PlaySoundAtLocation": 6, "SpawnSoundAtLocation": 7, "SpawnSoundAttached": 9,
         "PlaySound2D": None, "SpawnSound2D": None, "CreateSound2D": None}
CALL_RE = re.compile(r"UGameplayStatics::(" + "|".join(CALLS) + r")\s*\(")
MARK = "sound-reach:"
COMPONENT_RE = re.compile(r"NewObject\s*<\s*UAudioComponent\s*>")
COMPONENT_OK = ("DISoundReach::Apply", "AttenuationOverrides.bAttenuate = true", "AttenuationSettings =")


def args_of(text, open_at):
    """The top-level arguments of the call whose '(' is at open_at."""
    depth, out, cur = 0, [], ""
    for ch in text[open_at:]:
        if ch in "([{":
            depth += 1
            if depth == 1:
                continue
        elif ch in ")]}":
            depth -= 1
            if depth == 0:
                out.append(cur.strip())
                return out
        if ch == "," and depth == 1:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    return out


def check(path):
    bad = []
    text = path.read_text(encoding="utf-8", errors="replace")
    lines = text.split("\n")
    starts = [0]
    for ln in lines:
        starts.append(starts[-1] + len(ln) + 1)

    def line_of(pos):
        lo, hi = 0, len(starts) - 1
        while lo < hi - 1:
            mid = (lo + hi) // 2
            if starts[mid] <= pos:
                lo = mid
            else:
                hi = mid
        return lo

    def marked(i):
        return MARK in lines[i] or (i > 0 and MARK in lines[i - 1])

    rel = path.relative_to(ROOT)
    if path != HELPER:
        for m in CALL_RE.finditer(text):
            i = line_of(m.start())
            if lines[i].lstrip().startswith("//") or marked(i):
                continue
            which = m.group(1)
            at = CALLS[which]
            args = args_of(text, m.end() - 1)
            if at is None:
                bad.append(f"{rel}:{i + 1}: {which} plays a sound with no place: give it one (Game/DISoundReach) or say why on its line (// {MARK} 2D, ...)")
            elif len(args) <= at or args[at] in ("nullptr", "NULL", "0"):
                bad.append(f"{rel}:{i + 1}: {which} with no attenuation is heard everywhere: use DISoundReach::PlayAt or pass DISoundReach::Of(...)")
    for m in COMPONENT_RE.finditer(text):
        i = line_of(m.start())
        if marked(i):
            continue
        after = "\n".join(lines[i:i + 25])
        if not any(ok in after for ok in COMPONENT_OK):
            bad.append(f"{rel}:{i + 1}: an audio component with no attenuation is heard everywhere: DISoundReach::Apply(it, ...)")
    return bad


def main():
    files = [p for p in SRC.rglob("*") if p.suffix in (".cpp", ".h") and "Sim" not in p.relative_to(SRC).parts[:1]]
    bad = []
    for p in sorted(files):
        bad += check(p)
    for b in bad:
        print(b)
    print(f"sound reach: {len(files)} files read, {len(bad)} sounds heard everywhere")
    print("SOUND REACH CHECK: " + ("FAILED" if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
