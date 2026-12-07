#!/usr/bin/env python3
"""V3 research workbook -> Data/V3/research/*.json (Docs/V3.md, milestone M2).

The person's workbook (reference/v3/Vehicle_Restoration_Pilot_M35A2_v1.2_Integrated_Audio.xlsx) is a design
source, not a physical calibration. This turns its data sheets into typed JSON the game reads
(Source/DeadIron/Sim/V3/Research), keyed by the workbook's stable row ids, and refuses to write anything if:
  - a sheet or a column it needs is missing, or a sheet has a column it doesn't know (the workbook changed shape),
  - an id is duplicated,
  - a reference (ComponentID, FaultID, SymptomID, TestID, RepairID, Output key, ...) points at no row,
  - a number, severity, priority, gate or combine rule is out of its domain.
Only "Core" faults are enabled; "Extension" ones are kept but off (the workbook's rule).

  python3 Tools/v3/import_workbook.py            # write Data/V3/research/ and report.md
  python3 Tools/v3/import_workbook.py --check    # fail if the committed JSON differs from the workbook

Needs openpyxl (pip install openpyxl). The game and SimTest/V3 only read the JSON.
"""
import argparse
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BOOK = os.path.join(ROOT, "reference", "v3", "Vehicle_Restoration_Pilot_M35A2_v1.2_Integrated_Audio.xlsx")
OUT = os.path.join(ROOT, "Data", "V3", "research")

GATES = {
    "Always, when system operates": "always",
    "Under load": "load",
    "Cold only; ambient below tunable threshold": "cold",
}

# sheet -> (file, id column or None, {column header: json key})
SHEETS = {
    "Components": ("components", "ComponentID", {
        "ComponentID": "id", "System": "system", "Component": "name", "VehicleID": "vehicle",
        "Instance policy": "instance", "Source locator": "source", "Compatibility rule": "compat",
        "Source file / URL": "sourceFile"}),
    "Faults": ("faults", "FaultID", {
        "FaultID": "id", "ComponentID": "component", "System": "system", "Failure mode": "mode",
        "Severity 1–3": "severity", "SymptomID": "symptom", "TestID": "test", "RepairID": "repair",
        "Output key": "output", "Fault value": "value", "Activation gate": "gate", "Pilot priority": "priority",
        "Evidence class": "evidence", "Source locator": "source", "Source file / URL": "sourceFile"}),
    "Symptoms": ("symptoms", "SymptomID", {
        "SymptomID": "id", "FaultID": "fault", "Observable clue": "clue", "Presentation channel": "channel",
        "Visibility gate": "visibility", "Ambiguity rule": "ambiguity"}),
    "Diagnostics": ("tests", "TestID", {
        "TestID": "id", "Player action": "action", "Availability": "availability", "Game duration s": "seconds",
        "Game cost": "cost", "Prerequisite": "prerequisite", "Output behavior": "behaviour"}),
    "Diagnostic outcomes": ("outcomes", None, {
        "TestID": "test", "FaultID": "fault", "Abnormal result": "abnormal", "Normal result": "normal",
        "Inconclusive case": "inconclusive", "Persistence": "persistence", "Source locator": "source",
        "Source file / URL": "sourceFile"}),
    "Repairs": ("repairs", "RepairID", {
        "RepairID": "id", "FaultID": "fault", "ComponentID": "component", "Gameplay action": "action",
        "Location": "location", "Duration s": "seconds", "Game cost": "cost", "Required capability": "capability",
        "State change": "stateChange", "Provenance": "provenance"}),
    "Parts and services": ("parts", "ItemID", {
        "ItemID": "id", "RepairID": "repair", "ComponentID": "component", "Item/service description": "name",
        "Inventory policy": "inventory", "Game cost": "cost", "Compatibility caveat": "caveat"}),
    "Simulation outputs": ("outputs", "Output key", {
        "Output key": "id", "Healthy value": "healthy", "Combine active faults": "combine", "Domain": "domain",
        "Consumer": "consumer", "Integration contract": "contract", "Runtime rule": "rule"}),
    "Wreck profiles": ("wrecks", "ProfileID", {
        "ProfileID": "id", "Name": "name", "History": "history", "Terrain": "terrain",
        "Fixed faults (test seed)": "fixed", "Optional fault pool": "pool", "Recovery risk": "risk",
        "Gameplay hook": "hook"}),
    "Recovery events": ("events", "EventID", {
        "EventID": "id", "Event": "name", "Trigger (game abstraction)": "trigger", "Player choices": "choices",
        "Outcome / state change": "outcome", "Guard / fairness": "guard"}),
    "Diagnostic cases": ("cases", "CaseID", {
        "CaseID": "id", "Scenario": "scenario", "Active faults": "faults", "Starting observations": "starting",
        "Suggested investigation path (QA only)": "path", "Expected state after first repair": "afterRepair",
        "Completion criteria": "done", "Priority": "priority"}),
    "Audio fault signatures": ("audio_faults", "FaultID", {
        "FaultID": "id", "Component": "component", "Failure mode": "mode", "Pilot priority": "priority",
        "Audible context": "context", "What player hears": "hears", "UE synthesis / modulation": "synthesis",
        "Disambiguating evidence": "evidence", "Existing output key": "output",
        "Engineering evidence locator": "source", "Acoustic evidence status": "status"}),
}
NUMBERS = {("faults", "severity"), ("faults", "value"), ("tests", "seconds"), ("tests", "cost"),
           ("repairs", "seconds"), ("repairs", "cost"), ("parts", "cost"), ("outputs", "healthy")}
