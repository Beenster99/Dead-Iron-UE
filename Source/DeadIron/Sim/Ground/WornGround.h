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
};
} // namespace DeadIronSim
