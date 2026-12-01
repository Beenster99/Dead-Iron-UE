// Tests fill themselves in (Docs/Diagnosis.md "The fault-finding board", stage D2): what a test a player
// really does on a truck shows, as answers for her card, read from her state as it is at that moment with
// the same observers and classifiers the solver uses (Observe.h), so the board and its proof can't disagree.
// Never her fault list. Plain C++; the game (Diagnosis/DIDiagnosisSubsystem) feeds it, SimTest/Diagnosis/
// recorder_test proves a card can be solved by tests alone.
#pragma once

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
