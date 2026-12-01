#!/usr/bin/env python3
"""The workshop manuals' check (Docs/Manuals.md, CI: .github/workflows/manuals.yml).

  - Data/Manuals/shelf.json lists each book that has been made (Data/Manuals/<kind>/pages.json), once
  - every book's pages.json reads, and every page has its picture (pages/NNN.jpg)
  - no page says "she" or "her" (the vehicle is "it") and none carries a price
  - the shed's layout stands a book prop (tag DIManual) for every book on the shelf, on the shelf (DIManualShelf)
"""
import json, os, re, sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
MAN = os.path.join(REPO, 'Data', 'Manuals')


def main():
    errors = []
    shelf = json.load(open(os.path.join(MAN, 'shelf.json')))['books']
    kinds = [b['kind'] for b in shelf]
    made = sorted(k for k in os.listdir(MAN) if os.path.exists(os.path.join(MAN, k, 'pages.json')))
    if sorted(kinds) != made:
        errors.append(f'shelf.json lists {sorted(kinds)} but the books made are {made} (Tools/manual/shelf_list.py)')
    if len(set(kinds)) != len(kinds):
        errors.append('shelf.json lists a book twice')
    pages = 0
    for b in shelf:
        k = b['kind']
        pj = os.path.join(MAN, k, 'pages.json')
        if not os.path.exists(pj):
            continue
        ps = json.load(open(pj))['pages']
        pages += len(ps)
        if b.get('pages') != len(ps):
            errors.append(f'{k}: shelf.json says {b.get("pages")} pages, the book has {len(ps)}')
        for i, p in enumerate(ps):
            if not os.path.exists(os.path.join(MAN, k, 'pages', '%03d.jpg' % i)):
                errors.append(f'{k}: page {i} has no picture')
            t = p.get('text', '')
            if re.search(r'\b(she|her|hers|herself)\b', t, re.I):
                errors.append(f'{k}: page {i} calls the vehicle "she" or "her": ' + re.search(r'.{0,40}\b(she|her|hers|herself)\b.{0,40}', t, re.I).group(0))
            if re.search(r'£\s*\d', t):
                errors.append(f'{k}: page {i} has a price')
        extra = [f for f in os.listdir(os.path.join(MAN, k, 'pages')) if f.endswith('.jpg') and int(f[:3]) >= len(ps)]
        if extra:
            errors.append(f'{k}: {len(extra)} page pictures left over past the last page')
    lay = json.load(open(os.path.join(REPO, 'Data', 'Shed', 'layout.json')))
    items = lay['sheds']['yard']['items']   # (the estate and a baked map use the yard's shed: items_from, like)
    books = [it for it in items if 'DIManual' in it.get('tags', [])]
    shelves = [it for it in items if 'DIManualShelf' in it.get('tags', [])]
    if not shelves:
        errors.append('the shed has no manual shelf (a prop tagged DIManualShelf in Data/Shed/layout.json)')
    if len(books) < len(shelf):
        errors.append(f'the shelf stands {len(books)} books for {len(shelf)} on the list (Data/Shed/layout.json, tag DIManual)')
    for e in errors:
        print('ERROR:', e)
    print(f'manuals: {len(shelf)} books, {pages} pages, {len(books)} on the shelf')
    print('MANUALS CHECK:', 'FAILED' if errors else 'PASS')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
