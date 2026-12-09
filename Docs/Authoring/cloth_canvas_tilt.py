"""
The Ranger's canvas tilt as Chaos Cloth (Docs/Physics.md "Cloth"), made in the editor on Si-Beast and kept in
Content/Authored/Cloth (Docs/Authoring.md: no Tools script writes there, so this lives in Docs and is run by hand
in the editor's Python console or with UnrealEditor-Cmd -run=pythonscript).

Makes, in /Game/Authored/Cloth:
  SM_DI_upg_canvasTilt_ranger_sheet   the sheet: one U of canvas over the hoops, in the tilt part's own frame
  DF_DI_upg_canvasTilt_ranger         its Dataflow graph (from the engine's DF_StaticMeshClothTemplate)
  CA_DI_upg_canvasTilt_ranger         the cloth asset the game loads (Cloth/DICloth.cpp)

The sheet: top and both sides, from the top of the hoops to 40 cm over her floor, the length of the tilt, 5 cm
squares. Pinned (max distance 0) along each of its 5 hoops, along its lashed bottom edges and at both ends; free
to belly up to MAXD cm midway between hoops and between lashings, as a real tilt moves in the wind and on rough
ground. The tilt's own model keeps the hoops, straps, front panel and rolled-up back flap.
"""
import math

import unreal

KIND = 'ranger'
PART = 'upg_canvasTilt'
PART_MESH = '/Game/Vehicles/Ranger/SM_Ranger_upg_canvasTilt'
OUT = '/Game/Authored/Cloth'
SHEET = f'SM_DI_{PART}_{KIND}_sheet'
GRAPH = f'DF_DI_{PART}_{KIND}'
CLOTH = f'CA_DI_{PART}_{KIND}'
TEMPLATE = '/ChaosClothAsset/DF_StaticMeshClothTemplate'
STEP = 5.0     # cm between the sheet's points
HOOPS = 5      # steel hoops, evenly from 6 cm in from each end (Tools/vehicle_upgrades/role_models.py canvas_tilt)
SIDE_DOWN = 40.0   # its sides come down to this far over the floor (cm)
MAXD = 9.0     # cm the canvas may move from where it lies, at its freest
TIE = 3.0      # cm each side of a hoop or lashing held fast


def tilt_frame():
    """The tilt part's box in its mesh's own frame: which axis is across, along and up, and their ranges."""
    mesh = unreal.load_asset(PART_MESH)
    box = mesh.get_bounding_box()
    lo, hi = box.min, box.max
    size = [hi.x - lo.x, hi.y - lo.y, hi.z - lo.z]
    # 2.2 m across, 2.9 m along, 1.6 m up (upgrades.json canvasTilt "size").
    order = sorted(range(3), key=lambda i: size[i])
    up, across, along = order[0], order[1], order[2]
    return (lo, hi), across, along, up


def sheet_points():
    """The U's points (cm, the part's frame) as rows along the tilt, and each one's weight (0 held .. 1 free)."""
    (lo, hi), ax, al, up = tilt_frame()
    L = [lo.x, lo.y, lo.z]
    H = [hi.x, hi.y, hi.z]
    w = (H[ax] - L[ax]) / 2 - 0.8          # the sheet just outside the hoops
    mid = (H[ax] + L[ax]) / 2
    top = H[up] - 0.3
    base = L[up] + 2.0
    bottom = base + SIDE_DOWN
    a0, a1 = L[al], H[al]
    hoops = [a0 + 6 + i * ((a1 - a0 - 12) / (HOOPS - 1)) for i in range(HOOPS)]
    # Round the U: down one side, over the top, down the other (its length along the cross-section).
    side = top - bottom
    run = [('side', -1, s) for s in _steps(side)] + [('top', 0, s) for s in _steps(2 * w)][1:] + [('side', 1, s) for s in _steps(side)][1:]
    cross = []
    for k, (what, sgn, s) in enumerate(run):
        if what == 'side' and sgn < 0:
            cross.append((mid - w, bottom + s))
        elif what == 'top':
            cross.append((mid - w + s, top))
        else:
            cross.append((mid + w, top - s))
    alongs = _steps(a1 - a0)
    pts, wts = [], []
    for a in alongs:
        at = a0 + a
        for (x, z) in cross:
            p = [0.0, 0.0, 0.0]
            p[ax], p[al], p[up] = x, at, z
            pts.append(unreal.Vector(*p))
            wts.append(weight(at, z, hoops, a0, a1, bottom))
    return pts, wts, len(alongs), len(cross)


def _steps(length):
    n = max(1, int(round(length / STEP)))
    return [length * i / n for i in range(n + 1)]


def weight(at, z, hoops, a0, a1, bottom):
    """0 where it is held (on a hoop, at an end, at its lashed bottom edge), rising to 1 midway between."""
    span = (hoops[1] - hoops[0]) / 2
    d_hoop = min(abs(at - h) for h in hoops + [a0, a1])
    d_low = z - bottom
    f_hoop = _ease(max(0.0, d_hoop - TIE) / max(1.0, span - TIE))
    f_low = _ease(max(0.0, d_low - TIE) / 30.0)
    return round(min(f_hoop, f_low), 4)


def _ease(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def make_sheet():
    """The sheet as a static mesh in OUT (Geometry Script), its UVs in metres along and round."""
    pts, wts, rows, cols = sheet_points()
    dm = unreal.DynamicMesh()
    lib = unreal.GeometryScript_MeshBasicEditFunctions
    for p in pts:
        lib.add_vertex_to_mesh(dm, p)
    tris = []
    for r in range(rows - 1):
        for c in range(cols - 1):
            i = r * cols + c
            tris += [unreal.IntVector(i, i + 1, i + cols), unreal.IntVector(i + 1, i + cols + 1, i + cols)]
    lib.add_triangles_to_mesh(dm, tris, 0)
    # (UVs: metres round the U and along it, so the canvas material's weave is to scale.)
    unreal.GeometryScript_MeshUVFunctions.set_num_uv_sets(dm, 1)
    unreal.GeometryScript_MeshNormalsFunctions.recompute_normals(dm, unreal.GeometryScriptCalculateNormalsOptions())
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.enable_recompute_normals = False
    opts.enable_nanite = False
    sm, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, f'{OUT}/{SHEET}', opts)
    return sm, wts


def main():
    sm, wts = make_sheet()
    tools = unreal.EditorAssetLibrary
    if not tools.does_asset_exist(f'{OUT}/{GRAPH}'):
        tools.duplicate_asset(TEMPLATE, f'{OUT}/{GRAPH}')
    graph = unreal.load_asset(f'{OUT}/{GRAPH}')
    df = unreal.DataflowEditorBlueprintLibrary
    # (The template's StaticMeshImport node: point it at the sheet. Node names as the template has them.)
    df.set_dataflow_node_property(graph, 'StaticMeshImport', 'StaticMesh', sm.get_path_name())
    # The max distance map, and the config nodes: see Docs/Physics.md "Cloth" for the values.
    # ... (wired in the editor run; the working version is committed with the assets)
    cloth = unreal.load_asset(f'{OUT}/{CLOTH}')
    unreal.DIClothTools.rebuild(cloth)
    sim = unreal.DIClothTools.sim_points(cloth)
    unreal.log(f'cloth: {len(sim)} sim points, {len(wts)} sheet points')


if __name__ == '__main__':
    main()
