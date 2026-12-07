// THE DIG MAP: the ground remembers where wheels have pressed it down.
// Plain C++17, no Unreal headers. Ported from Dead Iron's src/sim/dig.ts (commit 64766a9).
//
// How far the ground has been pressed below the survey's surface, in steps of `Unit` m, on a fine
// square grid (`Cell` m). It is kept only where wheels have been, in square tiles made the first time
// a wheel enters one (64 x 64 points, 8 m square); everywhere else the depth is 0.
//
// Beside the depth each point has a second number: how far mud has been PUSHED UP there (the berm
// either side of a rut: what the wheel pressed out has to go somewhere). A tile is its 4096 depths
// and then its 4096 berm heights, 8 KB.
//
// So that a long day's driving cannot fill the memory, there are at most `MaxTiles` tiles: past that,
// the tile no wheel has touched for longest goes back to surveyed ground (old ruts weather away).
//
// What it is for: a wheel presses its sinkage into the map as it goes (`Press`) and reads the map
// ahead of itself (`DepthAt`), so ruts stay where they were made, the next wheel runs in them, their
// walls hold the wheels, and the ridge between them stays at its old height for the axles to catch on.
// The chassis, feet and the drawing read `HeightAt` (the berm counted too).
//
// Frame and units: Dead Iron's sim frame, metres; x and z across the ground, y up. Grid point (i, j)
// is at ((i + 0.5) * Cell, (j + 0.5) * Cell). The Unreal side converts (Docs/Ground.md).
//
// MULTIPLAYER: the map is not in the world's snapshot (megabytes, 60 times a second). The host owns it;
// every change it makes goes, in order, into `Outbox` as a small op (a press in whole centimetres and
// steps, a spadeful, or a tile forgotten), and a client replays the ops with `ApplyOp`, so its copy
// comes out point for point alike. A player who joins gets the whole map once (DigWire.h).
//
// Threading: not thread safe, not even for reads (a one-tile lookup cache is kept). Use it from the
// game thread only; the drawing copies what it needs out with `SampleChange`.
#pragma once

