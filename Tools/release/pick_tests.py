#!/usr/bin/env python3
"""Pick which hands-off tests a build runs on Si-Beast (Docs/Releases.md "Test time").

Two tiers:
  full   every test in Tools/release/tests.json. Runs when the last full run on this PC is older than
         full_every_hours (72: the person, 2 Dec 2026, "full suite every 3 days"), when there is no record
         yet, or with --full.
  quick  the core tests (props, start, sound, co-op, loading), anything that failed or never passed on
         this PC, and up to quick_changed_max (tests.json, 8) of the tests whose areas changed since the
         commit they last passed on, most-changed first.

  python -I Tools\\release\\pick_tests.py pick --record G:\\Dev\\Dead-Iron-UE-Builds\\test-record.json ^
      --exe G:\\Dev\\Dead-Iron-UE-Builds\\DeadIronUE-0.10.1\\Windows\\DeadIronUE-0.10.1.exe ^
      --out G:\\Dev\\Dead-Iron-UE-Builds\\pick-0.10.1
    writes <out>\\steps-package.json (package.ps1 with -Checks), <out>\\steps-tests.json (the rest, in the
    runner's {name, file, args, timeoutMin} form) and <out>\\pick.json, and prints the tier and why each
    test is in.

  python -I Tools\\release\\pick_tests.py record --record ... --pick <out>\\pick.json --logs <runner logs dir>
    after the run: reads each test's "<NAME> TEST: PASS/FAILED" line from the runner's *.out.log files
    written since the pick, and stores per test the commit it last passed on (and the full run's time).

  python3 Tools/release/pick_tests.py check
    CI: every *_test.ps1 in the repo is in tests.json, every script and area group named there exists.
"""
import argparse
import datetime as dt
import fnmatch
import glob
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
CATALOGUE = os.path.join(HERE, "tests.json")
DEFAULT_EDITOR = r"G:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
DEFAULT_BUILDS = r"G:\Dev\Dead-Iron-UE-Builds"
CO_OP_TIMEOUT = 25
VERDICT = re.compile(r"\b([A-Z][A-Z ]*?) TEST: (PASS|FAILED)\b")


def load_json(path, default=None):
    if not path or not os.path.exists(path):
        return default
    with open(path, encoding="utf-8-sig") as f:
        return json.load(f)


def save_json(path, data):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)
    os.replace(tmp, path)


def git(*args):
    return subprocess.run(["git", "-C", REPO] + list(args), capture_output=True, text=True)


def head_commit():
    r = git("rev-parse", "HEAD")
    return r.stdout.strip() if r.returncode == 0 else ""


def changed_since(commit, head):
    """Files changed between commit and head, or None when that can't be told (unknown commit)."""
    if not commit:
        return None
    r = git("diff", "--name-only", commit, head)
    if r.returncode != 0:
        return None
    return [l.strip() for l in r.stdout.splitlines() if l.strip()]


def matches(path, pattern):
    if any(c in pattern for c in "*?["):
        return fnmatch.fnmatch(path, pattern) or fnmatch.fnmatch(os.path.basename(path), pattern)
    return path.startswith(pattern) or path == pattern.rstrip("/")


def expand(areas, groups):
    out = []
    for a in areas:
        out.extend(groups[a] if a in groups else [a])
    return out


def known_paths(cat):
    """Every path pattern some test (or always_all) names: a changed file none of them covers runs everything."""
    pats = list(cat["always_all"])
    for t in cat["tests"]:
        pats.extend(expand(t.get("areas", []), cat["groups"]))
        pats.append(t["script"])
    return pats


def test_code_owner(path, scripts):
    """A changed C++ test file (DI<Name>Test.h/.cpp) belongs to the scripts that name it, if any do:
    fixing the bay check shouldn't rerun every truck test."""
    base = os.path.basename(path)
    stem, ext = os.path.splitext(base)
    if not (path.startswith("Source/") and ext in (".h", ".cpp") and stem.startswith("DI") and stem.endswith("Test")):
        return None
    owners = {s for s, text in scripts.items() if stem in text}
    return owners or None


def reasons_for(cat, test, files, known, scripts):
    """Why a changed file list brings this test in (empty: it doesn't)."""
    pats = expand(test.get("areas", []), cat["groups"]) + [test["script"]]
    why = []
    for f in files:
        owners = test_code_owner(f, scripts)
        if owners is not None:
            if test["script"] in owners:
                why.append(f)
            continue
        sim = f.replace("Source/DeadIron/Sim/", "Source/DeadIron/", 1)
        if any(matches(f, p) for p in cat["ignore"]):
            continue
        if any(matches(f, p) for p in cat["always_all"]):
            why.append(f"{f} (everything uses it)")
        elif any(matches(f, p) or matches(sim, p) for p in pats):
            why.append(f)
        elif not any(matches(f, p) or matches(sim, p) for p in known):
            why.append(f"{f} (no test names it, so every test runs)")
    return why


