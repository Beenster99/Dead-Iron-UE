# Workshop manuals (sample: the Lochaber Scout)

The person's ask (1 Dec 2026): a shelf in the shed with one book per vehicle; a book opens with a contents page,
photos and drawings of the vehicle, and chapter by chapter how to remove, repair and upgrade her parts (body
panels left out). Our own style: nothing taken from any real manual series. This folder makes the books from the
game's own data, so a book always matches the game. Step 1 is one sample (the Scout) to look at in a browser;
the in-game shelf and book come after the person has reviewed it.

    python3 Tools/manual/manual_data.py scout build/manual/scout/data.json      # needs g++ (builds dump_faults.cpp)
    pip install bpy                                                            # Blender as a Python module
    python3 Tools/manual/render_manual.py build/manual/scout/data.json build/manual/scout/img
    python3 Tools/manual/make_preview.py build/manual/scout                    # -> build/manual/scout/book/index.html

| File | What it does |
|---|---|
| `manual_data.py` | Chapters and jobs from `Data/Vehicles/<kind>/vehicle.json` (fixings, bolts, mass, `on`/`under`, bonnet), the torque rule (`SpecTorque`, copied), faults she can have and how each is put right (`Sim/Fix/Faults`, `Diagnosis` through `dump_faults.cpp`), the board's checks (`Data/Diagnosis`), upgrades, prices (`Data/Shop/prices.json`), tools (`Data/Kit/items.json`). |
| `dump_faults.cpp` | Prints `Faults()` with `FaultApplies` for a kind, and every `Diagnosis` row, as JSON. |
| `render_manual.py` | Blender renders on a transparent ground: the cover's line work, her photo, a photo and an exploded line drawing per chapter (with callout positions), a locator per job (her pale, the part orange), each tool, each upgrade family. |
| `make_preview.py`, `book_template.html` | Crops the pictures onto paper and lays the book out; the page breaks itself into 620 x 880 pages in the browser and opens as a two-page spread. |
