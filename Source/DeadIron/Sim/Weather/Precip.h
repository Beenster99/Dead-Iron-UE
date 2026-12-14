// Falling rain and snow round the camera, the parts that need no Unreal (Docs/Weather.md "Rain and snow"):
// plain C++17, so SimTest checks them (SimTest/Weather/precip_test).
//
//  - FCoverGrid: the cover picture. A square of cells round the camera, fixed to the world (a cell keeps
//    its slot as the camera moves, so only the cells coming into view need looking at), each holding the
//    height where falling rain or snow stops there: a roof, a truck's cab, a bridge, else the ground. The
//    rain's material reads it as a texture and draws no drop below that height, so rain stops at the
//    roof's edge, stays out of the shed, the cabs and from under the trucks, and splashes land on what
//    it falls on (the bonnet, the shed roof).
//  - PrecipLook: how rain or snow of this strength looks (how many drops, how fast, how long, how faint,
//    the near and far layers, the mist), drizzle, steady rain and a downpour clearly different.
//  - Gusts: the same on every machine (from the server's clock), driving curtains of rain across the yard.
#pragma once

#include <cstdint>
#include <vector>

namespace DeadIronSim
{
// --- The cover picture ------------------------------------------------------------------------------------

class FCoverGrid
{
public:
	// N cells across, each Cell cm (Unreal units). 128 x 50 cm: 64 m across, the near rain's 26 m box well inside.
	explicit FCoverGrid(int N = 128, double Cell = 50.0);

	int Cells() const { return N; }
	double CellSize() const { return Cell; }
	// The world cell a point (Unreal X, Y, cm) is in, and the slot (texel) it is kept in.
	static int CellOf(double V, double Cell);
	int SlotOf(int C) const { return ((C % N) + N) % N; }

	// The camera is in this cell now: slots outside the window round it let go of their cells (open
	// until looked at again), so the texture never shows a far cell's cover in a near cell's slot.
	void Centre(int Cx, int Cy);
	int CentreX() const { return Cx0; }
	int CentreY() const { return Cy0; }
	// Whether a world cell is in the window round the camera.
	bool InWindow(int Cx, int Cy) const;

	// What stops rain in this world cell: its height (cm), once it has been looked at, and whether it is
	// standing or running water's surface (the burns, the fords, the sea: drawn with no collision, so the
	// trace finds their bed and the caller lifts it to the water's surface), where a drop rings.
	void Set(int Cx, int Cy, float Z, bool bWater = false);
	bool Known(int Cx, int Cy) const;
	// The stop height at a point, or Open (never known: as if nothing were there).
	float StopZ(double X, double Y) const;
	static constexpr float Open = -1.0e7f;

	// Up to Budget world cells to look at next: first those in the window not yet known, nearest the
	// camera first; then, round and round, the near ones (within Near cells) again, for what moves (a
	// truck driving under the rain), then the rest of the window slowly.
	void Next(int Budget, int Near, std::vector<std::pair<int, int>>& Out);

	// The texture's floats, slot by slot, row by row (y outer): the stop height, or Open.
	const std::vector<float>& Texels() const { return Z; }
	// Each slot's water: 1 where its stop is water's surface, else 0 (and 0 until looked at).
	const std::vector<uint8_t>& WaterTexels() const { return Wat; }
	bool WaterAt(double X, double Y) const;
	// Changed since the last Taken() (so the texture is sent again only then).
	bool Dirty() const { return bDirty; }
	void Taken() { bDirty = false; }

	// The edges where water runs off a roof: cells whose stop height is at least Drop cm above a neighbour's
	// (the roof's edge over the ground; a truck's sill over the road). Each is (cell x, cell y, the
	// neighbour's direction 0 +x, 1 -x, 2 +y, 3 -y, the fall in cm). Only known cells in the window.
	struct FEdge
	{
		int Cx = 0, Cy = 0, Dir = 0;
		float Fall = 0.0f, Top = 0.0f;
	};
	void Edges(float Drop, int Near, std::vector<FEdge>& Out) const;

private:
	int N = 128;
	double Cell = 50.0;
	int Cx0 = 0, Cy0 = 0;
	bool bCentred = false;
	std::vector<float> Z;          // per slot
	std::vector<int32_t> HeldX, HeldY;   // the world cell each slot holds
	std::vector<uint8_t> Have;     // 1 when the slot's cell has been looked at
	std::vector<uint8_t> Wat;      // 1 when its stop is water's surface
	bool bDirty = true;
	int NearCursor = 0, FarCursor = 0;
	int Slot(int Cx, int Cy) const { return SlotOf(Cy) * N + SlotOf(Cx); }
};

// --- How it looks -------------------------------------------------------------------------------------------

struct FPrecipLook
{
	// The share of each layer's drops drawn (0..1): the near streaks (a 26 m box round the camera) and the
	// far sheets (out to 60 m, soft and faint, so heavy rain fades into the distance).
	double Near = 0.0, Far = 0.0;
	double Fall = 900.0;      // cm/s: rain 5 to 9 m/s by drop size, snow about 1
	double Alpha = 0.4;       // a near drop's opacity at its middle
	double FarAlpha = 0.1;
	double Stretch = 0.0167;  // seconds of movement a streak is drawn over (motion blur): 0 for a flake
	double Width = 0.15;      // cm: a middling drop's (a flake's) own width, plus WidthPerCm of distance (M_DIRainField only)
	double WidthPerCm = 0.0006;
	double Swirl = 0.0;       // cm a flake wanders either side as it falls
	double Splash = 0.0;      // splashes a second round the camera
	double Mist = 0.0;        // 0..1 the ground-hugging mist and spray in heavy rain
	double Snow = 0.0;        // 0 rain .. 1 snow (sleet between)
};
// Rain in mm an hour, snow in cm an hour (as the sky's weather has them), the air (C).
FPrecipLook PrecipLook(double RainMmH, double SnowCmH, double Air);
// The share of what falls that is snow, by the air's temperature (C): all snow at or under 0.5,
// sleet to 2.5, rain over.
double SnowShare(double Air);

// --- Gusts --------------------------------------------------------------------------------------------------

// The wind now, 0..1 between its mean and its gusts, from the server's seconds (the same on every
// machine): a few gusts a minute, sharper in a gale.
double GustAt(double Seconds, double Wind, double Gust);
} // namespace DeadIronSim
