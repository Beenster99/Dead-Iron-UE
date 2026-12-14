#!/usr/bin/env python3
"""The research workbook template for a new find vehicle (new vehicles plan N0/N1, Docs/NewVehicles.md).

Takes the shape of the person's Surveyor III workbook (reference/v3/...xlsx): the same sheets with the same
columns, so Tools/v3/import_workbook.py's way of reading it carries over, with the rows left empty. Adds
three sheets a whole new vehicle needs that a variant didn't: "Body and cab" (dimensions and panels for
N3), "Driving" (figures for N4) and "Kit places" (every place Tools/vehicles/kit/places.json lists, with
what this vehicle needs there). N1 drafts one per vehicle for the person to correct.

    python3 Tools/vehicles/kit/make_workbook.py                       # the empty template
    python3 Tools/vehicles/kit/make_workbook.py --kind lr101 --out reference/new-vehicles/lr101.xlsx
Needs openpyxl.
"""
import argparse
import os
import sys

import openpyxl
from openpyxl.styles import Alignment, Font, PatternFill

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitlib  # noqa: E402

SOURCE = os.path.join(kitlib.REPO, "reference", "v3", "Vehicle_Restoration_Pilot_M35A2_v1.2_Integrated_Audio.xlsx")
OUT = os.path.join(kitlib.REPO, "reference", "new-vehicles", "workbook-template.xlsx")

EXTRA = {
    "Body and cab": ["ItemID", "Area", "Measure or feature", "Value", "Units", "Evidence (drawing, manual, photo)", "Confidence / caveat",
                     "Rugged-look note (flat panels, no curves)", "Source file / URL"],
    "Driving": ["FactID", "Topic", "Figure", "Units", "Evidence", "Confidence / caveat", "Sim key (Data/Sim/Vehicles)", "Source file / URL"],
    "Kit places": ["PlaceID", "File", "What it holds", "This vehicle needs", "Stage (N2-N5)", "Status"],
}

START = [
    "NEW FIND VEHICLE  /  RESEARCH WORKBOOK",
    "",
    "One workbook per vehicle (new vehicles plan stage N1). Drafted by Claude, corrected by you.",
    "The sheets after this one have the same columns as the Surveyor III workbook, plus Body and cab, Driving and Kit places.",
    "Every row says where it came from (Evidence and Source columns). Figures from a single source are marked in Confidence.",
    "In the game the vehicle is an original design with a fictional name. It is never on the order sheet: it is found as a wreck.",
    "Look: raw, rugged, industrial. Flat panels, no curved surfaces on the body, rectangular mirrors. The vehicle is 'it'.",
]


def build(kind=None):
    src = openpyxl.load_workbook(SOURCE, read_only=True)
    wb = openpyxl.Workbook()
    wb.remove(wb.active)
    head = Font(bold=True, color="FFFFFF")
    fill = PatternFill("solid", fgColor="4A4A3A")
    ws = wb.create_sheet("START HERE")
    for i, line in enumerate(START, 1):
        ws.cell(row=i, column=1, value=line).font = Font(bold=(i == 1), size=14 if i == 1 else 11)
    if kind:
        ws.cell(row=len(START) + 2, column=1, value="Vehicle: %s" % kind).font = Font(bold=True)
    ws.column_dimensions["A"].width = 120
    sheets = [(s.title, [c for c in next(s.iter_rows(max_row=1, values_only=True)) if c]) for s in src.worksheets if s.title != "START HERE"]
    sheets[1:1] = list(EXTRA.items())
    for title, cols in sheets:
        ws = wb.create_sheet(title)
        for j, c in enumerate(cols, 1):
            cell = ws.cell(row=1, column=j, value=c)
            cell.font, cell.fill = head, fill
            cell.alignment = Alignment(wrap_text=True, vertical="top")
            ws.column_dimensions[cell.column_letter].width = max(14, min(40, len(str(c)) + 4))
        ws.freeze_panes = "A2"
    kp = wb["Kit places"]
    for r, p in enumerate(kitlib.places()["places"], 2):
        kp.cell(row=r, column=1, value=p["id"])
        kp.cell(row=r, column=2, value=p["file"].replace("{kind}", kind or "<kind>"))
        kp.cell(row=r, column=3, value=p["what"])
        kp.cell(row=r, column=4, value=", ".join(p["need"]) if p["need"] else "optional")
        kp.cell(row=r, column=5, value=p["writer"].replace("{kind}", kind or "<kind>"))
        kp.cell(row=r, column=6, value="stand-in")
    return wb


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--kind")
    ap.add_argument("--out", default=OUT)
    a = ap.parse_args(argv)
    wb = build(a.kind)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    wb.save(a.out)
    print("workbook: %d sheets -> %s" % (len(wb.sheetnames), os.path.relpath(a.out, kitlib.REPO)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
