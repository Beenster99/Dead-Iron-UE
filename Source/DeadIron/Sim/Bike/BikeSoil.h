// [Dead Iron, motorbikes M1] A motorbike tyre in soft ground (Docs/Bikes.md "Off-road"): the trucks' own wheel in
// the mud (Sim/Ground/MudContact.h: softness, worked ground, the ruts and their walls, sinking and digging in, the
// mud's drag and churn, the rut it leaves) worked for one narrow tyre, with the knobbly's own bite on each ground
// type (Data/Bikes/dirt.json). BikeSim asks it for each wheel on the ground every step (BikeSim::Soil). Plain C++17.
#pragma once

#include "Bike/BikeSim.h"
#include "Ground/MudContact.h"
#include "Vehicle/Ground.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/VehicleSpec.h"

#include <vector>

namespace TorqueSim
{
// A knobbly tyre on one ground type (Docs/GroundTypes.md's ids).
struct DirtFeel
{
	double Bite = 1.0;       // times the tyre's grip
	double SoftLoss = 0.55;  // the share of soft ground's grip loss it still suffers (a truck's plain tread: 1)
	double Peak = 1.0;       // times the slip at which grip peaks
};

struct DirtTable
{
	// For a motorbike tyre against a truck's (dirt.json "tyre"): the mud's drag on it and the work of turning it in
	// mud, and its bearing (the load at which it settles fully, times its standing load: a knobbly's lugs and a light
	// machine ride higher in soft ground than the truck numbers would put them).
	double Drag = 1.0, Churn = 1.0, Bearing = 1.0;
	// The deepest a bike's wheel digs itself in (m; dirt.json "tyre" maxSink): the trucks' mud would take it to its hub
	// in deep bog, but a bike's belly (its frame, on the landscape's own collision) is only about 0.3 m up, so it
	// beached with its back wheel spinning in the air (Si-Beast, 19 Dec 2026). <= 0: the trucks' own limits.
	double MaxSink = 0.12;
	DirtFeel Default;
	std::vector<DirtFeel> Types;
	const DirtFeel& For(int Type) const { return Type >= 0 && size_t(Type) < Types.size() ? Types[size_t(Type)] : Default; }
	// From Data/Bikes/dirt.json ("default", "types": {"<id>": {...}}).
	static DirtTable FromJson(const DeadIronSim::Json& J);
};

class BikeSoil
{
public:
	// One tyre this step. Dig may be null (no ruts). Keeps each wheel's sinkage between steps.
	void Step(const DeadIronSim::SimWorld& W, const DeadIronSim::ITerrain& T, DeadIronSim::IDig* Dig, const DirtTable& Dirt,
		const SoilIn& In, SoilOut& Out);
	void Reset() { Mud[0] = Mud[1] = DeadIronSim::MudContact::FState(); }
	const DeadIronSim::MudContact::FState& State(int Wheel) const { return Mud[Wheel & 1]; }

private:
	DeadIronSim::MudContact::FState Mud[2];
	// The world's tuning without deep bog's extra sink (made again when the world or the limit changes).
	DeadIronSim::SimWorld Own;
	const DeadIronSim::SimWorld* OwnFrom = nullptr;
	double OwnMax = -1.0;
};
} // namespace TorqueSim
