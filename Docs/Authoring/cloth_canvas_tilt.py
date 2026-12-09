"""
The Ranger's canvas tilt as Chaos Cloth (Docs/Physics.md "Cloth"), made in the editor on Si-Beast and kept in
Content/Authored/Cloth (Docs/Authoring.md: no Tools script writes there, so this lives in Docs and is run by hand,
in the editor's Python console or headless:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Docs/Authoring/cloth_canvas_tilt.py quit"

('quit' closes the editor when it is done.) It needs the editor hooks in Cloth/DICloth.h (UDIClothTools) built.

Makes, in /Game/Authored/Cloth (each made again if it is there):
  SM_DI_upg_canvasTilt_ranger_sheet   the sheet: one U of canvas over the hoops, in the tilt part's own frame
  DF_DI_upg_canvasTilt_ranger         its Dataflow graph (a copy of the engine's DF_StaticMeshClothTemplate)
  CA_DI_upg_canvasTilt_ranger         the cloth asset the game loads (Cloth/DICloth.cpp)
  MI_DI_upg_canvasTilt_ranger_canvas  its material: her trucks' surface material, two-sided, in the tilt's colour

The sheet: top and both sides, from just over the hoops' tops down to 40 cm over her floor, the length of the
tilt, in 5 cm squares, its top corners rounded as the hoops are bent; its UVs in metres (round, along), which
the graph scales by 100 into its sim patterns (cm). Pinned (max distance 0) within 3 cm of each of its 5 hoops,
at both ends and along its lashed bottom edges; free to belly up to MAXD (16) cm from 12 cm off each hoop and from 15 cm
above the lashing, as a real tilt moves in the wind and on rough ground. The tilt's own model keeps the hoops,
straps, front panel and rolled-up back flap (its solid sheet is cut from it: the cloth is the sheet). Between hoops
the sheet hangs at rest (SAG_TOP, SAG_SIDE: its slack, measured into its UVs), as a real tilt is never drum tight.

Heavy canvas: 0.6 kg/m2, stiff in stretch (XPBD warp and weft), soft enough in bending to belly, little damping;
drag 0.15 and lift 0.1 so the wind shows on it, gravity on. The weight map is worked out from the cloth's own sim
points (UDIClothTools.sim_points, in the order the map takes them) after a first build, then stored on the
graph's WeightMap_MaxDistance node as its weight list (UDIClothTools.set_weight_map) and built again.
"""
import math
import re
import sys

import unreal

KIND = 'ranger'
PART = 'upg_canvasTilt'
PART_MESH = '/Game/Vehicles/Ranger/SM_Ranger_upg_canvasTilt'
OUT = '/Game/Authored/Cloth'
SHEET = f'SM_DI_{PART}_{KIND}_sheet'
GRAPH = f'DF_DI_{PART}_{KIND}'
CLOTH = f'CA_DI_{PART}_{KIND}'
CANVAS = f'MI_DI_{PART}_{KIND}_canvas'
TEMPLATE = '/ChaosClothAsset/DF_StaticMeshClothTemplate'
CLOTH_TEMPLATE = '/ChaosClothAsset/CA_Template'
TERMINAL = 'ClothAssetTerminal'
STEP = 5.0        # cm between the sheet's points
HOOPS = 5         # steel hoops, evenly from 6 cm in from each end (Tools/vehicle_upgrades/role_models.py canvas_tilt)
HOOP_IN = 6.0     # cm in from each end to the first and last hoop
SIDE_DOWN = 40.0  # its sides come down to this far over the floor (cm)
OUTSIDE = 1.0     # cm the sheet lies outside the hoops
CORNER = 8.0      # cm radius of the hoops' bends at the top corners
MAXD = 16.0       # cm the canvas may move from where it lies, at its freest
TIE = 3.0         # cm each side of a hoop or lashing held fast
FREE_UP = 15.0    # cm above the lashed edge where it is fully free
FREE_OFF = 12.0   # cm off a hoop or end where it is fully free
SAG_TOP = 4.0     # cm the top hangs between hoops at rest (its slack: a real tilt is never drum tight)
SAG_SIDE = 3.0    # cm the sides fall in between hoops at rest

