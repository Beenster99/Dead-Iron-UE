// What a hard knock does to a loose thing (Docs/Physics.md "Breakage"), plain C++.
//
// The last piece of the physical cargo plan (the person, 9 Dec 2026: "Start this plan"). Loose parts and kit
// are Chaos bodies (Physics/DIPhysics); the host hears each one's hard contacts (Physics/DILooseFate) and asks
// Judge what the knock did, by Data/Physics/breakage.json: a steel thing dents, a cast casing cracks (and
// leaks oil once fitted, through a fault the fault board already finds), glass smashes, a battery's case
// cracks and loses charge, a can's seam splits and runs out. Straps protect a load because a strapped load
// moves with its truck and is never knocked hard; a loose one on a rough track is.
//
// A knock's strength is the change of speed it gives the thing (m/s): its contact impulse over its weight.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronPhysics
{
enum class EBreak
{
	None,
	Dent,    // steel: a dent there (Depth, Radius)
	Crack,   // a cast casing (wear and maybe a fault), a battery's case (charge lost)
	Shatter, // glass: smashed, won't go back on
	Split,   // a can's seam: what's in it runs out
};
const char* BreakName(EBreak B);

// One way of breaking (a row of breakage.json's classes). A threshold under 0: it never does that.
struct BreakClass
{
	std::string Id;
	std::vector<std::string> Mats, Parts, Kit;
	double Dent = -1, Crack = -1, Shatter = -1, Split = -1;
	double CrackWear = 0.0;
	std::map<std::string, std::string> CrackFault; // place's name -> the fault it takes
	double ChargeLost = 0.0;
	double LeakPerSec = 0.0;
};

struct BreakTable
{
	double IgnoreBelow = 2.2;
	double Grace = 1.5, Gap = 0.25;
	double DentPerV2 = 0.0008, DentMost = 0.045;
	double DentRadiusLo = 0.04, DentRadiusHi = 0.13;
	std::vector<BreakClass> Classes;

	// The class for a thing: Kit is its kit id ("" for a part), Part its place ("" for kit), Mat its material.
	// Null when none fits (it never breaks).
	const BreakClass* ClassOf(const std::string& Kit, const std::string& Part, const std::string& Mat) const;
};

// Reads Data/Physics/breakage.json. False (and why) on anything missing or out of its range.
bool ReadBreakage(const DeadIronSim::Json& J, BreakTable& Out, std::string* Why = nullptr);

// A place's name as breakage.json matches it: trailing digits off ("glow2" -> "glow").
std::string PlaceBase(const std::string& Place);

struct BreakResult
{
	EBreak What = EBreak::None;
	double Depth = 0, Radius = 0;   // a dent's (m)
	double Wear = 0;                // a crack's wear added
	std::string Fault;              // a crack's fault on that place ("" none)
	double ChargeLost = 0;          // a battery's share of its charge gone
	double LeakPerSec = 0;          // a split can's
};

// What a knock of DeltaV (m/s) does to a thing of class C (null: nothing). The worst it reaches: a glass thing
// knocked hard enough shatters, else nothing; a cast part cracks past Crack and dents past Dent.
// Part is the place's name (for a crack's fault).
BreakResult Judge(const BreakTable& T, const BreakClass* C, double DeltaV, const std::string& Part = std::string());

// The change of speed (m/s) a contact's impulse (N s) gives a thing of Kg.
inline double DeltaVOf(double ImpulseNs, double Kg) { return Kg > 0 ? ImpulseNs / Kg : 0.0; }
// The landing speed (m/s) of a drop of H metres (no air), and the drop that lands at V: for the test's words.
double DropSpeed(double H);
double DropFor(double V);
} // namespace DeadIronPhysics
