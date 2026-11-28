# Where Tools/env and Data/Env come from

Copied, never changed at the source. Both source repositories are the person's own; nothing was
written to either.

| Here | From | Commit |
| --- | --- | --- |
| `Tools/env/torque_shed/*.py`, `Tools/env/torque_shed/props/` | `Beenster99/torque-shed-ue` `Tools/` (environment generators only) | 995aa58 (26 Nov 2026) |
| `Data/Env/TorqueShed/Props/` | torque-shed-ue `Data/Props/` (the barn and workshop props, their materials, Fab list) | same |
| `Data/Env/TorqueShed/Foliage/` | torque-shed-ue `Data/Buttertubs/Foliage/` (the plant meshes and their table; not `instances.bin`, Buttertubs' own placement) | same |
| `Data/Env/TorqueShed/Far/` | torque-shed-ue `Data/Buttertubs/Far/` (far limestone scars and turf shelves) | same |
| `Data/Env/TorqueShed/Walls/` | torque-shed-ue `Data/RideUK/Walls/` (drystone walls in six regional styles; style 4, `_16` to `_19`, is a Scottish granite dyke) | same |
| `Data/Env/TorqueShed/Ford/` | torque-shed-ue `Data/Buttertubs/Props/SM_GravelWash_*` (stream gravel for fords) | same |
| `Tools/env/housebuilder/` | `Beenster99/HouseBuilder` (FredDibnah) `tools/assets/` without `vendor/` (68 MB of torque-shed copies) | cf49c27 (28 Nov 2026) |
| `Data/Env/FredDibnah/Models`, `Textures`, `materials.json`, `env_props.json` | HouseBuilder `modules/assets/internal/`, converted by `Tools/env/convert_housebuilder.py` | same |

## Left out on purpose

- torque-shed-ue's Nanite trees (`Data/Buttertubs/Trees`, 540 MB): too big for the repository.
  `Tools/env/torque_shed/tree_models.py` grows them (14 British species including Scots pine, Sitka
  spruce and larch) on the PC.
- torque-shed-ue's hedges (42 MB) and gardens (30 MB): lowland; a hill estate has few. Their
  generators (`make_hedges.py`) are here. FredDibnah's `landscape.hedge.*` are brought in instead.
- Buttertubs' terrain tiles, road and village buildings: that is a Yorkshire map. The LiDAR tools are
  here for the Scottish one.
- FredDibnah's copies of torque-shed models (`industrial.workshop.*`, `industrial.yard.*`,
  `landscape.rock.gritstone_*`/`scar_*`/`scree_*` match torque-shed's rocks): the originals are in
  `Data/Env/TorqueShed`, and FredDibnah's rocks are kept because they carry masses.
- Anything bought on Fab: never committed (`Data/Env/TorqueShed/Props/fab.json` only lists them).

## The copies' paths

The torque-shed and HouseBuilder scripts are verbatim, so they still read and write their own
repositories' layouts (`Data/Buttertubs`, `Data/RideUK`, `modules/assets/internal`). Run them in a
checkout of their own repository, or point them here when the first map is built; the map's own
generators will live beside them in `Tools/env/`.
