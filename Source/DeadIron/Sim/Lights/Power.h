// Power for the work lights, plain C++ (Docs/Lights.md "Power"). The person (2026-11-29): "Can we use the
// generator in the game to plug a light into for working in the field at night?"
//
// A work light shines only when it has power: in the shed it is on the shed's own sockets (inside the
// shed's walls, Data/Lights/placed.json "sheds"); anywhere else it needs a running generator within
// its extension lead's reach. The generator (the shed's portable_generator, bought as the "generator"
// upgrade) is started and stopped by hand, burns diesel from its tank faster the more it powers, stops
// when the tank runs dry or it is overloaded, and is filled from a jerry can. The numbers are
// Data/Lights/lights.json's "power" block. The Unreal side is Source/DeadIron/Lights (ADIWorkPower);
// SimTest/Lights tests this.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLights
{
struct Power
{
	std::string GeneratorProp = "portable_generator";   // the shed prop that is the generator
	double RatedW = 2000;      // what it gives before it trips
	double TankL = 6;          // its tank
	double IdleLph = 0.3;      // diesel burnt an hour powering nothing
	double FullLph = 0.9;      // ... at its rated load (in between: a straight line)
	double CableCm = 2500;     // the extension lead on each light: how far from the generator it reaches
	int Outlets = 4;           // lights it powers at once
	double PourLps = 0.5;      // a jerry can poured into its tank, litres a second
	double StartSeconds = 1.2; // pulling it over until it runs
};

// Reads the "power" block of lights.json; false (and why) if it is missing or out of range.
bool ReadPower(const DeadIronSim::Json& Root, Power& Out, std::string* Why = nullptr);

// Diesel burnt an hour powering LoadW (to its rated load; idling when 0).
double BurnLph(const Power& P, double LoadW);

// A generator as its host keeps it.
struct Generator
{
	double X = 0, Y = 0, Z = 0;   // cm, where it stands
	bool bRunning = false;
	double FuelL = 0;
};

// What happened to a generator in a step.
enum class EGenEvent
{
	None,
	RanDry,      // it was running and its tank emptied: it stops
	Overloaded,  // it was asked for more than its rated load: it trips and stops
};

// One step of a running generator powering LoadW for Dt seconds: burns its fuel, stops it when dry or overloaded.
EGenEvent Run(const Power& P, Generator& G, double LoadW, double Dt);

// Whether it can be started now (and why not).
bool CanStart(const Generator& G, std::string* Why = nullptr);

// Pours from a can holding CanL into its tank for Dt seconds; returns the litres moved (to a full tank).
double Pour(const Power& P, Generator& G, double CanL, double Dt);

// A light wanting power: where it stands, what it draws, whether it is switched on, whether it is in a shed.
struct Lamp
{
	double X = 0, Y = 0, Z = 0;
	double Watts = 0;
	bool bOn = false;
	bool bInShed = false;
};

// Where each light's power comes from.
constexpr int FeedMains = -1;   // the shed's sockets
constexpr int FeedNone = -2;    // nothing in reach: dark
// For each light: FeedMains, FeedNone, or the index of the generator it is plugged into. A light out of
// the shed plugs into the nearest running generator its lead reaches that has a free outlet (lights
// switched off are plugged in too, so the lead is drawn, but draw nothing). The order of Lights is the
// order they are plugged in (a later one finds the outlets taken).
std::vector<int> Feed(const Power& P, const std::vector<Lamp>& Lights, const std::vector<Generator>& Gens);
// What each generator powers (W), from a Feed.
std::vector<double> Loads(const std::vector<Lamp>& Lights, const std::vector<int>& Fed, size_t Gens);

// A shed's walls in its level, for "in the shed": its frame's origin and heading, and the inside box in that
// frame (x0, y0, x1, y1, cm; z from the floor to the roof).
struct ShedBox
{
	double OX = 0, OY = 0, OZ = 0, Yaw = 0;
	double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0, Floor = 0, Roof = 0;
	bool Inside(double X, double Y, double Z) const;
};
} // namespace DeadIronLights
