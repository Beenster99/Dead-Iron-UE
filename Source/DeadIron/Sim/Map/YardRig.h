// THE YARD RIG (map baker, Docs/MapBaker.md): the player starts, the truck bay and the title's camera are
// placed once, in /Game/Maps/Baked, round the estate's yard. A baked map's yard is wherever the baker put
// it (its features.json sites.yard and start), so at load the rig is carried from the estate's yard to the
// map's: the same offsets from the yard's middle, turned with the way out, raised or lowered with the yard.
//
// A yard's frame: its middle (sim x, z), its levelled height y, and the start's yaw (sim yaw about +y,
// 0 faces -z), all from features.json. Unreal: X = sim x * 100, Y = sim z * 100, Z = height * 100.
// Plain C++17.
#pragma once

#include <string>

namespace DeadIronSim
{
struct FYardFrame
{
	double X = 0, Z = 0, Y = 0;	  // the yard's middle and height, metres (sim)
	double Yaw = 0;				  // the start's sim yaw, radians

	// From a pack's features.json (sites.yard, start). False, with Error, if it has neither.
	bool Read(const std::string& FeaturesPath, std::string* Error = nullptr);
	// The way out as an Unreal yaw, degrees.
	double OutYawDeg() const;
};

struct FRigPlace
{
	double X = 0, Y = 0, Z = 0;	  // Unreal centimetres
	double YawDeg = 0;			  // Unreal yaw
};

// Where a rig piece placed at P round the yard From goes round the yard To.
FRigPlace CarryRig(const FYardFrame& From, const FYardFrame& To, const FRigPlace& P);
} // namespace DeadIronSim