eal = unreal.EditorAssetLibrary
tools = unreal.DIClothTools
df = unreal.DataflowEditorBlueprintLibrary
gs_edit = unreal.GeometryScript_MeshEdits


def log(s):
    unreal.log_warning(f'[DeadIron] cloth authoring: {s}')


def first(r):
    """A Geometry Script call's result (Python hands out-parameters back as a tuple after it)."""
    return r[0] if isinstance(r, tuple) else r


def tilt_frame():
    """The tilt part's box in its own frame (cm): x across, y along, z up (about 216 x 294 x 155)."""
    mesh = unreal.load_asset(PART_MESH)
    box = mesh.get_bounding_box()
    lo, hi = box.min, box.max
    size = [hi.x - lo.x, hi.y - lo.y, hi.z - lo.z]
    order = sorted(range(3), key=lambda i: size[i])
    if order != [2, 0, 1]:
        raise RuntimeError(f'{PART_MESH} is {size} cm: expected z the least (up), then x (across), y the most (along)')
    return mesh, lo, hi


SURFACE = '/Game/Workshop/Materials/M_DIVehicleSurface'


def canvas_material(paint):
    """The cloth's canvas: two-sided (the sheet is one layer of triangles, seen from outside and from under the
    tilt), on the material her paint system draws the rebuilt trucks with (M_DIVehicleSurface, as
    DIWorkshopLook::MaterialFor picks it), else the tilt's own paint material; the tilt's colour as its default.
    In game DICloth::Wear carries her paint's colour and finish onto it."""
    mel = unreal.MaterialEditingLibrary
    surface = unreal.load_asset(SURFACE) if eal.does_asset_exist(SURFACE) else None
    path = f'{OUT}/{CANVAS}'
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(CANVAS, OUT, unreal.MaterialInstanceConstant,
                                                                unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, surface or paint)
    if surface:
        mel.set_material_instance_vector_parameter_value(mi, 'Color', mel.get_material_instance_vector_parameter_value(paint, 'Color'))
    o = mi.get_editor_property('base_property_overrides')
    o.set_editor_property('override_two_sided', True)
    o.set_editor_property('two_sided', True)
    mi.set_editor_property('base_property_overrides', o)
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


def material_of(mesh):
    """The tilt's canvas material: what its 'paint' slot has (the canvas section of the part)."""
    for s in mesh.static_materials:
        if str(s.material_slot_name) == 'paint' and s.material_interface:
            return s.material_interface
    raise RuntimeError(f'{PART_MESH} has no paint slot to take the canvas look from')


def layout(lo, hi):
    """The sheet's measures: half width, top, lashed bottom, its ends along, and its hoops."""
    w = (hi.x - lo.x) / 2 + OUTSIDE
    top = hi.z + OUTSIDE
    bottom = lo.z + SIDE_DOWN
    a0, a1 = lo.y, hi.y
    hoops = [a0 + HOOP_IN + i * ((a1 - a0 - 2 * HOOP_IN) / (HOOPS - 1)) for i in range(HOOPS)]
    return w, top, bottom, a0, a1, hoops


