// THE FAULT-FINDING BOARD'S OBSERVERS: for every check on the charts (Data/Diagnosis/*.json), how the
// test is done on a truck and what answer it gives. Two users, so the board and its proof can't disagree:
//
// - The solver (SimTest/Diagnosis/solver_test) answers every question truthfully by doing the test on a
//   bench copy of a truck with one fault dealt, and must arrive at that fault.
// - The game's recorder (D2: tests fill themselves in): when a player really does a test (the multimeter
//   on her terminals, a look in the filter's bowl), the Unreal side calls the same small classifiers
//   below (VoltsAnswer, BowlAnswer...) on what the tool read and writes the answer onto the card.
//
// Nothing here is the board: an observer reads what a player could see, hear or measure at that test,
// never her fault list. Plain C++17, no Unreal types. Docs/Diagnosis.md "The fault-finding board".
//
// Each fault thread keeps its own observers in its own file (Observe<Area>.cpp) and fills the hook below.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronDiagnosis
{
using DeadIronFix::FixSpec;
using DeadIronFix::FixState;
using DeadIronSim::TruckState;
using DeadIronSim::VehicleSpec;

// Ground for the bench: level and hard, or a slope (rise per metre along x) for a handbrake test.
struct BenchGround : DeadIronSim::ITerrain
{
	double Slope = 0;
	double Height(double X, double) const override { return Slope * X; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return DeadIronSim::SurfaceHard; }
};

// One truck on the test bench: her kind's numbers, her state, her FixState, and helpers to do what a
// player does to her. Copyable state; an observer works on its own copy (Bench::Copy) so a test never
// changes the truck being solved.
struct Bench
{
	const VehicleSpec* Spec = nullptr;
	const DeadIronSim::SimWorld* World = nullptr;
	const FixSpec* Fix = nullptr;
	std::shared_ptr<DeadIronSim::TruckSim> Sim;
	BenchGround Ground;
	TruckState T;
	FixState F;
	// Vehicle upgrades fitted (ids, Data/VehicleUpgrades): what a suspect's "upgrade:<id>" needs.
	std::vector<std::string> Upgrades;

	// Seconds of her model at 60 Hz (four small steps a tick), the fixing's tick after each.
	void Run(double Seconds);
	// What happened when the starter was held (TryStart).
	struct Crank
	{
		bool bFired = false;       // she caught and was running when let go
		bool bRunning = false;     // and still running 3 s later
		double MaxRpm = 0;         // fastest she turned
		double MinVolts = 99;      // the meter's lowest while cranking
		double MaxWhite = 0, MaxBlack = 0;   // smoke at the stack while cranking
	};
	// Master on, stop in, the starter held up to `Seconds` (or until she fires), then let go.
	Crank TryStart(double Seconds = 6);
	bool HasEngine() const;
	bool Petrol() const;
	// A petrol engine wants her choke (her stop knob) out while she is cold, as a player starts her.
	bool ChokeOut() const;
};

// Loads a kind into a bench (Data/Sim/Vehicles/<Kind>.json, _world.json, Data/Fix/fix.json) and puts a
// new healthy truck on it, settled. The world and specs are kept in `Keep` (they must outlive the bench).
struct BenchKind
{
	VehicleSpec Spec;
	DeadIronSim::SimWorld World;
	FixSpec Fix;
	bool Load(const std::string& Kind, std::string* Error = nullptr);
	Bench New(double Slope = 0) const;
};

// An observer: does the test on a copy of the bench and returns the answer id (one of the check's).
// "" means the test can't be done on this vehicle (the board shouldn't have asked).
using Observer = std::string (*)(const Bench& B);

struct ObserverTable
{
	std::map<std::string, Observer> ById;
	void Add(const std::string& Check, Observer O) { ById[Check] = O; }
	Observer Find(const std::string& Check) const;
};

// Every observer: the core's and each area's.
const ObserverTable& Observers();

// The areas' hooks (each in its own file; empty until that area fills it).
void AddCoreObservers(ObserverTable& T);
void AddLeakObservers(ObserverTable& T);     // ObserveLeaks.cpp    (D3L)
void AddEngineObservers(ObserverTable& T);   // ObserveEngine.cpp   (D3)
// The spark the spark tester shows in its gap, as the "spark-coil" check reads it: -1 not a petrol engine, else
// DeadIronFix::ESpark (0 none, 1 a thin yellow thread, 2 a fat blue crack). What the player sees at the tester.
int SparkSeen(const Bench& B);
void AddRunningObservers(ObserverTable& T);  // ObserveRunning.cpp  (D4)
void AddMachineObservers(ObserverTable& T);  // ObserveMachines.cpp (D5)

// ---- the readings' classifiers, shared with the game's recorder (D2) ----

// The multimeter on her terminals at rest: "good" (24 V or more) or "low".
const char* VoltsAnswer(double Volts);
// The multimeter while she cranks: "holds" (stays over 18 V), "sags" (18..10), "collapses" (under 10).
const char* CrankVoltsAnswer(double MinVolts);
// The starter held: "none" (nothing turns), "slow" (turns too slowly to fire), "spins" (turns well, won't
// fire), "fires" (starts and runs), "dies" (catches and dies).
const char* CrankAnswer(const Bench::Crank& C, const VehicleSpec& Spec);
// Smoke while cranking: "none", "white", "black".
const char* SmokeAnswer(double White, double Black);
// What came out at the bleed screw on the primer's strokes: "nothing", "air" (air or froth), "fuel".
const char* BleedAnswer(DeadIronFix::EBleed Last);
// The filter's glass bowl: "clear" or "water".
const char* BowlAnswer(double BowlWater);
// Her starter and dynamo with the bonnet open: "dry" or "wet".
const char* DampAnswer(double Damp);
// Her tank with the cap off: "fuel" or "dry" (litres).
const char* TankAnswer(double Litres);
// A tyre's pressure (share of road pressure) and whether a tyre is on it: "up", "low", "flat", "no-tyre".
const char* TyreAnswer(double Pressure, bool bTyreOn, bool bRimCracked);
// The compression gauge on the worst cylinder (bar) against a sound one's: "good" or "low".
const char* CompressionAnswer(double Worst, double Sound);
// Drips under her: "dry", "oil", "water", "both" (litres an hour of each).
const char* UnderAnswer(double OilPerHour, double WaterPerHour);
} // namespace DeadIronDiagnosis
