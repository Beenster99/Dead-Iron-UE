// What a truck's exhaust and hot engine look like (Docs/Exhaust.md), plain C++17, no Unreal types.
//
// The engine model says what is going through her cylinders (Sim/Fix ExhaustSmoke: white for fuel that
// went through unburnt, black for more fuel than the air can burn) and here we add what it doesn't say:
// oil burnt past worn rings and guides (OilBurn), and how a kind's age and size colour it. Look() turns
// all of that into what is drawn: the smoke's colour and thickness, how fast it comes and how it moves,
// steam off a boiling radiator, and the heat haze over her stack and her radiator when she runs hot.
//
//   Black: big trucks and old engines, under load and when she's over-fuelled (a turbo still catching up).
//   Grey:  newer engines and cold starts (unburnt fuel as a pale grey mist, thinning as she warms).
//   Blue:  burning oil (worn rings, low compression, a tired old engine): a blue-grey haze.
//   Haze:  the air shimmering over her stack and radiator once her water is past the thermostat.
#pragma once

#include <map>
#include <string>

namespace DeadIronSim
{
struct Json;
struct VehicleSpec;
struct TruckState;
} // namespace DeadIronSim

namespace DeadIronExhaust
{
struct Rgb
{
	double R = 0, G = 0, B = 0;
};

// One kind's own look (Data/Exhaust/exhaust.json "kinds"): the year her engine was built and a trim on
// how sooty it is (-1..1, 0 as her year and size say).
struct KindLook
{
	double Year = 1975, Soot = 0;
};

// The numbers (Data/Exhaust/exhaust.json).
struct LookSpec
{
	// Linear colours (scattering albedo) of soot, of a clean engine's over-fuelling (a charcoal grey: a
	// newer engine never smokes as black as an old one), of the grey of unburnt fuel, of cold-start mist
	// and of oil smoke.
	Rgb Soot{0.02, 0.019, 0.018}, Charcoal{0.2, 0.2, 0.2}, Grey{0.46, 0.46, 0.47}, Mist{0.72, 0.73, 0.75}, Oil{0.30, 0.38, 0.62}, Steam{0.86, 0.87, 0.88};
	// Old .. new (by the year her engine was built), small .. big (by her mass, kg).
	double OldYear = 1955, NewYear = 1992, SmallMass = 2000, BigMass = 18000;
	// How much soot a sooty kind puts out at full rack with no fault at all (0..1), and at idle.
	double SootLoad = 0.55, SootIdle = 0.08;
	// Oil smoke shows strongly: its share counts this much in the colour.
	double OilShow = 1.4;
	// Puffs a second at a share of 1, at idle and per 1,000 rpm; their push out of the stack (m/s) at idle and per 1,000 rpm.
	double RateIdle = 16, RatePerK = 16, PushIdle = 1.8, PushPerK = 2.6;
	// A puff's radius as it leaves a Ranger-sized stack (m), how fast it spreads (m/s), its life (s) by kind of smoke.
	double Radius = 0.07, Grow = 0.55, LifeBlack = 3.2, LifeGrey = 2.6, LifeOil = 3.6, LifeMist = 1.4;
	// Cold-start mist: below this coolant temperature (deg C) a running engine's exhaust condenses, more
	// in cold air (below MistAir deg C) and in rain.
	double MistBelow = 45, MistAir = 10;
	// Heat haze: from the thermostat fully open (her kind's) plus HazeFrom, full at her boiling point
	// plus HazeFull (deg C). The stack shimmers a little under heavy load at any temperature.
	double HazeFrom = 2, HazeFull = 0, StackLoadHaze = 0.2;
	// Steam off the radiator: from her boiling point, full this many degrees over it.
	double SteamOver = 6;
	// A misfire's cough (10 Dec 2026, the person: a lumpy idle's cough should show at the stack): the missed
	// beat leaves a short gap in the smoke (s), then the next firing kicks out a few thicker, bigger, faster
	// puffs, paler with the fuel that went through unburnt (a share of the way to Grey). No two coughs closer
	// than CoughEvery (s), so a very rough engine chuffs rather than pours.
	struct CoughSpec
	{
		double Gap = 0.09, Puffs = 4, Thick = 2.2, Size = 1.7, Push = 1.6, Grey = 0.4, Every = 0.16;
	} Cough;
	std::map<std::string, KindLook> Kinds;

	bool FromJson(const DeadIronSim::Json& J);
	static bool LoadFile(const std::string& Path, LookSpec& Out, std::string* Error = nullptr);
	// A kind's look (the defaults if the file doesn't name her).
	KindLook Kind(const std::string& Id) const;
};

// What the drawing needs to know about her now, on every machine (all replicated or read off the sim).
struct ExhaustIn
{
	// The engine model's shares, 0..1: unburnt fuel (white), over-fuelling (black), burnt oil.
	double White = 0, Black = 0, Oil = 0;
	// How rough she runs (0..1, the engine model's share of missed firings, smoothed) and whether a beat
	// was missed this frame (the same miss her engine's voice drops, so you hear and see the one cough).
	double Rough = 0;
	bool Missed = false;
	double Rpm = 0, IdleRpm = 600, MaxRpm = 2500, Rack = 0;
	bool Running = false, Cranking = false;
	// Her water (deg C, as the gauge reads it) and the air's, and the rain falling (0..1).
	double Coolant = 12, Air = 12, Rain = 0;
	// Her kind: exhaust size (Sim/Fix FixSpec::ExhaustSize), mass (kg), year and soot trim, and where her
	// thermostat is fully open and where she boils (deg C).
	double Size = 1, Mass = 7000, Year = 1975, SootTrim = 0, Thermostat = 88, BoilAt = 106;
};

// What is drawn.
struct ExhaustLook
{
	Rgb Colour;            // linear albedo of the smoke
	double Opacity = 0;    // 0..1, a puff's thickness as it leaves the stack
	double Rate = 0;       // puffs a second
	double Radius = 0.07;  // m, as a puff leaves the stack
	double Grow = 0.5;     // m/s, how fast a puff spreads
	double Life = 2.5;     // s
	double Push = 2;       // m/s out of the stack
	double Heat = 0.5;     // 0..1, how hot the gas is (how hard it rises)
	double Sooty = 0;      // 0..1, how sooty her kind is (age and size), for the tests and the help
	double Share = 0;      // 0..1, how much smoke there is in all
	double HazeStack = 0;  // 0..1, the shimmer over her stack
	double HazeRadiator = 0; // 0..1, the shimmer over her radiator
	double Steam = 0;      // 0..1, steam off her radiator (boiling)
	double Hot = 0;        // 0..1, how far she is from the thermostat open to boiling
};

// How sooty a kind is (0..1): older and bigger engines are blacker.
double Sootiness(const LookSpec& L, double Year, double Mass, double Trim);

// Oil burnt in her cylinders (0..1): worn rings (low compression), a worn-out engine, more as she revs
// and on the overrun; nothing with no oil left in her sump or her not running.
double OilBurn(const DeadIronSim::VehicleSpec& K, const DeadIronSim::TruckState& T);

ExhaustLook Look(const LookSpec& L, const ExhaustIn& In);
} // namespace DeadIronExhaust
