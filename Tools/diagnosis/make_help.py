#!/usr/bin/env python3
"""Prints the fault-finding board's charts (Data/Diagnosis/*.json) into the F1 help, one section per symptom
on one topic, Data/Help/Topics/board-charts.md ("Diagnosing faults"), so the help and the board can never disagree.

    python3 Tools/diagnosis/make_help.py          # write the topics
    python3 Tools/diagnosis/make_help.py --check  # fail if any is missing or stale (the Help CI runs this)

Docs/Diagnosis.md "The fault-finding board". The suspects' names come from the "## " headings their
Fix/Diagnosis rows name (Source/DeadIron/Sim/Fix/Diagnosis.cpp), read here from its source.
"""
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "help"))
from it_not_her import it_not_her  # noqa: E402  (vehicles are "it": the charts' own words say "she")

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CHARTS = os.path.join(ROOT, "Data", "Diagnosis")
TOPICS = os.path.join(ROOT, "Data", "Help", "Topics")
DIAG_SRC = os.path.join(ROOT, "Source", "DeadIron", "Sim", "Fix")


def load():
    symptoms, checks, suspects = [], [], []
    for path in sorted(glob.glob(os.path.join(CHARTS, "*.json"))):
        with open(path, encoding="utf-8") as f:
            d = json.load(f)
        symptoms += d.get("symptoms", [])
        checks += d.get("checks", [])
        suspects += d.get("suspects", [])
    symptoms.sort(key=lambda s: s.get("order", 0))
    checks.sort(key=lambda c: (c.get("order", 0), c["id"].lower()))
    return symptoms, checks, suspects


def names_and_topics():
    """fault id -> (name, help topic) from every Diagnosis row in Sim/Fix (L.push_back({"id", "Name", "topic", ...)."""
    out = {}
    pat = re.compile(r'\{\s*"([A-Za-z0-9]+)",\s*"([^"]+)",\s*"([a-z0-9-]+)",\s*\d+,')
    for path in glob.glob(os.path.join(DIAG_SRC, "*.cpp")):
        with open(path, encoding="utf-8") as f:
            for m in pat.finditer(f.read()):
                out.setdefault(m.group(1), (m.group(2), m.group(3)))
    return out


def ok_of(check):
    for a in check["answers"]:
        if a.get("ok"):
            return a["id"]
    return None


def can_give(suspect, check, answer):
    exp = {k.lower(): v for k, v in suspect.get("expect", {}).items()}.get(check["id"].lower())
    if exp is None:
        return answer == ok_of(check)
    return "*" in exp or answer in exp


def needs_words(needs):
    words = {"diesel": "diesels", "petrol": "petrol engines", "tracks": "tracked vehicles", "wheels": "wheeled vehicles",
             "trailer": "trailers", "engine": None}
    out = []
    for n in needs:
        n = n.lower()
        if n.startswith("upgrade:"):
            out.append("with the " + n[8:] + " upgrade")
        elif n.startswith("kind:"):
            out.append("the " + n[5:].capitalize() + " only")
        elif n in words and words[n]:
            out.append(words[n] + " only")
    return out


def section(sym, checks, suspects, names):
    sid = sym["id"]
    mine = [s for s in suspects if sid in s.get("symptoms", [])]
    if not mine:
        return None
    nm = lambda s: names.get(s["fault"], (s["fault"], None))[0]
    lines = [
        "## " + sym["title"],
        "",
        sym.get("say", ""),
        "",
        "| Suspect | What the part does | How to fix |",
        "|---|---|---|",
    ]
    for s in mine:
        name, top = names.get(s["fault"], (s["fault"], None))
        cell = name
        extra = needs_words(s.get("needs", []))
        if extra:
            cell += " (" + ", ".join(extra) + ")"
        lines.append("| %s | %s | %s |" % (cell, s["part"].replace("|", "/"), ("[[%s]]" % top) if top else ""))
    lines.append("")
    for c in checks:
        splits = False
        for a in c["answers"]:
            givers = [s for s in mine if can_give(s, c, a["id"])]
            if 0 < len(givers) < len(mine) or (a.get("ok") and len(givers) < len(mine)):
                splits = True
        if not splits:
            continue
        lines.append("Q: " + c["ask"])
        lines.append("")
        lines.append("> Why we ask: " + c["why"])
        lines.append("")
        lines.append("| Answer | Still suspected |")
        lines.append("|---|---|")
        for a in c["answers"]:
            givers = [nm(s) for s in mine if can_give(s, c, a["id"])]
            say = a["say"] + (" (a sound truck)" if a.get("ok") else "")
            lines.append("| %s | %s |" % (say, ", ".join(givers) if givers else "none of these"))
        lines.append("")
    return "\n".join(lines)


def page(symptoms, checks, suspects, names):
    # (One page for every chart, few keywords and no bold: it is the board's reference and mustn't outrank the
    # hand-written topics in search; the suspects' own topics are where a player lands first.)
    out = [
        "---",
        "id: board-charts",
        "title: The board's charts",
        "section: Diagnosing faults",
        "order: 4",
        "keywords: board, fault-finding, chart, charts, whiteboard, job card, why we ask",
        "---",
        "Every chart on the fault-finding board ([[board]]), whole: for each thing she can do, the suspects, what each part does, and every question the board can ask, with why we ask it and what each answer leaves suspected. The board asks them one at a time, best first. This page is printed from the board's own charts, so the two always agree.",
        "",
    ]
    for sym in symptoms:
        t = section(sym, checks, suspects, names)
        if t:
            out.append(t)
    return it_not_her("\n".join(out)).rstrip() + "\n"


def main():
    check = "--check" in sys.argv
    symptoms, checks, suspects = load()
    names = names_and_topics()
    want = {"board-charts.md": page(symptoms, checks, suspects, names)}
    bad = []
    for name, text in sorted(want.items()):
        path = os.path.join(TOPICS, name)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old != text:
            if check:
                bad.append(name + (" is stale" if old else " is missing"))
            else:
                with open(path, "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
                print("wrote", name)
    if bad:
        print("The board's help pages don't match Data/Diagnosis: run python3 Tools/diagnosis/make_help.py")
        for b in bad:
            print("  " + b)
        return 1
    if check:
        print("board help pages: %d up to date" % len(want))
    return 0


if __name__ == "__main__":
    sys.exit(main())