def profile(w, top, bottom):
    """Round the U at STEP: up the left side, over the top (its corners bent at CORNER), down the right.
    Returns [(x, z, s, nx, nz)], s the distance round from the left lashed edge (cm), (nx, nz) its inward way."""
    r = CORNER
    side = top - r - bottom
    arc = math.pi * r / 2
    flat = 2 * w - 2 * r
    total = 2 * side + 2 * arc + flat
    n = max(2, int(round(total / STEP)))
    out = []
    for i in range(n + 1):
        t = total * i / n
        if t <= side:
            x, z, nx, nz = -w, bottom + t, 1.0, 0.0
        elif t <= side + arc:
            a = (t - side) / r
            x, z = -w + r - r * math.cos(a), top - r + r * math.sin(a)
            nx, nz = math.cos(a), -math.sin(a)
        elif t <= side + arc + flat:
            x, z, nx, nz = -w + r + (t - side - arc), top, 0.0, -1.0
        elif t <= side + 2 * arc + flat:
            a = (t - side - arc - flat) / r
            x, z = w - r + r * math.sin(a), top - r + r * math.cos(a)
            nx, nz = -math.sin(a), -math.cos(a)
        else:
            x, z, nx, nz = w, top - r - (t - side - 2 * arc - flat), -1.0, 0.0
        out.append((x, z, t, nx, nz))
    return out


def sheet_mesh(points, tris, uvs):
    dm = unreal.DynamicMesh()
    for p in points:
        gs_edit.add_vertex_to_mesh(dm, p, defer_change_notifications=True)
    uvf = unreal.GeometryScript_UVs
    uvf.set_num_uv_sets(dm, 1)
    # (One UV element per point, shared by its triangles: the sheet is one UV island, one sim pattern.)
    elem = []
    for uv in uvs:
        r = uvf.add_uv_element_to_mesh(dm, 0, uv, defer_change_notifications=True)
        elem.append(r[1] if isinstance(r, tuple) else r)
    for (a, b, c) in tris:
        t = gs_edit.add_triangle_to_mesh(dm, unreal.IntVector(a, b, c), new_triangle_group_id=0, defer_change_notifications=True)
        t = t[1] if isinstance(t, tuple) else t
        uvf.set_mesh_triangle_uv_element_i_ds(dm, 0, t, unreal.IntVector(elem[a], elem[b], elem[c]), defer_change_notifications=True)
    unreal.GeometryScript_Normals.recompute_normals(dm, unreal.GeometryScriptCalculateNormalsOptions())
    return dm


def make_sheet(lo, hi, canvas):
    w, top, bottom, a0, a1, hoops = layout(lo, hi)
    cross = profile(w, top, bottom)
    n_along = max(2, int(round((a1 - a0) / STEP)))
    alongs = [a0 + (a1 - a0) * i / n_along for i in range(n_along + 1)]
    cols = len(cross)
    # Its slack: between each pair of hoops (and each end and its hoop) it hangs in, deepest midway, as a real
    # tilt does at rest; none at the lashed edge. Its UVs (the sim pattern, whose lengths are the canvas's rest
    # lengths) are measured along the hanging shape, so the slack is real cloth, not stretch: the wind can belly
    # it out and gravity lets it hang.
    stops = sorted([a0, a1] + hoops)
    def bay(y):
        for u0, u1 in zip(stops, stops[1:]):
            if u0 <= y <= u1 and u1 > u0:
                return math.sin(math.pi * (y - u0) / (u1 - u0))
        return 0.0
    grid = []
    for y in alongs:
        row = []
        for (x, z, s, nx, nz) in cross:
            low = _ease((z - bottom) / FREE_UP)
            depth = (SAG_SIDE + (SAG_TOP - SAG_SIDE) * max(0.0, -nz)) * bay(y) * low
            row.append(unreal.Vector(x + nx * depth, y, z + nz * depth))
        grid.append(row)
    dist = lambda p, q: math.sqrt((p.x - q.x) ** 2 + (p.y - q.y) ** 2 + (p.z - q.z) ** 2)
    points, uvs = [], []
    for r, row in enumerate(grid):
        u = 0.0
        for c, p in enumerate(row):
            if c:
                u += dist(row[c - 1], p)
            v = sum(dist(grid[k - 1][c], grid[k][c]) for k in range(1, r + 1))
            points.append(p)
            uvs.append(unreal.Vector2D(u / 100.0, v / 100.0))
    tris = []
    for r in range(len(alongs) - 1):
        for c in range(cols - 1):
            i = r * cols + c
            tris += [(i, i + 1, i + cols), (i + 1, i + cols + 1, i + cols)]
    dm = sheet_mesh(points, tris, uvs)
    # (Faces out: the first triangle is on the left side, whose outside is -x. Wound the other way if not.)
    n = first(unreal.GeometryScript_MeshQueries.get_triangle_face_normal(dm, 0))
    flipped = n.x > 0
    if flipped:
        tris = [(a, c, b) for (a, b, c) in tris]
        dm = sheet_mesh(points, tris, uvs)
    path = f'{OUT}/{SHEET}'
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.enable_recompute_normals = False
    opts.enable_recompute_tangents = True
    opts.enable_nanite = False
    opts.enable_collision = False
    sm = first(unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, opts))
    if not sm:
        raise RuntimeError(f'could not make {path}')
    sm.set_material(0, canvas)
    eal.save_loaded_asset(sm, False)
    log(f'{SHEET}: {len(points)} points ({len(alongs)} along x {cols} round), {len(tris)} triangles, '
        f'{2 * w:.0f} cm across, top at {top:.1f}, lashed at {bottom:.1f}, {a1 - a0:.0f} cm long, '
        f'hanging {SAG_TOP:.0f} cm on top and {SAG_SIDE:.0f} cm at the sides between hoops'
        f'{" (wound the other way)" if flipped else ""}')
    return sm


