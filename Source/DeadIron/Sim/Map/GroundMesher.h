// THE GROUND AS MESHES, built in the game from a map pack (map baker M1, Docs/Map.md "Drawing a baked
// map"). The estate's ground is drawn from meshes the editor made in advance (Nanite tiles, Tools/map/
// make_terrain.py); a packaged game can't make those, so a baked map's ground is built here, a chunk at a
// time, finest near the players and coarser away from them.
//
// At step 1 (every 2 m point) a chunk is exactly the ground contract (Docs/Map.md "The ground contract"):
// the same points, each cell split from its (+x, -z) corner to its (-x, +z) corner, so what is drawn is
// what the trucks and the ruts read. Coarser steps take every 2nd, 4th... point. Each chunk hangs a skirt
// under its edges, so where a fine chunk meets a coarse one there is no crack to see the sky through: each
// skirt point hangs down to the lowest survey point on its edge within SkirtReach points either side, so it
// reaches under any neighbour's edge at any step up to SkirtReach (a neighbour's edge between two of its own
// points never dips below the lower of them). A fixed 1.5 x step skirt left gaps of up to 6 m on burn banks
// and crags (seen as holes in the hills: GroundSkirtGap measures them).
// Cells of class bridge are left out at step 1 (the deck is drawn over them), as the estate's tiles do.
//
// Positions are sim metres (x east, y up, z south). Triangles are wound as the game's other ground meshes
// (the rut patch, the proving ground): a, c, b and b, c, d for a cell's corners a (-x,-z), b (+x,-z),
// c (-x,+z), d (+x,+z). Plain C++17.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace DeadIronSim
{
class FEstateGround;

struct GroundChunkSpec
{
	int I0 = 0, J0 = 0;   // the chunk's north-west grid point
	int Cells = 125;	  // grid cells across (both ways); the chunk ends at the field's edge
	int Step = 1;		  // 1, 2, 4, 8...: every Step-th point
	double Skirt = 3.0;	  // m the skirt hangs under the edge at least (0: no skirt at all)
	int SkirtReach = 16;  // points either side along the edge whose lowest the skirt reaches under (the coarsest step)
	// Where the ground must not be drawn, sim metres {MinX, MinZ, MaxX, MaxZ}: the shed's inspection pit
	// (Docs/Shed.md "Painted bays and the pit"), whose floor slab covers the ragged edge. At step 1 every cell
	// that touches one is left out (as make_terrain.py leaves them out of the estate's tiles).
	std::vector<std::array<double, 4>> Holes;
};

// Whether the ground cell with its north-west corner at (X, Z), Size metres across, touches a hole.
bool GroundCellInHole(const std::vector<std::array<double, 4>>& Holes, double X, double Z, double Size);

struct GroundChunkMesh
{
	std::vector<float> Pos;	   // x, y, z per vertex (sim metres)
	std::vector<float> Nrm;	   // x, y, z per vertex, unit, up-facing
	std::vector<float> UV;	   // u, v per vertex: x / 4 m, z / 4 m (the proving ground's)
	std::vector<int32_t> Tri;  // 3 per triangle
	int Vertices() const { return int(Pos.size() / 3); }
	int Triangles() const { return int(Tri.size() / 3); }
	void Clear()
	{
		Pos.clear();
		Nrm.clear();
		UV.clear();
		Tri.clear();
	}
};

// Builds one chunk. Empty if the chunk lies off the field.
void BuildGroundChunk(const FEstateGround& G, const GroundChunkSpec& S, GroundChunkMesh& Out);

// The step a chunk is drawn at for a viewer Distance metres from its nearest point: 1 within Near,
// doubling each time the distance doubles, at most MaxStep.
int GroundStepFor(double Distance, double Near = 400.0, int MaxStep = 16);
// The step a chunk drawn at `Current` should go to: `Current` kept while it is right for any distance within
// `Margin` m of this one (a camera swinging round its player on a boundary would otherwise have the chunk
// rebuilt back and forth, a hitch each time), else GroundStepFor's. Current 0 (not drawn yet): GroundStepFor's.
int GroundStepKeep(double Distance, int Current, double Near = 400.0, double Margin = 40.0, int MaxStep = 16);

// The eight ground layers' weights (Tools/map/make_terrain.py layer_weights: 0 grass, 1 moor, 2 peat/mud,
// 3 forest floor, 4 gravel, 5 rock, 6 tarmac, 7 stones), each the share of that layer's classes in the 3 x 3
// points round a point, as two RGBA pictures Px by Px over the field (row 0 north), 0..255. The ground's
// material reads its layers from these by world position, as the estate's reads make_terrain's pictures.
void BuildGroundWeights(const FEstateGround& G, int Px, std::vector<uint8_t>& A, std::vector<uint8_t>& B);
// How far (m) the worst gap between two neighbouring chunks' edges, drawn at steps StepA and StepB, stands
// out of the skirts that should hide it, over every chunk edge of a field cut into Cells-cell chunks:
// 0 when every gap is covered (nothing to see the sky through). Skirts as BuildGroundChunk hangs them for
// the spec's Skirt and SkirtReach. Also counts the uncovered edge points into Uncovered when given.
double GroundSkirtGap(const FEstateGround& G, int Cells, int StepA, int StepB, const GroundChunkSpec& Skirts, long long* Uncovered = nullptr);
// The lowest a skirt at edge point Index (of the edge's points Line, heights) reaches, as BuildGroundChunk hangs it.
double GroundSkirtBottom(const std::vector<double>& Line, int Index, double Top, double Skirt, int Reach);

// A class's layer (make_terrain.py LAYER_OF).
int GroundLayerOf(int Class);
} // namespace DeadIronSim
