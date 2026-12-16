#!/usr/bin/env python3
"""Vehicles are "it", never "she" or "her" (the person's rule for all game text). The same pass as the game's
prompts and the fault-finding board use (DeadIronPrompts::ItNotHer, Source/DeadIron/Sim/Prompts/PromptPick.cpp),
in Python for the help's own tools:

    python3 Tools/help/it_not_her.py Data/Help/Topics/x.md ...   # rewrite these topics in place
    from it_not_her import it_not_her                            # (Tools/diagnosis/make_help.py)

"her" is "it" when it is the object ("start her", "tow her back to the shed") and "its" otherwise
("her engine", "her back bumper"); the word after it decides, as in the game. Read the result: a person who
really is "she" (Shona on the CB) is the writer's to keep (Data/Help/check.json "she_ok" lists those topics).
"""
import re
import sys

OBJECT_NEXT = set("""in into and or but over after where up once a an till until ticking at from back to home sit cool cold
going gently too plenty on as for running stopped takes lit dry off out down with through round by again when while so
then the hard still fast slowly now first before warm run gets is has was will would can could should might be stand
stands rest rests against along straight steady there here about across onto behind ahead if unless""".split())
# More than the game's list: words the help's own sentences put after an object "her" ("let her go", "run
# her hot", "fill her afresh", "F1 beside her opens ...").
OBJECT_NEXT |= set("""go turning firing they that it instead like less exactly sooner all apart away come decides counts
cranked lifts shows stood holds whoever some hot afresh clean under rides downstream lately opens topped
moving""".split())
EITHER_WAY = {"back", "first", "running"}
OBJECT_AFTER_EITHER = set("""to into home in on up down out off and or at from onto again the a an for with until till when
while now so then""".split())

_WORD = re.compile(r"[A-Za-z']+")


def _word_after(line, pos):
    """The word after pos if only spaces come before it, lower case, and where it ends; '' if not."""
    n = pos
    while n < len(line) and line[n] == " ":
        n += 1
    if n < len(line) and line[n] == "\n":   # (a sentence wrapped onto the next line carries on)
        n += 1
        while n < len(line) and line[n] == " ":
            n += 1
    if n == pos:
        return "", pos
    m = _WORD.match(line, n)
    if not m:
        return "", n
    return m.group(0).lower(), m.end()


def it_not_her(line):
    # A topic's id and the ids in its links ([[fix-at-her]], [[fix-at-her|words]]) are names, not words.
    parts = re.split(r"(\[\[[a-z0-9-]+|^id:[^\n]*)", line, flags=re.M)
    return "".join(p if p.startswith("[[") or p.startswith("id:") else _words(p) for p in parts)


def _words(line):
    out = []
    i = 0
    while i < len(line):
        c = line[i]
        if c == "{":
            end = line.find("}", i)
            if end != -1:
                out.append(line[i:end + 1])
                i = end + 1
                continue
        m = _WORD.match(line, i)
        if not m or (i > 0 and re.match(r"[A-Za-z']", line[i - 1])):
            out.append(c)
            i += 1
            continue
        word, e = m.group(0), m.end()
        low = word.lower()
        cap = word[0].isupper()
        r = ""
        if low == "she's":
            r = "it's"
        elif low == "she'll":
            r = "it'll"
        elif low == "she'd":
            r = "it'd"
        elif low == "she":
            r = "it"
        elif low == "herself":
            r = "itself"
        elif low == "hers":
            r = "its own"
        elif low == "her":
            nxt, ne = _word_after(line, e)
            if cap:
                r = "its"
            elif not nxt:
                r = "it"
            elif nxt in EITHER_WAY:
                after, _ = _word_after(line, ne)
                r = "it" if not after or after in OBJECT_AFTER_EITHER else "its"
            elif nxt in OBJECT_NEXT:
                r = "it"
            else:
                r = "its"
        if not r:
            out.append(word)
        else:
            if cap:
                r = r[0].upper() + r[1:]
            if len(word) > 1 and not any(ch.islower() for ch in word):
                r = r.upper()
            out.append(r)
        i = e
    return "".join(out)


if __name__ == "__main__":
    for path in sys.argv[1:]:
        with open(path, encoding="utf-8") as f:
            text = f.read()
        new = it_not_her(text)
        if new != text:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(new)
            print("rewrote", path)