def version():
    try:
        with open(os.path.join(REPO, "VERSION"), encoding="utf-8") as f:
            return f.read().strip()
    except OSError:
        return "0.0.0"


def ps_args(script, extra):
    path = "G:\\Dev\\Dead-Iron-UE\\" + script.replace("/", "\\")
    return f"-ExecutionPolicy Bypass -File {path}" + (f" {extra}" if extra else "")


def cmd_pick(a):
    cat = load_json(CATALOGUE)
    rec = load_json(a.record, {"tests": {}})
    head = head_commit()
    now = dt.datetime.now()
    last_full = rec.get("last_full")
    age_h = None
    if last_full:
        age_h = (now - dt.datetime.fromisoformat(last_full)).total_seconds() / 3600
    if a.full:
        tier, why_tier = "full", "asked for (--full)"
    elif a.quick:
        tier, why_tier = "quick", "asked for (--quick)"
    elif age_h is None:
        tier, why_tier = "full", "no full run recorded on this PC yet"
    elif age_h >= cat["full_every_hours"]:
        tier, why_tier = "full", f"the last full run was {age_h:.0f} h ago (every {cat['full_every_hours']} h)"
    else:
        tier, why_tier = "quick", f"the last full run was {age_h:.0f} h ago; next full one after {cat['full_every_hours']} h"

    known = known_paths(cat)
    scripts = {}
    for t in cat["tests"]:
        try:
            with open(os.path.join(REPO, t["script"]), encoding="utf-8-sig", errors="replace") as f:
                scripts[t["script"]] = f.read()
        except OSError:
            scripts[t["script"]] = ""
    picked = []
    changed = []
    for t in cat["tests"]:
        r = rec["tests"].get(t["name"], {})
        if tier == "full":
            picked.append((t, "full suite"))
            continue
        if t.get("full_only"):
            continue
        if t.get("core"):
            picked.append((t, "core: every build"))
            continue
        if not r.get("passed"):
            picked.append((t, "hasn't passed on this PC yet"))
            continue
        if r.get("ok") is False:
            picked.append((t, "failed last time"))
            continue
        files = changed_since(r["passed"], head)
        if files is None:
            picked.append((t, f"can't tell what changed since {r['passed'][:7]}"))
            continue
        why = reasons_for(cat, t, files, known, scripts)
        if why:
            more = f" and {len(why) - 3} more" if len(why) > 3 else ""
            changed.append((len(why), t, "changed: " + ", ".join(why[:3]) + more))
    # (A quick run takes at most quick_changed_max of the tests brought in only by changed files, those with the
    # most changed files first; the rest wait for a later quick run or the next full one. 7 Dec: a busy merge day
    # made the quick run pick 54 of 55 tests, about 2 hours, when the person wants it short.)
    cap = cat.get("quick_changed_max", 8)
    changed.sort(key=lambda c: -c[0])
    picked.extend((t, w) for _, t, w in changed[:cap])
    deferred = [t["name"] for _, t, _ in changed[cap:]]

    ver = a.version or version()
    exe = a.exe or f"{a.builds}\\DeadIronUE-{ver}\\Windows\\DeadIronUE-{ver}.exe"
    checks = [t["package"] for t, _ in picked if t.get("package")]
    pkg_steps = [{
        "name": "20-package",
        "file": "powershell.exe",
        "args": ps_args("Tools/release/package.ps1", f"-Checks \"{','.join(checks) or 'none'}\""),
        "timeoutMin": 90,
        "watch": exe,
    }]
    steps = []
    n = 30
    for t, _ in picked:
        if t.get("package"):
            continue
        extra = (t.get("args", "") or "").replace("{builds}", a.builds).replace("{version}", ver)
        runner = f"-Editor \"{a.editor}\"" if t.get("run") == "editor" else f"-Game \"{exe}\""
        to = t.get("timeout", CO_OP_TIMEOUT)
        steps.append({"name": f"{n}-{t['name']}", "file": "powershell.exe",
                      "args": ps_args(t["script"], f"{runner} {extra}".strip()), "timeoutMin": to})
        n += 1

    os.makedirs(a.out, exist_ok=True)
    save_json(os.path.join(a.out, "steps-package.json"), pkg_steps)
    save_json(os.path.join(a.out, "steps-tests.json"), steps)
    pick = {"tier": tier, "why": why_tier, "commit": head, "version": ver, "picked_at": now.isoformat(timespec="seconds"),
            "tests": [t["name"] for t, _ in picked], "reasons": {t["name"]: w for t, w in picked}}
    save_json(os.path.join(a.out, "pick.json"), pick)
    print(f"TESTS: {tier.upper()} run ({why_tier}), {len(picked)} of {len(cat['tests'])} tests, commit {head[:7]}")
    print(f"TESTS: package.ps1 -Checks {','.join(checks) or 'none'}")
    for t, w in picked:
        print(f"  {t['name']}: {w}")
    if deferred:
        print(f"TESTS: changed but left for a later run (quick_changed_max {cap}): {', '.join(deferred)}")
    skipped = [t["name"] for t in cat["tests"] if t["name"] not in pick["tests"] and t["name"] not in deferred]
    if skipped:
        print(f"TESTS: skipped (nothing they check changed since they passed): {', '.join(skipped)}")
    return 0