def set_node(graph, node, prop, value):
    if not df.set_dataflow_node_property(graph, node, prop, value):
        raise RuntimeError(f'{GRAPH}: could not set {node}.{prop} = {value}')


def weighted(name, v):
    return f'(bIsAnimatable=True,Low={v:.6f},High={v:.6f},WeightMap="{name}")'


def make_graph(sheet):
    path = f'{OUT}/{GRAPH}'
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    graph = eal.duplicate_asset(TEMPLATE, path)
    if not graph:
        raise RuntimeError(f'could not copy {TEMPLATE} to {path}')
    sm = sheet.get_path_name()
    for node in ('StaticMesh_SIM', 'StaticMesh_Render', 'StaticMeshImport_SIM', 'StaticMeshImport_RENDER'):
        set_node(graph, node, 'StaticMesh', sm)
    for node in ('StaticMeshImport_SIM', 'StaticMeshImport_RENDER'):
        # (The sheet's UVs are in metres: its sim patterns in cm.)
        set_node(graph, node, 'UVScale', '(X=100.000000,Y=100.000000)')
    # Max distance: 0 where the map is 0 (held fast: kinematic, the tethers' fixed ends), MAXD where it is 1.
    set_node(graph, 'SimulationMaxDistanceConfig', 'MaxDistance', f'(bIsAnimatable=True,Low=0.000000,High={MAXD:.6f},WeightMap="MaxDistance")')
    # Heavy canvas.
    set_node(graph, 'SimulationMassConfig', 'MassMode', 'Density')
    set_node(graph, 'SimulationMassConfig', 'Density', '0.600000')
    set_node(graph, 'SimulationMassConfig', 'DensityWeighted', '(Low=0.600000,High=0.600000,WeightMap="Density")')
    for p in ('StretchStiffnessWarp', 'StretchStiffnessWeft', 'StretchStiffnessBias'):
        set_node(graph, 'SimulationStretchConfig', p, weighted(p, 10000.0))
    for p, v in (('BendingStiffnessWarp', 2.5), ('BendingStiffnessWeft', 2.5), ('BendingStiffnessBias', 2.0),
                 ('BucklingStiffnessWarp', 1.0), ('BucklingStiffnessWeft', 1.0), ('BucklingStiffnessBias', 0.8)):
        set_node(graph, 'SimulationBendingConfig', p, weighted(p, v))
    set_node(graph, 'SimulationDampingConfig', 'DampingCoefficientWeighted', weighted('DampingCoefficient', 0.02))
    # (Drag and lift up from the template's 0.035, so the wind and her speed through the air show on it.)
    set_node(graph, 'SimulationAerodynamicsConfig', 'Drag', weighted('Drag', 0.15))
    set_node(graph, 'SimulationAerodynamicsConfig', 'Lift', weighted('Lift', 0.10))
    for node in ('SimulationMaxDistanceConfig', 'SimulationMassConfig', 'SimulationStretchConfig', 'SimulationBendingConfig',
                 'SimulationDampingConfig', 'SimulationAerodynamicsConfig', 'StaticMeshImport_SIM'):
        for p in tools.node_properties(graph, node):
            if any(k in p for k in ('MaxDistance', 'Density', 'Stiffness', 'Damping', 'Drag', 'Lift', 'MassMode', 'StaticMesh', 'UVScale')):
                log(f'  {node}.{p}')
    eal.save_loaded_asset(graph, False)
    return graph


