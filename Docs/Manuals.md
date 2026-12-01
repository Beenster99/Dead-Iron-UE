# Workshop manuals

A shelf of workshop manuals stands on the shed's west wall: one book for every vehicle, its name down the
spine. Looking at a book lights it up gold and names its vehicle; a left click (or E, or the pad's A) opens
it. The player's help topic is `Data/Help/Topics/workshop-manuals.md`.

The books are our own: no other publisher's name, cover look or layout. Their voice: the vehicle is
always "it", never "she" or "her" (the person, 2026-12-01; the game's own fault text says "she", so the
generator turns it), and no prices anywhere (the parts book has those).

## What is in a book

Cover, title page, contents (every line links to its page), using this book, the vehicle at a glance,
tools for the job, torque settings, lifting and holding it, routine servicing, then a chapter for each
part of the vehicle that has parts on it (engine, fuel, ignition or glow plugs, cooling, electrics,
transmission, axles, brakes, steering, wheels, the hitch for trailers). Each chapter opens with a picture
of the vehicle with that chapter's parts lit and an exploded drawing whose parts have thin dashed lines
back to where they sit; then a page per job: what it is, the tools, the parts it gives, the steps off and
on, its faults. After the chapters: faults and their fixes, upgrades and kit, the diesel conversion where
the vehicle has one, a full parts manifest (every part with its weight and specification), and the parts
index. A vehicle with no engine (a trailer) gets only the chapters it has parts for.

## How a book is made (Tools/manual)

Outside the game, from the vehicle's own data, so a book always matches the game:

1. `manual_data.py <kind>`: the vehicle's parts (Data/Vehicles/<kind>), sim (Data/Sim/Vehicles), faults
   and jobs gathered into `build/manual/<kind>/data.json`.
2. `render_manual.py`: Blender (bpy, Cycles, Freestyle lines) renders the hero, cover and side pictures,
   each chapter's lit picture and exploded drawing, each job's picture and the upgrades. Offsets for the
   exploded parts are set by hand on the Scout and scaled to each vehicle by its engine and wheel sizes.
3. `make_preview.py`: the book as one HTML page (`book_template.html`), laid out into pages in the
   browser; its search box is always at the top.
4. `export_pages.js`: Playwright opens the book, shows each page alone and saves it as
   `Data/Manuals/<kind>/pages/NNN.jpg` (930 x 1320), with `pages.json`: each page's words (the search),
   the headings on it, and its links (where on the page, 0..1, and the page they go to).
5. `shelf_list.py`: `Data/Manuals/shelf.json`, the books in shelf order (driven vehicles lightest to
   heaviest, then trailers) with each one's cloth colour.

`build_all.sh [kind...]` runs all five for every vehicle (about ten minutes a vehicle on four cores). Run
it again whenever a vehicle's parts, faults or jobs change.

## In the game (Source/DeadIron/Manuals)

- `Sim/Manuals/Manual.h`: plain C++ (SimTest/Manuals): reading `pages.json` and `shelf.json`, the
  search (any case, runs of spaces; one hit per heading per page, headings that match first), which pages
  a spread shows (the cover alone on the right, then odd on the left, even on the right), turning, and the
  page counter.
- `UDIManualsSubsystem`, on every machine: the shelf's books are shed props tagged `DIManual` (the shelf
  itself `DIManualShelf`, Data/Shed/layout.json); it gives them their vehicles left to right as
  `shelf.json` lists them, tints each cloth (`Tint` on its cloth material), prints the name down the spine
  and hides any spare book. It gives the local player their `UDIManualHands`.
- `UDIManualHands`: the book nearest the line of sight within 2.2 m glows (M_FitGlow, gold) and the prompt
  names it; Interact opens `SDIManualReader` as a panel.
- `SDIManualReader`: the page pictures as a spread (loaded as they are turned to, a few kept), the links
  as buttons over them, the search down the left, Contents / Index / Back / Put it back.

Nothing goes over the network: a book is read on the reader's own screen, so every player can read at the
same time, the same book or another, and the game carries on round them.

## Checks

- SimTest/Manuals: spreads, turning, the counter and the search on a made-up book; then every book on the
  shelf: it reads, has a picture for every page, words on every page, links, a contents page and an
  index, never says "she" or "her", and has no prices; trailers stand after the driven vehicles.
- `.github/workflows/manuals.yml`: `Tools/manual/check_manuals.py`: shelf.json lists a book for every
  vehicle that has one, every book's pages are there, and the shelf has a book prop for each.
- On the PC, `Tools/manual/manual_test.ps1` (`-DIManualTest`, Manuals/DIManualTest.h): the shelf with its
  books and spines, looking at a book makes it glow, it opens at its cover, the contents' links, turning,
  the index, the search, then every other book opens.