def verdicts(logs_dir, since):
    """{VERDICT: 'PASS'|'FAILED'} from the runner's *.out.log files written since `since`."""
    found = {}
    for path in sorted(glob.glob(os.path.join(logs_dir, "*.out.log")), key=os.path.getmtime):
        if dt.datetime.fromtimestamp(os.path.getmtime(path)) < since:
            continue
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                for m in VERDICT.finditer(line):
                    name, word = m.group(1).strip() + " TEST", m.group(2)
                    if found.get(name) != "FAILED":
                        found[name] = word
    return found


def cmd_record(a):
    cat = load_json(CATALOGUE)
    pick = load_json(a.pick)
    rec = load_json(a.record, {"tests": {}})
    since = dt.datetime.fromisoformat(pick["picked_at"])
    seen = verdicts(a.logs, since)
    by_name = {t["name"]: t for t in cat["tests"]}
    ran_all = True
    for name in pick["tests"]:
        t = by_name.get(name)
        if not t:
            continue
        r = rec["tests"].setdefault(name, {})
        v = t.get("verdict")
        if not v:
            continue  # pso, help_shots: no verdict line to keep
        got = seen.get(v)
        if got is None:
            ran_all = False
            print(f"  {name}: no '{v}: PASS/FAILED' line (didn't run, or stopped)")
            continue
        r["ok"] = got == "PASS"
        r["last"] = pick["commit"]
        if r["ok"]:
            r["passed"] = pick["commit"]
        print(f"  {name}: {got}")
    if pick["tier"] == "full" and ran_all:
        rec["last_full"] = pick["picked_at"]
        rec["last_full_commit"] = pick["commit"]
    save_json(a.record, rec)
    print(f"TESTS: record updated ({a.record}); last full run {rec.get('last_full', 'never')}")
    return 0


def cmd_check(_a):
    cat = load_json(CATALOGUE)
    bad = []
    named = {t["script"] for t in cat["tests"]}
    names = [t["name"] for t in cat["tests"]]
    if len(names) != len(set(names)):
        bad.append("two tests share a name")
    r = git("ls-files", "*_test.ps1")
    for s in r.stdout.split():
        if s.startswith("reference/"):
            continue
        if s not in named:
            bad.append(f"{s} isn't in Tools/release/tests.json: add it with the paths it checks")
    for t in cat["tests"]:
        if not os.path.exists(os.path.join(REPO, t["script"])):
            bad.append(f"{t['name']}: no script at {t['script']}")
        for area in t.get("areas", []):
            if area not in cat["groups"] and "/" not in area and "*" not in area and "." not in area:
                bad.append(f"{t['name']}: area '{area}' is neither a group nor a path")
    pkg = open(os.path.join(HERE, "package.ps1"), encoding="utf-8-sig").read()
    for t in cat["tests"]:
        if t.get("package") and f'Want "{t["package"]}"' not in pkg:
            bad.append(f"{t['name']}: package.ps1 has no check called '{t['package']}'")
    for b in bad:
        print("FAILED:", b)
    print("tests.json: " + ("FAILED" if bad else f"PASS ({len(cat['tests'])} tests)"))
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    pk = sub.add_parser("pick")
    pk.add_argument("--record", default=os.path.join(DEFAULT_BUILDS, "test-record.json"))
    pk.add_argument("--out", required=True)
    pk.add_argument("--exe", default="")
    pk.add_argument("--editor", default=DEFAULT_EDITOR)
    pk.add_argument("--builds", default=DEFAULT_BUILDS)
    pk.add_argument("--version", default="", help="the build's version (default: VERSION)")
    g = pk.add_mutually_exclusive_group()
    g.add_argument("--full", action="store_true")
    g.add_argument("--quick", action="store_true")
    rc = sub.add_parser("record")
    rc.add_argument("--record", default=os.path.join(DEFAULT_BUILDS, "test-record.json"))
    rc.add_argument("--pick", required=True)
    rc.add_argument("--logs", required=True)
    sub.add_parser("check")
    a = p.parse_args()
    return {"pick": cmd_pick, "record": cmd_record, "check": cmd_check}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
