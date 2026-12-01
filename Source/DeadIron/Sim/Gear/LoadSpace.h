// Putting things in a truck and on her roof, plain C++ (Docs/Gear.md "In a truck and on her roof"; the
// person, 2026-12-01: "this light need to be able to be picked up, so that I can put it in the back of the
// scout, same for all other portable objects. When you pick them up we should get an orange square in the
// boot of the scout and kintail. We also need a method to put things on the roof").
//
// A load space is a flat rectangle on a truck, in her own actor frame (cm: X across her, Y along her, Z up):
// her load floor (the bed, the deck, the floor behind a car's seats: Data/Sim/Vehicles/<kind>.json
// loadFloor) or her roof (its `roofLoad`, measured off her roof's model, or her roof rack's when one is
// fitted). Carrying anything, look at one and the orange square goes on it, the thing's footprint turned
// square to her and brought in from her edges; put down there, it rides with her, held where it was put.
//
// The Unreal side is Source/DeadIron/Gear/DILoadSpace (and FDICarryPlace for the square); SimTest/Gear
// tests this.
#pragma once

namespace DeadIronGear
{
// A space on her: X0..X1 across, Y0..Y1 along, its top at Z (cm, her actor's frame).
struct LoadRect
{
	double X0 = 0, X1 = 0, Y0 = 0, Y1 = 0, Z = 0;
};

// Where a look puts a thing on a space.
struct LoadAim
{
	bool Hit = false;    // the look crosses the space (within its slack), ahead and in reach
	bool Fits = false;   // the thing's footprint fits on it
	double X = 0, Y = 0; // the footprint's middle on it (her frame, cm), brought in so it lies on it
	double Along = 0;    // how far along the look (cm)
};

// The look from Eye along Dir (both in her frame; Dir need not be unit) onto a space: where it crosses the
// space's plane, no further than MaxAlong and within Slack of the space's edges. A footprint HX across her
// and HY along her (half sizes, cm) is brought in from her edges; Fits is false if it is bigger than the space.
LoadAim AimOnRect(const LoadRect& R, const double Eye[3], const double Dir[3], double HX, double HY, double MaxAlong, double Slack);
// How far a look may reach to a space (cm), and the slack round a load floor's edges and a roof's (a roof
// is looked up at from beside her, so its near edge is hard to hit exactly).
constexpr double LookReach = 320.0;
constexpr double FloorSlack = 12.0;
constexpr double RoofSlack = 40.0;

// A thing's yaw on her (degrees, from her own): turned to the nearest quarter, so it lies square to her.
double SquareToHer(double RelYaw);
// The half sizes across and along her (cm) of a footprint of half sizes Ex, Ey turned RelYaw (degrees) on her.
void HalvesOnHer(double Ex, double Ey, double RelYaw, double& HX, double& HY);

// How far a point on the ground (her frame, X across, Y along) is from a space's outline (0 inside it).
double DistToRect(const LoadRect& R, double X, double Y);

// Reaching a load floor: from within FloorReach of its outline (cm, across the ground from your middle).
constexpr double FloorReach = 170.0;
bool CanReachFloor(double Dist);
// Reaching her roof: its top no more than RoofArm above your feet (stood on her bonnet, her rear step or a
// wheel), or a ladder stood within LadderNear of you and LadderToHer of her roof's outline.
constexpr double RoofArm = 150.0;
constexpr double LadderNear = 200.0;
constexpr double LadderToHer = 160.0;
bool CanReachRoof(double RoofAboveFeet, bool bLadder);

// Host: whether a thing's foot (her frame) is on a space: within Slack of it across and along, and no more
// than Up above or below its top.
bool OnRect(const LoadRect& R, double X, double Y, double Z, double Slack, double Up);
} // namespace DeadIronGear