#include "Ground/DigConfig.h"
#include "Vehicle/Ground.h"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace DeadIronSim
{
/** Points along a tile's side. Fixed: the wire format and the drawing's pages depend on it. */
constexpr int DigTileSide = 64;
constexpr int DigTilePoints = DigTileSide * DigTileSide;

/** One change to the map, as the host sends it. */
struct FDigOp
{
	enum class EKind : uint8_t
	{
		Press = 0, // a tyre pressed to `Code` steps at (Xc, Zc) cm
		Dig = 1,   // a spadeful out at (Xc, Zc); `Code` its depth in steps
		Fill = 2,  // a spadeful in at (Xc, Zc); `Code` its depth in steps
		Forget = 3, // tile `Key` went back to surveyed ground
		Level = 4,  // a dozer blade's pass at (Xc, Zc): ruts filled and berms cut to the surveyed ground within `Code` cm
		Work = 5,   // worked ground: the work cell holding (Xc, Zc) cm is now `Code` (0..255) churned
		Settle = 6  // worked ground: every work cell settles by `Code` steps (dry weather)
	};
	EKind Kind = EKind::Press;
	int32_t Xc = 0;
	int32_t Zc = 0;
	uint16_t Code = 0;
	int64_t Key = 0;

	bool operator==(const FDigOp& O) const
	{
		return Kind == O.Kind && Xc == O.Xc && Zc == O.Zc && Code == O.Code && Key == O.Key;
	}
};

// What the truck sim reads and presses (Vehicle/Ground.h IDig).
class FDigMap : public IDig
{
public:
	explicit FDigMap(const FDigConfig& InConfig = FDigConfig());

	const FDigConfig& Config() const { return Cfg; }

	// ---- Reading -------------------------------------------------------------------------------

	/** How far the ground at (x, z) has been pressed down (m, >= 0), blended between the grid's points. What the wheels read. */
	double DepthAt(double X, double Z) const override;

	/** How far the surface at (x, z) stands above the survey (m; negative in a rut, positive on a berm), blended. Chassis, feet, drawing. */
	double HeightAt(double X, double Z) const override;

	/** The depth at grid point (i, j), in steps (0 where no wheel has been). */
	int DepthSteps(int I, int J) const;

	/** The berm at grid point (i, j), in steps. */
	int BermSteps(int I, int J) const;

	/** Whether any tile lies on the rectangle x0..x1, z0..z1 (m). Cheap: lets the drawing skip ground nobody has dug. */
	bool AnyIn(double X0, double Z0, double X1, double Z1) const;

	/**
	 * The change of height (berm less depth, in m) at grid points i0..i0+w-1, j0..j0+h-1, written row
	 * by row (j outer) into `Out` (w * h floats). Tile by tile, so it is cheap for a whole patch.
	 */
	void SampleChange(int I0, int J0, int W, int H, float* Out) const;

	/** The grid point index holding world coordinate `X` (m): floor(x / cell). */
	int GridOf(double X) const;

	// ---- Changing (host) -----------------------------------------------------------------------

	/**
	 * A tyre presses the ground at (x, z) down to `Depth` m: every point under its tread is lowered to
	 * that if it was higher (ground once pressed does not spring back), tapering off over one grid
	 * step at the tread's edge, with a berm pushed up beside it. Recorded in `Outbox` if anything changed.
	 */
	void Press(double X, double Z, double Depth) override;

	/** A shovel's stroke at (x, z): `bFill` false takes a spadeful out (berm first), true drops one in (hollow first). */
	void Spade(double X, double Z, bool bFill);

	/**
	 * A dozer blade's pass (Docs/VehicleUpgrades.md, V5): within `Radius` m of (x, z) the ruts are filled and
	 * the mud pushed up beside them cut, back to the surveyed ground. Only where wheels have been (no tile is
	 * made). Returns whether anything changed (recorded in `Outbox` if so).
	 */
	bool Level(double X, double Z, double Radius) override;

	// ---- Worked ground (Config().bWork; Docs/Ground.md) -----------------------------------------

	/** How churned the ground at (x, z) is, 0..1, blended between work cells. 0 everywhere while bWork is off. */
	double Worked(double X, double Z) const override;
	/** A wheel works the ground at (x, z) by `Amount` (host). Recorded in `Outbox` when its cell's level (0..255) changes. */
	void Work(double X, double Z, double Amount) override;
	/** Dry weather: every work cell settles by `Steps` (of 255). Recorded in `Outbox` if anything was worked. */
	void Settle(int Steps);
	/** A tile's work cells (WorkSide x WorkSide, 0..255), or null if there is no tile. */
	const uint8_t* WorkData(int64_t Key) const;
	/** Puts a tile's work cells in (a joining player's copy), making the tile if need be. */
	void LoadWork(int64_t Key, const uint8_t* Data);
	/** Work cells along a tile's side (8 m tile / WorkCell). */
	int WorkSide() const { return WorkN; }

	// ---- Replaying (client) --------------------------------------------------------------------

	/** Replays one op from the host's `Outbox`. Returns whether the map changed. */
	bool ApplyOp(const FDigOp& Op);

	// ---- Whole map -----------------------------------------------------------------------------

	/** The ground as surveyed again (a new game). Bumps `Epoch`. */
	void Clear();

	/** A tile goes back to surveyed ground. */
	void Forget(int64_t Key);

	/** Number of tiles kept (8 KB each). */
	int Size() const { return static_cast<int>(Tiles.size()); }

	/** Every tile's key, in no particular order. */
	std::vector<int64_t> Keys() const;

	/** A tile's 8192 bytes (4096 depths then 4096 berms), or null if there is none. */
	const uint8_t* TileData(int64_t Key) const;

	/** Puts a tile in whole (a joining player's copy). Replaces any tile with that key. */
	void LoadTile(int64_t Key, const uint8_t* Data8192);

	static int64_t KeyOf(int TileI, int TileJ);
	static void TileOfKey(int64_t Key, int& TileI, int& TileJ);

	// ---- What the others read ------------------------------------------------------------------

	/** Changes since the host last sent them, in order. The host's net code empties it. */
	std::vector<FDigOp> Outbox;
	/** Every op ever put in `Outbox` (never reset, not even by Clear): op n of the stream is number OpsIssued - Outbox.size() + n. */
	uint64_t OpsIssued = 0;
	/** Where the map has changed since the drawing last looked (x, z in m, two numbers each). The drawing empties it. */
	std::vector<double> Touched;
	/** Set when the map is wiped, replaced or a tile forgotten: the drawing must read its window again. */
	bool bWiped = false;
	/** Counts up each time the map is wiped (a new game), so a copy elsewhere knows to wipe too. */
	uint32_t Epoch = 0;

private:
	struct FTile
	{
		std::array<uint8_t, 2 * DigTilePoints> Data{}; // depths, then berms
		uint64_t LastPressed = 0;
		// Worked ground: the level every machine shares, and the host's own finer count behind it.
		std::vector<uint8_t> Work;
		std::vector<float> WorkHost;
	};

	FTile* Find(int TileI, int TileJ) const;
	FTile& Make(int TileI, int TileJ);
	int Change(int I, int J) const;
	bool ApplyPress(int32_t Xc, int32_t Zc, int Units);
	bool ApplySpade(int32_t Xc, int32_t Zc, int Units, bool bFill);
	bool ApplyLevel(int32_t Xc, int32_t Zc, int RadiusCm);
	bool ApplyWork(int32_t Xc, int32_t Zc, int Level);
	bool ApplySettle(int Steps);
	void TouchWork(int32_t Xc, int32_t Zc);
	int WorkLevel(int Wi, int Wj) const;
	FTile* WorkTile(int Wi, int Wj, int& K, bool bMake);
	void Weather();
	void Emit(const FDigOp& Op);

	FDigConfig Cfg;
	std::unordered_map<int64_t, std::unique_ptr<FTile>> Tiles;
	mutable int64_t LastKey = INT64_MIN;
	mutable FTile* LastTile = nullptr;
	uint64_t Presses = 0;
	int WorkN = 8;
};
} // namespace DeadIronSim
