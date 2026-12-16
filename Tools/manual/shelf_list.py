#!/usr/bin/env python3
"""Writes Data/Manuals/shelf.json: the books on the shed's manual shelf, in shelf order, for the game
(Source/DeadIron/Manuals). One per vehicle whose book has been made (Data/Manuals/<kind>/pages.json).

Order: driven vehicles from lightest to heaviest, then trailers. Each book's cloth colour is picked from a
small set so neighbours differ; the spine carries the vehicle's name.
"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from manual_data import book_name

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
CLOTH = ['#23372d', '#5a2a22', '#24344a', '#4a3f24', '#3b2a44', '#2d4a46', '#4f4f4a', '#5b3a1e']


def main():
    idx = json.load(open(os.path.join(REPO, 'Data/Vehicles/index.json')))['kinds']
    books = []
    for kind in idx:
        pj = os.path.join(REPO, 'Data/Manuals', kind, 'pages.json')
        if not os.path.exists(pj):
            continue
        v = json.load(open(os.path.join(REPO, 'Data/Vehicles', kind, 'vehicle.json')))
        sim = json.load(open(os.path.join(REPO, 'Data/Sim/Vehicles', kind + '.json')))
        pages = json.load(open(pj))['pages']
        books.append(dict(kind=kind, name=book_name(kind, v)[0], pages=len(pages), trailer=bool(sim.get('trailer')), mass=v['mass']))
    books.sort(key=lambda b: (b['trailer'], b['mass']))
    for i, b in enumerate(books):
        b['cloth'] = CLOTH[i % len(CLOTH)]
        del b['mass']
    out = os.path.join(REPO, 'Data/Manuals/shelf.json')
    with open(out, 'w') as f:
        json.dump(dict(books=books), f, indent=1)
    print(out, len(books), 'books')


if __name__ == '__main__':
    main()
