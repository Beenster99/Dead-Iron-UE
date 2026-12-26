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
#include "Ground/WornGround.h"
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
		Settle = 6, // worked ground: every work cell settles by `Code` steps (dry weather)
		Plough = 7, // deep mud: a tyre pressed to `Code` steps at (Xc, Zc) cm, its mud pushed aside and ahead; `Key` packs heading, wetness, half width and half length (DigMap.cpp PackPlough)
		Slump = 8,  // deep mud: tile `Key` slumps; `Code` = steepest step kept (low byte, in steps) and passes (high byte)
		Wear = 9    // worn ways: the wear level (WornGround.h) is now `Code`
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
	// Optional W x H depth in steps, before adding the berm. Same values as DepthSteps.
	void SampleChange(int I0, int J0, int W, int H, float* Out, int* OutDepthSteps = nullptr) const;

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

	// ---- Deep mud (Config().bDeep; Docs/Ground.md "Deep mud") ---------------------------------

	/** Whether this map keeps deep mud: ploughed mud kept (berms and a bow wave), slumping, depth to MaxSteps. */
	bool Deep() const override { return Cfg.bDeep; }
	/**
	 * A tyre ploughs the ground at (x, z) down to `Depth` m along heading (Fx, Fz) (unit, ground plane): the
	 * points under its footprint (`HalfLen` along, `HalfWid` across, m) go down to the depth, and the mud they
	 * held, less what is pressed firm (most of it on dry ground, little in wet mud: `Wet` 0..1), is pushed up
	 * either side (berms) and in front (the bow wave), where the next push moves it on. Falls back to Press when
	 * bDeep is off. Recorded in `Outbox` if anything changed.
	 */
	void Plough(double X, double Z, double Depth, double Fx, double Fz, double HalfWid, double HalfLen, double Wet) override;
	/**
	 * The host lets mud that wheels have moved slump toward its angle of rest: steep in dry ground (rut walls
	 * stand), low in wet (berms sag, ruts fill a little). Up to `MaxTiles` unsettled tiles a call, round robin;
	 * the steepest step is from the ground's softness at each tile's middle. Each tile's slump is an op.
	 */
	void Slump(const ITerrain& Ground, int MaxTiles = 8);
	/** Tiles still settling (host). */
	int UnsettledCount() const { return static_cast<int>(Unsettled.size()); }

	// ---- What changed, for collision rebuilt from the map (the Unreal physics' dug-ground patches) ----

	/** Counts up at every change of height anywhere in the map. */
	uint64_t Revision() const { return Rev; }
	/** The revision of the last wipe, replaced map or forgotten tile: anything built before it must be rebuilt whole. */
	uint64_t WipeRevision() const { return WipeRev; }
	/**
	 * Calls `Fn(TileI, TileJ, X0, Z0, X1, Z1)` (tile index and its square in m) for each tile whose heights
	 * changed after revision `Since`. No allocation.
	 */
	template <typename F>
	void ForEachChangedTile(uint64_t Since, F&& Fn) const
	{
		const double Span = DigTileSide * Cfg.Cell;
		for (const auto& KV : Tiles)
		{
			if (KV.second->Rev <= Since) continue;
			int Ti = 0, Tj = 0;
			TileOfKey(KV.first, Ti, Tj);
			Fn(Ti, Tj, Ti * Span, Tj * Span, (Ti + 1) * Span, (Tj + 1) * Span);
		}
	}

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

	// ---- Worn ways (WornGround.h; Docs/Ground.md "Worn ways") ---------------------------------

	/**
	 * The ruts the map's ways were worn with before play (not owned: it must outlive its use here; null for
	 * none). Ground no wheel has touched reads as worn; a tile starts from it when first made, so every rule
	 * above (pressing, ploughing, levelling, slumping) works on the worn ground as on any other. Set it before
	 * play, the same on every machine.
	 */
	void SetWorn(const IWornGround* InWorn);
	const IWornGround* Worn() const { return WornPtr; }
	/** The wear level now (0 as worn .. IWornGround::Levels - 1 waterlogged). */
	int WornWet() const { return WornLevel; }
	/** Host: the ground's wetness says a new wear level. Untouched worn ground (in tiles too) takes it; recorded in `Outbox`. */
	void SetWornWet(int Level);
	/** The wear level for the ground's wetness (0..1): the same thresholds as the weather's words ("very wet" from 0.65). */
	static int WornLevelOf(double Wetness, int Now = -1);
	/** A copy's own level, as a joining player's snapshot says it (no op). */
	void LoadWornWet(int Level);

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

	/** A tile's 8192 steps (4096 depths then 4096 berms), or null if there is none. */
	const uint16_t* TileData(int64_t Key) const;

	/** Puts a tile in whole (a joining player's copy): 8192 steps. Replaces any tile with that key. */
	void LoadTile(int64_t Key, const uint16_t* Data);

	static int64_t KeyOf(int TileI, int TileJ);
	static void TileOfKey(int64_t Key, int& TileI, int& TileJ);
	/** Tile (ti, tj) and its edges into `Redraw`. */
	void AddRedraw(int Ti, int Tj);

	// ---- What the others read ------------------------------------------------------------------

	/** Changes since the host last sent them, in order. The host's net code empties it. */
	std::vector<FDigOp> Outbox;
	/** Every op ever put in `Outbox` (never reset, not even by Clear): op n of the stream is number OpsIssued - Outbox.size() + n. */
	uint64_t OpsIssued = 0;
	/** Where the map has changed since the drawing last looked (x, z in m, two numbers each). The drawing empties it. */
	std::vector<double> Touched;
	/**
	 * Where the map changed over whole tiles at once (x0, z0, x1, z1 in m, four numbers each): a tile forgotten, or
	 * the worn ways' wear level moved with the weather. The drawing redraws them a little each frame rather than
	 * all at once (FRutWindow). It empties it. (19 Dec: these used to set `bWiped`, and the whole 2048-square rut
	 * picture was redrawn in one frame: a 470 ms hitch in a storm on worked ground.)
	 */
	std::vector<double> Redraw;
	/** Set when the map is wiped or replaced: the drawing must read its window again at once. */
	bool bWiped = false;
	/** Counts up each time the map is wiped (a new game), so a copy elsewhere knows to wipe too. */
	uint32_t Epoch = 0;

