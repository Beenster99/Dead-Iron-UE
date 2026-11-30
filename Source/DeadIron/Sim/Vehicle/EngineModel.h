// The engine, the clutch and what she runs on (Engine.cpp): Dead Iron's engine.ts, systems.ts and
// turbo.ts. Used by TruckSim::Step; exposed for the gauges, the sound and the tests.
#pragma once

#include "Truck.h"

namespace DeadIronSim
{
struct EngineTorques
{
	double Drive = 0; // steady torque on the crank this step: combustion and the starter (N m)
	double Drag = 0;  // what it takes to turn her: friction, compression when not firing (N m)
};

// The starter motor in her `starter` slot.
struct StarterPart
{
	double Weak = 0;
	bool Seized = false, Loose = false;
};
struct StarterOut
{
	double Torque = 0, Volts = 0, Current = 0;
};

// Volts at the batteries' terminals with nothing drawn.
double RestVolts(const VehicleSpec& T, const SystemsState& S);
// The starter `St` on these batteries turning at `Rpm` (a series motor on a real supply).
StarterOut StarterOn(const VehicleSpec& T, const SimWorld& W, const SystemsState& S, double Rpm, const StarterPart& St);
// Her starter motor; false if there is none in its slot.
bool StarterOf(const VehicleSpec& T, const TruckState& t, StarterPart& Out);
bool FuelArrives(const VehicleSpec& T, const SystemsState& S);
double WaterInFuel(const VehicleSpec& T, const TruckState& t);
double AirInLine(const VehicleSpec& T, const SystemsState& S);
// The share of her power she still has at this temperature (1 until she is far too hot).
double HeatDerate(const VehicleSpec& T, const SystemsState& S);
// Full-fuel torque at the flywheel at these revs (N m).
double FullTorqueOf(const VehicleSpec& T, double Rpm);
// Her own torque curve as she comes (Dead Iron's), before her power (an upgrade's tune) scales it.
double CurveTorque(const VehicleSpec& T, double Rpm);
// The revs the governor is asked to hold.
double GovernedRpm(const VehicleSpec& T, const TruckState& t);

// One step of everything but the crank (systems.ts stepSystems). StarterVolts may be null.
void StepSystems(const VehicleSpec& T, const SimWorld& W, TruckState& t, double Dt, double ShaftPower, double StarterCurrent, const double* StarterVolts);
// One step of the engine's own doings (engine.ts stepEngine): starter, catching, misfires, the governor, stalling, overheating.
EngineTorques StepEngine(const VehicleSpec& T, const SimWorld& W, TruckState& t, double Dt, double ExtraDrag);
// The automatic clutch: how much torque it can carry this step (N m). SlipRpm: engine against gearbox.
double StepClutch(const VehicleSpec& T, TruckState& t, double SlipRpm, double Dt);
} // namespace DeadIronSim