def make_cloth(graph):
    path = f'{OUT}/{CLOTH}'
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    cloth = eal.duplicate_asset(CLOTH_TEMPLATE, path)
    if not cloth:
        raise RuntimeError(f'could not copy {CLOTH_TEMPLATE} to {path}')
    if not tools.set_graph(cloth, graph, TERMINAL):
        raise RuntimeError(f'{CLOTH}: could not point it at {GRAPH}')
    if not tools.rebuild(cloth):
        raise RuntimeError(f'{CLOTH}: could not build it from {GRAPH}')
    return cloth


def _ease(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def weight(p, hoops, a0, a1, bottom):
    """0 where it is held (on a hoop, at an end, at its lashed bottom edge), easing to 1 midway between."""
    span = (hoops[1] - hoops[0]) / 2
    d_hoop = min(abs(p.y - h) for h in hoops + [a0, a1])
    f_hoop = _ease((d_hoop - TIE) / max(1.0, min(span, FREE_OFF) - TIE))
    f_low = _ease((p.z - bottom - TIE) / (FREE_UP - TIE))
    return min(f_hoop, f_low)


def main():
    mesh, lo, hi = tilt_frame()
    canvas = canvas_material(material_of(mesh))
    log(f'{PART_MESH}: box {lo.x:.1f},{lo.y:.1f},{lo.z:.1f} .. {hi.x:.1f},{hi.y:.1f},{hi.z:.1f}; canvas {canvas.get_path_name()}')
    sheet = make_sheet(lo, hi, canvas)
    graph = make_graph(sheet)
    cloth = make_cloth(graph)
    sim = list(tools.sim_points(cloth))
    if not sim:
        raise RuntimeError(f'{CLOTH}: built with no sim points (see the log for the graph\'s errors)')
    _, _, bottom, a0, a1, hoops = layout(lo, hi)
    wts = [weight(p, hoops, a0, a1, bottom) for p in sim]
    if not tools.set_weight_map(graph, 'WeightMap_MaxDistance', wts):
        raise RuntimeError(f'{GRAPH}: could not store the max distance map')
    eal.save_loaded_asset(graph, False)
    if not tools.rebuild(cloth):
        raise RuntimeError(f'{CLOTH}: could not build it again with its map')
    what = tools.describe(cloth)
    log(f'{CLOTH}: {what}')
    m = re.search(r'map MaxDistance: \d+ values ([\d.]+)\.\.([\d.]+)', what)
    if not m or float(m.group(2)) <= 0.0:
        raise RuntimeError(f"{CLOTH}: its MaxDistance map didn't come through: it would be held fast all over")
    eal.save_loaded_asset(cloth, False)
    held = sum(1 for w in wts if w <= 0.0)
    free = sum(1 for w in wts if w >= 0.9)
    log(f'{CLOTH}: {len(sim)} sim points, {held} held fast, {free} nearly free (9 tenths or more of {MAXD:.0f} cm), the rest between')


if __name__ == '__main__':
    try:
        main()
    finally:
        if 'quit' in sys.argv[1:]:
            unreal.SystemLibrary.quit_editor()
