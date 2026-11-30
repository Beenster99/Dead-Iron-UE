// A tracked vehicle's running gear as drawn (Dead Iron view/truck/tracks.ts TrackGear): her road wheels
// riding their springs and turning, and each track's plates going round its loop at the track's speed,
// the lower run following the road wheels up and down. Plain C++17, no Unreal types: ADITruck draws it
// (instanced meshes, Vehicle/DITruck.cpp) and SimTest/Vehicle (track_run_test) checks it.
//
// The loop is laid from the plates where her model places them at rest (vehicle.json, the `trackPlate`
// part's `instances`: one copy per plate, in order round each track, glTF frame). Everything here is in
// her DESIGN frame (x right, y up from the ground, -z forward), as the truck sim's.
#pragma once

#include <vector>

#include "VecMath.h"

namespace DeadIronSim
{
class TrackRun
{
public:
	// One track's plates at rest, in order round the loop (design frame), each one's pitch as her model
	// lays it (rad about her x; PlatePitchFromGltf), and the road wheels' rest centres on that side (design
	// frame, any order). False if there are too few plates to make a loop.
	bool Build(const std::vector<V3>& Plates, const std::vector<double>& RestPitch, const std::vector<V3>& WheelRest);

	int Plates() const { return int(Rest.size()); }
	double Length() const { return Loop; }

	// Where plate k is drawn and its pitch (rad about her x axis, design frame, + nose up as a rotation
	// about +x), after the track has run `Travel` m (forward driving is positive: the lower run goes
	// back under her) and with each road wheel risen `Rise[w]` m from rest (in WheelRest's order).
	void Pose(int k, double Travel, const std::vector<double>& Rise, V3& At, double& Pitch) const;

	// How much of a rise at the road wheels a point of the loop at rest height `Y` (m) takes: the whole
	// of it on the lower run, none on the top run, between round the sprocket and idler.
	static double LowerShare(double Y, double WheelY);

private:
	std::vector<V3> Rest;      // the loop's points (the plates at rest)
	std::vector<double> S;     // arc length to each point
	std::vector<double> Angle; // each plate's pitch at rest less its tangent's (the plate's own set on the link)
	std::vector<V3> Wheels;    // road wheel centres at rest, sorted along z
	std::vector<int> WheelOrder;
	double Loop = 0;
	double WheelY = 0.4;

	// The loop's point and tangent angle at arc length s (wrapped).
	void At(double s, V3& P, double& Tangent) const;
	double RiseAt(double Z, const std::vector<double>& Rise) const;
};

// The pitch (rad about x) of a plate from its rest matrix's y axis column (glTF column-major 4x4: the
// matrix's elements 4, 5, 6 are its y axis), as seen in the design frame.
double PlatePitchFromGltf(const double* M16);
} // namespace DeadIronSim
