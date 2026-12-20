"""Surface tags the rebuilt Scout's body parts gain for detail (the person, 2 Dec 2026 17:49: "a more noticeable
difference in materials. Like headlight lenses, chrome edhes, trim lights, rubber around windows ..."). Read by
blender/scout.py (so its Parts accept the tags) and scout_roof.py (changes.json addSurfaces)."""
BODY_ADDS = {
    "lid": ["black_metal"],
    "lampL": ["chrome", "rubber"], "lampR": ["chrome", "rubber"],
    "wingL": ["chrome", "rubber"], "wingR": ["chrome", "rubber"],
    "sideL": ["chrome", "rubber", "black_metal", "raw_steel"], "sideR": ["chrome", "rubber", "black_metal", "raw_steel"],
    "doorL": ["chrome", "rubber"], "doorR": ["chrome", "rubber"],
    "screenFrame": ["chrome", "rubber"],
    "scuttle": ["chrome"],
    "grille": ["chrome"],
    "bumper": ["chrome"],
}
# Parts whose box or outline grows a little with that detail (seals, nozzles, wipers, handles, steps).
BODY_GROWS = ["lampL", "lampR", "wingL", "wingR", "scuttle", "bumper", "screenFrame", "grille", "tailgate",
              "sideL", "sideR", "doorL", "doorR"]