LISTS = {("faults", "symptom"), ("faults", "test"), ("faults", "repair"), ("wrecks", "fixed"),
         ("wrecks", "pool"), ("cases", "faults")}


class Bad(Exception):
    pass


def cell(v):
    if v is None:
        return ""
    if isinstance(v, float) and v.is_integer():
        v = int(v)
    return str(v).strip()


def ids(text):
    return [t for t in re.split(r"[;,\s]+", text) if t and t.lower() != "none"]


def read(book_path):
    import openpyxl  # only the importer needs it
    wb = openpyxl.load_workbook(book_path, data_only=True)
    out, errs = {}, []
    for sheet, (name, key, cols) in SHEETS.items():
        if sheet not in wb.sheetnames:
            errs.append(f"sheet '{sheet}' missing")
            continue
        rows = [r for r in wb[sheet].iter_rows(values_only=True) if any(c is not None for c in r)]
        head = [cell(c) for c in rows[0]]
        for h in head:
            if h and h not in cols:
                errs.append(f"{sheet}: unknown column '{h}'")
        for h in cols:
            if h not in head:
                errs.append(f"{sheet}: column '{h}' missing")
        recs, seen = [], set()
        for r in rows[1:]:
            rec = {}
            for h, v in zip(head, r):
                if h not in cols:
                    continue
                k, s = cols[h], cell(v)
                if (name, k) in NUMBERS:
                    try:
                        rec[k] = float(s) if s else 0.0
                    except ValueError:
                        errs.append(f"{sheet}: '{h}' is not a number: '{s}'")
                        rec[k] = 0.0
                elif (name, k) in LISTS:
                    rec[k] = ids(s)
                else:
                    rec[k] = s
            if key:
                i = rec.get("id", "")
                if not i:
                    errs.append(f"{sheet}: a row has no {key}")
                    continue
                if i in seen:
                    errs.append(f"{sheet}: duplicate id {i}")
                seen.add(i)
            recs.append(rec)
        out[name] = recs
    return out, errs


