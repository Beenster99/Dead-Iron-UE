// WORN GROUND: the ruts a map's ways had worn into them before the game began. Plain C++17.
//
// Every track and road on a map has carried traffic for years: several lines of wheels (a Land Rover's,
// a lorry's, a tractor's) have pressed their own troughs into it, water has scoured them on the slopes,
// potholes have opened where the soil is soft. The map knows where its ways are (Sim/Map/WornWays.h);
// the dig map (DigMap.h) reads this to start every way's ground already worn, so the wheels, the
// trucks' collision, the drawing and the puddles all see it exactly as they see the ruts made in play.
//
// It is a fixed function of the place and of the wear level (how wet the ground is: at 0 the troughs
// and the ridges between them stand as worn; wetter, the ridges slump and the troughs silt up, so the
// ride is less bumpy and more of a slither). The level changes only by the host's op (FDigOp::Wear), so
// every machine's copy reads alike.
#pragma once

namespace DeadIronSim
{
class IWornGround
{
public:
	virtual ~IWornGround() = default;
	/** How many wear levels there are (0 .. Levels - 1). */
	static constexpr int Levels = 5;
	/** The worn ground at (x, z), m above the survey (negative in a trough or a pothole, positive on a ridge), at wear level `Wet`. */
	virtual double Change(double X, double Z, int Wet) const = 0;
	/** Whether any worn way lies on the rectangle x0..x1, z0..z1 (m). Cheap: lets readers skip ground no way crosses. */
	virtual bool AnyIn(double X0, double Z0, double X1, double Z1) const = 0;
	/**
	 * One tyre's print in the ground (the ways' old traffic): the way it rolled (unit x, z), where its middle line
	 * runs (m from the asked point, along the heading's left, (-Hz, Hx)), half its width (m), its tread pattern
	 * (TreadPatterns), how deep its lugs pressed (0..TreadDepths - 1) and its place in the pile (higher was
	 * laid later: drawn over the lower).
	 */
	struct FTreadPrint
	{
		double Hx = 1, Hz = 0, Off = 0, Half = 0.1, Rank = 0;
		int Pattern = 0, Deep = 0;
	};
	/**
	 * The prints whose tyre covers any of the ground within Reach m of (x, z), at most Max of them, those over
	 * the point itself first, then by Rank; returned top (highest Rank) first. 0 where no tyre ran.
	 */
	virtual int PrintsAt(double X, double Z, double Reach, FTreadPrint* Out, int Max) const { (void)X, (void)Z, (void)Reach, (void)Out, (void)Max; return 0; }
	/**
	 * Tread patterns the ground's material draws (Tools/ue_build_ground.py, RUT_COMMON): 0 blocks (a general truck
	 * tyre: the live tyres' own), 1 tractor chevrons, 2 straight bars, 3 road ribs, 4 a car's fine blocks, 5 a
	 * military cross-country tyre's diagonal bars.
	 */
	static constexpr int TreadPatterns = 6;
	/** How deep lugs press: 0 a car's, 1 a van's (and a live tyre's), 2 a lorry's, 3 a tractor's. */
	static constexpr int TreadDepths = 4;
};
} // namespace DeadIronSim
