// Lamp upgrades' light on the ground, plain C++17 with no Unreal types (Docs/VehicleUpgrades.md, plan
// stage V4): spot lamps, flood lamps, a roof lamp bar and work lamps, each a set of beams on the part
// (Upgrade::Beams). Vehicle/DITruckLamps shines them as spot lights from the upgrade's part on her lamps
// switch or her work lamps switch; this works out what they light, the same way the engine's spot
// lights fall off, so SimTest can show each set's reach and width against her own headlamps.
//
// Her design frame: metres, x right, y up from the ground, -z forward, origin midway between her axles.
#pragma once

#include <vector>

#include "Vehicle/VecMath.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
// Her own headlamps as Vehicle/DITruckLamps shines them (Dead Iron's angle 27, dipped 5 degrees).
constexpr double HeadLumens = 1400, HeadReach = 60, HeadInner = 12, HeadOuter = 27, HeadDip = 5;
// What counts as lit ground (lux): enough to see a rut or a stone by.
constexpr double LitLux = 1.0;

// A beam where it is on her: its lamp (design frame), the way it shines (unit), and its light.
struct PlacedBeam
{
	V3 At, Dir;
	double Lumens = 0, Reach = 0, Inner = 0, Outer = 0;
};

// The way a beam at Yaw degrees round from her nose towards her right, Dip degrees down, points.
V3 BeamDir(double Yaw, double Dip);
// An upgrade's beam on her, its part's pivot at PivotGltf (vehicle.json's frame).
PlacedBeam Place(const Beam& B, const V3& PivotGltf);
// Her own headlamp beam from a lamp at At (design frame).
PlacedBeam Headlamp(const V3& At);

// Light (lux) on flat ground at (X, Z) (design frame) from these beams together: each beam's lumens
// spread over its outer cone, full inside the inner, easing to nothing at the outer, falling off with
// the square of the distance and cut to nothing at its reach (as the engine's spot lights are).
double GroundLux(const std::vector<PlacedBeam>& Beams, double X, double Z);
// How far ahead of her nose line (Z0, m) the ground straight ahead of X is lit (m; 0 none), and
// behind her tail line likewise.
double ReachAhead(const std::vector<PlacedBeam>& Beams, double X, double Z0);
double ReachBehind(const std::vector<PlacedBeam>& Beams, double X, double Z0);
// How wide (m, side to side) the lit ground is across her at Z (design frame).
double WidthAt(const std::vector<PlacedBeam>& Beams, double Z);
} // namespace DeadIronVehicleUpgrades
