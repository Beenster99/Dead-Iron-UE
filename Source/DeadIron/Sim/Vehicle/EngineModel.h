// The engine, the clutch and what she runs on (Engine.cpp): Dead Iron's engine.ts, systems.ts and
// turbo.ts. Used by TruckSim::Step; exposed for the gauges, the sound and the tests.
#pragma once

#include <string>

#include "EngineParts.h"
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
// Her leaks (Docs/Leaks.md), shares of full a second: her oil leaks (the six of Sim/Vehicle/OilLeaks.h,
// Docs/OilLeaks.md, and Dead Iron's single engine `leak` on a kind whose engine is whole); the radiator's (its fault `leak`), a weep cold, running once her
// water is hot and under pressure. StepSystems takes these off her levels; Sim/Leak draws them as drips.
double OilLeakShare(const VehicleSpec& T, const TruckState& t);
double CoolantLeakShare(const VehicleSpec& T, const TruckState& t);
// Full-fuel torque at the flywheel at these revs (N m).
double FullTorqueOf(const VehicleSpec& T, double Rpm);
// Her own torque curve as she comes (Dead Iron's), before her power (an upgrade's tune) scales it.
double CurveTorque(const VehicleSpec& T, double Rpm);
// The revs the governor is asked to hold.
double GovernedRpm(const VehicleSpec& T, const TruckState& t);

// ---- a petrol engine's ignition (Dead Iron sim/ignition.ts; Docs/SparkPlugs.md) ----
// batteries --(ignition: the master switch)--> coil --> distributor (points, cap) --> lead --> PLUG.
// Dead Iron UE: each cylinder's plug is a part of its own, `plug0`, `plug1`... (Workshop: it screws out
// with the torque wrench and is carried and sold like any part); a fouled one carries its fault with it.
bool IsPetrol(const VehicleSpec& T);
// The place of cylinder Cyl's spark plug ("plug0"...).
std::string PlugPlace(int Cyl);
// How strong a spark reaches each plug lead, 0..1, at these volts (none with the ignition off).
double SparkAtLead(const VehicleSpec& T, const TruckState& t, double Volts);
// Whether cylinder Cyl's plug sparks when its spark arrives: in her, screwed down, not fouled.
bool PlugFires(const VehicleSpec& T, const TruckState& t, int Cyl);
// The share of her firings that could fire now (0: none, she cannot catch).
double SparkShare(const VehicleSpec& T, const TruckState& t, double Volts);
// Whether any plug is out of her or screwed out (her cylinders open: water blows out, W2).
bool PlugsOpen(const VehicleSpec& T, const TruckState& t);
// How much of the spark her distributor cap tracks to earth (Dead Iron's cracked cap; D3's distCap part).
double CapTracks(const TruckState& t);
// Cold with the choke in: too thin to catch. Warm with it still out: too rich.
bool ChokeWanted(const VehicleSpec& T, const TruckState& t);
bool TooRich(const VehicleSpec& T, const TruckState& t);

// ---- a diesel's glow plugs (Dead Iron UE; Docs/SparkPlugs.md) ----
std::string GlowPlace(int Cyl);
// Whether cylinder Cyl's glow plug is in her and screwed down (out, the cylinder is open: it can't fire).
bool GlowSealed(const VehicleSpec& T, const TruckState& t, int Cyl);
// Whether cylinder Cyl's glow plug heats (in her, not burnt out). True for a kind without glow plugs.
bool GlowWorks(const VehicleSpec& T, const TruckState& t, int Cyl);
// The share of her glow plugs that don't heat (0 all good, 1 none).
double GlowDead(const VehicleSpec& T, const TruckState& t);
bool GlowOpen(const VehicleSpec& T, const TruckState& t);

// One step of everything but the crank (systems.ts stepSystems). StarterVolts may be null.
void StepSystems(const VehicleSpec& T, const SimWorld& W, TruckState& t, double Dt, double ShaftPower, double StarterCurrent, const double* StarterVolts);
// One step of the engine's own doings (engine.ts stepEngine): starter, catching, misfires, the governor, stalling, overheating.
EngineTorques StepEngine(const VehicleSpec& T, const SimWorld& W, TruckState& t, double Dt, double ExtraDrag);
// The clutch (the automatic one, or the player's pedal, Shift.inl): how much torque it can carry this step (N m).
// SlipRpm: engine against gearbox.
double StepClutch(const VehicleSpec& T, TruckState& t, double SlipRpm, double Dt);

// ---- gear changes and the player's clutch (engine plan E4/E6, Shift.inl, Docs/Clutch.md) ----
// One step of her gear change: the gearbox (Shift.InMesh) follows her lever (Gear) the way her driving mode makes it.
void StepShift(const VehicleSpec& T, TruckState& t, double Dt);
// The throttle the engine sees while an automatic change lifts her foot.
double ShiftThrottle(const TruckState& t, double Throttle);
// The speed her gearbox's input would turn at in Gear, from her driven wheels (rpm, signed).
double GearInputRpm(const VehicleSpec& T, const TruckState& t, int Gear);
// (E6) With the player's clutch in and a gear in mesh, her revs dragged too low to keep firing: she stalls.
bool LuggedDead(const VehicleSpec& T, const TruckState& t, double Rpm);
// The player's clutch pedal (0 up .. 1 down) as how far in the plate is (1 in .. 0 out).
double PedalEngage(double Pedal);

// ---- starting by feel (engine plan E5, Starting.inl, Docs/Starting.md) ----
enum class EMixture
{
	Lean,
	Right,
	Flooded
};
// The neat fuel a petrol engine needs standing in her to catch now (Systems.Wet's scale: 1 is a warm engine's).
double MixtureNeed(const VehicleSpec& T, const TruckState& t);
// Too thin, right or flooded (always Right for a diesel, or a kind with pumping off).
EMixture MixtureOf(const VehicleSpec& T, const TruckState& t);
// One step of the fuel standing in her: pumps of the pedal, cranking drawing and burning it off, standing.
void StepMixture(const VehicleSpec& T, TruckState& t, double Dt);
// A diesel cranked cold with her pedal partly down: the share of the turning speed she then needs (1 none).
double ColdThrottleFire(const VehicleSpec& T, const TruckState& t);
// ... and too much pedal cold: how rough she runs (0 none).
double ColdThrottleRough(const VehicleSpec& T, const TruckState& t);
} // namespace DeadIronSim
