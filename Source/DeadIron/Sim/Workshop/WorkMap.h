// What has been done where on one part: how bare (blasted), primed and painted each bit of its surface
// is, so the work stays where it was done, whoever did it, and after the tool is put down.
//
// The part's paintable surface is covered in points (its own .glb triangles, sampled by
// SampleTriangles about Cell apart: the same points on every machine). Each holds three amounts,
// 0 .. 255: Bare, Primer and Paint. A spray or blast job (Coverage) lays its film on them as it goes;
// the sprayer's machine sends how far each point got to the host, which lays it here and sends the
// map on to everyone in chunks. The layers stack as the real ones do: a blast strips the primer and
// paint where it cuts, primer covers paint, paint goes over all. The painted areas are one colour, the
// one sprayed last.
//
// For drawing, WorkAtlas lays the points into small cubes round the part, up to 64 a side, and
// packs their slices side by side into one BGRA image (as Coverage's own atlas): M_DIVehiclePaint
// reads it at each pixel in the part's own frame.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"
#include "Workshop/Finish.h"

namespace DeadIronWorkshop
{
using DeadIronSim::V3;

class WorkMap
{
public:
	static constexpr double Cell = 2.0;          // cm between points (3 before the clip-style rework)
	static constexpr int MaxPoints = 9000;       // a big part is sampled coarser to stay under this
	static constexpr int ChunkPoints = 512;      // points in one chunk sent over the wire
	static constexpr uint8_t Full = 204;         // a point this covered shows the layer fully

	std::vector<V3> Points;                       // the part's mesh frame, cm
	std::vector<V3> Normals;
	double Spacing = Cell;
	std::vector<uint8_t> Bare, Primer, Paint;
	int PaintColour = -1;                         // the painted areas' colour and finish
	std::string PaintFinish;

	// Samples the part's paintable triangles (mesh frame, cm). False if there's nothing to work.
	bool Setup(const std::vector<V3>& Pos, const std::vector<uint32_t>& Idx);
	size_t Size() const { return Points.size(); }
	bool Any() const;
	void Clear();

	// A pass of Act reaching points Idx by Amount (0 .. 255: how fully each is covered). A paint pass
	// carries its colour and finish. Returns how many points changed.
	int Lay(EAct Act, const std::vector<uint32_t>& Idx, const std::vector<uint8_t>& Amount, int Colour = -1, const std::string& Finish = std::string());
	// How much of the part shows Act on top, fully (0 .. 1): what finishes the part as a whole.
	double Share(EAct Act) const;
	// The amount point I shows of Act on top now (what a new pass adds to).
	uint8_t OnTop(EAct Act, size_t I) const;

	// The wire: chunk C's points, three bytes each (bare, primer, paint).
	int Chunks() const { return int((Points.size() + ChunkPoints - 1) / ChunkPoints); }
	std::vector<uint8_t> ChunkBytes(int C) const;
	void SetChunk(int C, const uint8_t* Data, size_t N);
};

// The map laid into cubes for the material.
struct WorkAtlas
{
	static constexpr int MaxDim = 64;
	V3 Origin;
	int Dims[3] = {1, 1, 1};
	double Vx = 3.0;
	int Grid = 1, W = 1, H = 1;
	std::vector<uint8_t> Bytes;   // BGRA: r bare, g primer, b paint, a 255 where the surface is
	void Build(const WorkMap& M);
	// The cube's bytes for a point (tests).
	const uint8_t* At(const V3& P) const;
};
} // namespace DeadIronWorkshop
