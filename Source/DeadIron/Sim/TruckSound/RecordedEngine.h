// EVERY TRUCK'S ENGINE FROM THE PERSON'S OWN RECORDINGS (11 Dec 2026), played by Fix/DIEngineAudio.
//
// The person recorded a Land Rover 101 and their own Scout and asked that these be used for every vehicle: "the battery
// phase through to catch can continue to have more variations to keep each vehicle sounding different. Then the general
// rule of thumb is that higher revs equals higher amplitude of sound, deeper notes for larger engines and tapping and
// knocking which sits 'behind' the engine noise." Tools/sound/make_recorded_engines.py cut the sounds (Data/Sounds/Engines)
// and wrote their plan (Data/Sounds/Engines/engines.json); this is that plan, plain C++17 so SimTest checks it:
//
//   - two SETS (one per recorded engine): the whole idle take and three rev loops (each louder than the one below, baked
//     in), the starter turning it over at five speeds, catches for a hot, warm and cold engine, a stop and a stall;
//   - every KIND plays a set, at its own depth (Pitch: the rate at its idle, lower for bigger engines) with its own low
//     note under it (Body) and its own starter note (CrankPitch);
//   - the kind's revs are put into the recording's own (SetRpm): its idle is the recording's idle and its top a little
//     over the top loop's, so a 2,200-rpm Thane and a 3,550-rpm Scout both run through all the loops;
//   - the crank loops are picked by how fast the engine model turns her over (a flat battery, a cold morning, a worn
//     starter are heard as the model makes them), the catch by her coolant, and every start rolls its own small
//     difference (StartJitter).
// Sample-led: everything heard is a recording; the numbers here only pick, move volume and set playback rate.
#pragma once

#include "V3/EngineBed.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;

struct RecordedCrank
{
	std::string Name;
	double Speed = 1;    // of a healthy crank (RecordedEngines::CrankRpm)
	double Seconds = 0;
};

struct RecordedCatch
{
	std::string Name;
	std::string When;    // "hot", "warm" or "cold"
	double Seconds = 0;
};

struct RecordedSet
{
	DeadIronV3::Bed Bed;   // its running loops (slowest first) and its stop and stall (Bed.Stop, Bed.Stall)
	double IdleRpm = 0;    // the revs its idle was recorded at
	std::vector<RecordedCrank> Cranks;   // slowest first
	std::vector<RecordedCatch> Catches;
	double TopRpm() const { return Bed.Loops.empty() ? IdleRpm : Bed.Loops.back().Rpm; }
};

struct RecordedKind
{
	std::string Set;
	double Pitch = 1;       // her loops' rate at her idle: under 1 is deeper and slower (a bigger engine)
	double Body = 0.4;      // her low note: the loops an octave down under a low-pass
	double CrankPitch = 1;  // her starter's note
	uint32_t Seed = 1;      // her own starts' variety
	// (Engine plan, 14 Dec 2026) Her running engine as engine cycles cut from a recording of her family (Granular.h,
	// Data/Sounds/Engines/<Grains>_grains.json, Tools/sound/engine_extract.py --bank), played by the MetaSound
	// MS_DIGranularEngine in place of the loops where both are there. GrainIdle: the bank's own idle rpm.
	std::string Grains;
	double GrainIdle = 0;
	double GrainPitch = 1;   // the bank played deeper for a bigger engine of the same family (the person: bigger = deeper)
	// (14 Dec 2026, the person) "For most of these more military vehicles there will be an increasing note which is
	// from the diff/gearbox whine but this should be behind the main engine sound": her gear whine's level against the
	// usual (Sim/TruckSound/Layers: it already rises with road speed through her shaft and louder with the torque).
	double Whine = 1;
};

struct RecordedLayer
{
	std::string Name;
	double Db = -20;        // under the engine
};

struct RecordedEngines
{
	double CrankRpm = 165;  // a healthy crank in the engine model
	RecordedLayer Knock, Tap;
	std::map<std::string, RecordedSet> Sets;
	std::map<std::string, RecordedKind> Kinds;
	bool Valid() const { return !Sets.empty() && !Kinds.empty(); }
	// A kind's entry and its set (null where there is none: that kind keeps the usual loops).
	const RecordedKind* KindOf(const std::string& Kind) const;
	const RecordedSet* SetOf(const RecordedKind& K) const;
};

// Data/Sounds/Engines/engines.json. A bad set or kind is left out (and says why in Errors); a kind whose set is
// missing is left out too.
RecordedEngines ReadRecordedEngines(const Json& J, std::vector<std::string>* Errors = nullptr);

// Her revs in the recording's terms: her idle is the set's idle, her governed top 10 % over the set's top loop, and on a
// scale of ratios between (so every loop is heard on the way up, whatever her range). Under her idle (cranked, running
// down) in proportion.
double SetRpm(const RecordedSet& S, double Rpm, double KindIdle, double KindMax);
// The rate loop I plays at: her pitch x (set rpm / the loop's), clamped.
double LoopRate(const RecordedSet& S, const RecordedKind& K, size_t I, double SetRpmNow, double Lo = 0.25, double Hi = 1.6);
// How loud each crank loop is at this crank speed (her revs / CrankRpm): the two baked either side of it, at equal
// power; below the slowest or above the fastest, that one alone. Out gets one weight per crank.
void CrankWeights(const RecordedSet& S, double Speed, std::vector<double>& Out);
// The rate a crank loop plays at: its baked speed nudged to hers (clamped to +-25 %), at her starter's note.
double CrankRate(const RecordedCrank& C, double Speed, double CrankPitch);
// Which catch for this coolant temperature (deg C): cold under 30, hot over 65, warm between; Roll (0..1) picks among
// several of that kind. -1 if the set has none (a warm one stands in for a missing hot or cold).
int PickCatch(const RecordedSet& S, double TempC, double Roll);

// One start's own small difference: the pitch of her catch and running (+-2.5 %), her starter's note (+-3 %) and how
// loud (+-1 dB); each kind leans its own way (her seed), so two kinds on one set never start quite alike.
struct StartJitter
{
	double Pitch = 1, CrankPitch = 1, Gain = 1;
};
StartJitter RollStart(const RecordedKind& K, DeadIronV3::Rand& R);
} // namespace DeadIronSim