private:
	struct FTile
	{
		std::array<uint16_t, 2 * DigTilePoints> Data{}; // depths, then berms (steps; at most Config().MaxSteps)
		uint64_t LastPressed = 0;
		uint64_t Rev = 0;        // Revision() when its heights last changed
		bool bUnsettled = false; // deep mud: in `Unsettled`, still to slump
		// Worked ground: the level every machine shares, and the host's own finer count behind it.
		std::vector<uint8_t> Work;
		std::vector<float> WorkHost;
	};

	FTile* Find(int TileI, int TileJ) const;
	/** The worn ground at grid point (i, j), in steps (0 with no worn ways), at wear level `Level`. */
	int WornSteps(int I, int J, int Level) const;
	/** A new tile starts as the worn ground. */
	void Seed(FTile& T, int TileI, int TileJ) const;
	bool ApplyWear(int Level);
	FTile& Make(int TileI, int TileJ);
	int Change(int I, int J) const;
	bool ApplyPress(int32_t Xc, int32_t Zc, int Units);
	bool ApplySpade(int32_t Xc, int32_t Zc, int Units, bool bFill);
	bool ApplyLevel(int32_t Xc, int32_t Zc, int RadiusCm);
	bool ApplyWork(int32_t Xc, int32_t Zc, int Level);
	bool ApplySettle(int Steps);
	bool ApplyPlough(int32_t Xc, int32_t Zc, int Units, int64_t Packed);
	bool ApplySlump(int64_t Key, int MaxStep, int Passes);
	/** Adds `Amount` steps of mud at grid point (i, j): fills its hollow first, then heaps it (to MaxSteps). */
	void AddMud(int I, int J, int Amount);
	/** Heights changed within `Radius` m of (Xc, Zc) cm: stamps the tiles there with a new revision and, deep, unsettles them. */
	void Changed(int32_t Xc, int32_t Zc, double Radius);
	void Unsettle(FTile& T, int64_t Key);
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
	uint64_t Rev = 0;
	uint64_t WipeRev = 0;
	// Deep mud: tiles still settling, in the order they were unsettled; the host slumps them round robin from SlumpNext.
	std::vector<int64_t> Unsettled;
	size_t SlumpNext = 0;
	const IWornGround* WornPtr = nullptr;
	int WornLevel = 0;
};
} // namespace DeadIronSim