def validate(d):
    errs = []
    by = {n: {r["id"]: r for r in d.get(n, []) if "id" in r} for n in d}
    def ref(where, kind, i):
        if i not in by.get(kind, {}):
            errs.append(f"{where}: {i} names no {kind} row")
    for f in d["faults"]:
        w = f"fault {f['id']}"
        ref(w, "components", f["component"])
        for s in f["symptom"]: ref(w, "symptoms", s)
        for t in f["test"]: ref(w, "tests", t)
        for r in f["repair"]: ref(w, "repairs", r)
        ref(w, "outputs", f["output"])
        if f["gate"] not in GATES:
            errs.append(f"{w}: unknown gate '{f['gate']}'")
        f["gate"] = GATES.get(f["gate"], f["gate"])
        if f["priority"] not in ("Core", "Extension"):
            errs.append(f"{w}: priority '{f['priority']}'")
        f["enabled"] = f["priority"] == "Core"
        if not 1 <= f["severity"] <= 3:
            errs.append(f"{w}: severity {f['severity']} not 1-3")
        if not 0 <= f["value"] <= 1:
            errs.append(f"{w}: value {f['value']} not 0-1")
    for o in d["outputs"]:
        if o["combine"] not in ("MIN", "MAX"):
            errs.append(f"output {o['id']}: combine '{o['combine']}'")
        if not 0 <= o["healthy"] <= 1:
            errs.append(f"output {o['id']}: healthy {o['healthy']} not 0-1")
    for s in d["symptoms"]: ref(f"symptom {s['id']}", "faults", s["fault"])
    for o in d["outcomes"]:
        ref("outcome", "tests", o["test"]); ref("outcome", "faults", o["fault"])
    for r in d["repairs"]:
        ref(f"repair {r['id']}", "faults", r["fault"]); ref(f"repair {r['id']}", "components", r["component"])
    for p in d["parts"]:
        ref(f"part {p['id']}", "repairs", p["repair"]); ref(f"part {p['id']}", "components", p["component"])
    for w in d["wrecks"]:
        for i in w["fixed"] + w["pool"]: ref(f"wreck {w['id']}", "faults", i)
    for c in d["cases"]:
        for i in c["faults"]: ref(f"case {c['id']}", "faults", i)
    for a in d["audio_faults"]:
        ref(f"audio {a['id']}", "faults", a["id"])
        if a["output"]: ref(f"audio {a['id']}", "outputs", a["output"])
    return errs


def render(d):
    files = {}
    for name in sorted(d):
        files[name + ".json"] = json.dumps({"source": "reference/v3 workbook v1.2 (Tools/v3/import_workbook.py)",
                                            name: d[name]}, indent=1, ensure_ascii=False) + "\n"
    f = d["faults"]
    core = [x for x in f if x["enabled"]]
    lines = ["# V3 research import report", "",
             "Written by Tools/v3/import_workbook.py from reference/v3 (workbook v1.2). Do not edit by hand.", "",
             f"- Components {len(d['components'])}, faults {len(f)} ({len(core)} Core enabled, {len(f) - len(core)} Extension off)",
             f"- Symptoms {len(d['symptoms'])}, tests {len(d['tests'])}, outcomes {len(d['outcomes'])}, repairs {len(d['repairs'])}, parts {len(d['parts'])}",
             f"- Output keys {len(d['outputs'])}, wreck profiles {len(d['wrecks'])}, recovery events {len(d['events'])}, cases {len(d['cases'])}, audio signatures {len(d['audio_faults'])}",
             "- Every reference resolved; no duplicate ids.", "", "## Core faults", ""]
    for x in core:
        lines.append(f"- {x['id']} {x['component']} {x['mode']}: {x['output']} {x['value']:g} ({x['gate']})")
    files["report.md"] = "\n".join(lines) + "\n"
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--book", default=BOOK)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    d, errs = read(a.book)
    if not errs:
        errs = validate(d)
    if errs:
        for e in errs:
            print("ERROR:", e)
        print(f"V3 IMPORT: FAILED ({len(errs)} problem(s)); nothing written")
        return 1
    files = render(d)
    if a.check:
        stale = [n for n, t in files.items() if not os.path.exists(os.path.join(OUT, n)) or open(os.path.join(OUT, n), encoding="utf-8").read() != t]
        for n in stale:
            print("STALE:", n)
        print("V3 IMPORT CHECK:", "FAILED" if stale else "PASS")
        return 1 if stale else 0
    os.makedirs(OUT, exist_ok=True)
    for n, t in files.items():
        with open(os.path.join(OUT, n), "w", encoding="utf-8") as fh:
            fh.write(t)
    print(f"V3 IMPORT: wrote {len(files)} files to Data/V3/research")
    return 0


if __name__ == "__main__":
    sys.exit(main())
