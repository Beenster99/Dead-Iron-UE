// Tests fill themselves in (Docs/Diagnosis.md "The fault-finding board", stage D2): what a test a player
// really does on a truck shows, as answers for her card, read from her state as it is at that moment with
// the same observers and classifiers the solver uses (Observe.h), so the board and its proof can't disagree.
// Never her fault list. Plain C++; the game (Diagnosis/DIDiagnosisSubsystem) feeds it, SimTest/Diagnosis/
// recorder_test proves a card can be solved by tests alone.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Diagnosis/Observe.h"

namespace DeadIronDiagnosis
{
struct Recorded
{
	std::string Check, Answer;
};

// What to do on her for a check's test to write its own answer (the board says it under the question), or
// null: a check you answer by hand.
const char* TestOnHer(const std::string& Check);

// A look or a measurement at a place on her, with the tool it takes:
//   "terminals"  the multimeter on her battery terminals, not cranking: volts-rest
//   "bowl"       a look in the fuel filter's glass bowl: bowl
//   "starter"    a look at (a hand on) her starter: starter-damp
//   "tank"       a look in her tank, the filler cap off: tank
//   "tyres"      a walk round every tyre: tyres-look
// Empty if the place shows nothing on this vehicle (no such part).
std::vector<Recorded> ReadAt(const std::string& Place, const Bench& Now);

// The bleed screw open and a stroke of the primer: what came out (bleed).
Recorded Bled(DeadIronFix::EBleed Last);

// Watches her starter, fed every tick: from the press until a few seconds after it's let go. Then it says how
// she cranked (crank), what came out of her stack (smoke-crank) and, if a meter was on her terminals all the
// while, how far the volts fell (volts-crank). A crank only counts if she fired or it was held long enough to
// be fair (MinCrank s): a tap of the key says nothing.
// Her plugs as each comes out of her (Docs/SparkPlugs.md: plug0..., glow0...): a fouled spark plug in your hand
// says plug-look "fouled", and once every one of her spark plugs has been out clean, "clean"; a burnt-out glow
// plug says glow-test "dead" (a sound one says nothing alone: the meter across them is the test).
struct PlugWatch
{
	// One part out of her: its place, and whether it came out fouled or burnt out.
	bool Out(const VehicleSpec& Spec, const std::string& Slot, bool bFouled, bool bBurnt, std::vector<Recorded>& Out);

private:
	std::vector<bool> Clean;
};

// The engine's tests (fault-finding stage D3, Docs/EngineFaults.md "The tests"): a test tool held on one of her
// parts (or your eyes, empty-handed) a moment. Tool is the kit item in hand ("" empty hands), Slot the part on
// her aimed at; the place ReadAt reads, or null: that tool says nothing there.
//   "spark"        the spark tester on a plug lead, a plug, her coil or her cap: spark-coil
//   "timing"       the timing light on her distributor or the marks on her pulley: timing-light
//   "oilgauge"     the test oil gauge in her gallery (at her oil pump, filter or relief valve): oil-gauge
//   "compression"  the compression tester in a plug, glow plug or injector hole: compression
//   "listen-bottom", "listen-top", "listen-pump"  the listening rod on her block, her head, her water pump
//   "exhaust"      a hand at her exhaust's tail: listen-exhaust
//   "thermometer"  on her hoses, thermostat housing or radiator: hose-feel
//   "radneck"      a look in her radiator's neck, running: radiator-bubbles
//   "belt"         a thumb on her fan belt: belt-give
//   "hoses"        a look along her hoses, hot: hose-look
//   "intake"       a look along her intake hose: intake-look
//   "crack"        the spanner cracking her fuel line at the filter or carburettor: crack-flow
//   "feeler"       the feeler gauges in her points: points-look
//   "condenser"    the multimeter on her condenser: condenser-test
const char* PartTest(const std::string& Tool, const std::string& Slot);

// The rest of her tests the same way (2 Dec 2026: every step on the board can be done in the game): a kit tool
// ("" empty hands) held on one of these parts of hers ("x*" a stem) a moment reads Place, "check:<id>[,<id>]",
// each check's own observer on her as she is (ReadAt). PartTest looks here after its own.
struct AimTest
{
	const char* Tool;
	std::vector<const char*> Parts;
	const char* Place;
};
const std::vector<AimTest>& AimTests();

// Watches her controls on the host, fed every tick, for the board's driving tests: a test counts when it is
// really done (held a moment), and its observer then reads her (Recorder.cpp):
//   drive           running, first gear, handbrake off, driven off
//   in-gear         running, handbrake on, foot on the brake, in gear
//   stall-test      running, handbrake and brake hard on, top gear, throttle down
//   overrun         third or higher, moving, the throttle let right off after being down
//   rear-jacked     running, in gear, two or more wheels off the ground (and shaft-spin with it, V3 M7)
//   handbrake-hold  the handbrake pulled on
//   pedal-feel      stood still, the brake pedal pushed hard
//   wheel-play      stood still, the steering wheel rocked to and fro
//   range-select    (V3 M7) stood still and running, the range lever to low or the front drive in
//   air-build       (V3 M7b) brakes plumbed for air, running stood still at a fast idle two minutes
//   air-hold        (V3 M7b) the same, stopped two minutes with air in her tank
//   lock-turn       (Gunner N2b) running, the diff lock off, driven slowly round on nearly full lock
struct DriveWatch
{
	void Step(const Bench& Now, double Dt, std::vector<Recorded>& Out);

private:
	static constexpr int NDriveTests = 12;
	double Held[NDriveTests] = {};
	bool Done[NDriveTests] = {};
	bool bWasHandbrake = true, bThrottleWasDown = false;
	double LastSteer = 0, SteerSwing = 0, SteerDir = 0;
	int SteerTurns = 0;
};

// What a part of her engine shows in your hand once it's off (D3): its fault travels with it (FaultOf the
// part's amount of a fault, by name). The air filter's element, the gauze, the oil filter, the relief valve,
// the oil pump, the carburettor stripped, the cap and the rotor, each lead and injector (once all are out
// clean, "good") and the condenser.
struct EnginePartWatch
{
	bool Out(const VehicleSpec& Spec, const std::string& Slot, const std::function<double(const char*)>& FaultOf, std::vector<Recorded>& Out);

private:
	std::vector<bool> Leads, Injectors;
	bool bCapClean = false, bRotorClean = false;
};

struct CrankWatch
{
	static constexpr double MinCrank = 4.0, Settle = 3.0;
	// True once (and Out filled) when a crank has ended and she's settled.
	bool Step(const VehicleSpec& Spec, const FixSpec& Fix, const TruckState& T, bool bStarter, bool bMeterOn, double Dt, std::vector<Recorded>& Out);
	bool Cranking() const { return bOn; }

private:
	bool bOn = false, bLetGo = false, bMeter = true;
	double Held = 0, After = 0;
	Bench::Crank C;
};
} // namespace DeadIronDiagnosis
