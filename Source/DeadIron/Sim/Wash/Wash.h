// THE PRESSURE WASHER'S WASHING, plain C++17, no Unreal headers (Docs/Washer.md).
//
// Ported from Dead Iron's power wash (reference/dead-iron-64766a9: src/app/toolkit.ts case 'lance',
// src/view/truckView.ts washAt, config.ts `wash`): the lance throws a fast narrow jet along where you look,
// up to `Reach`; where it meets a truck it washes the mud off round that spot (all of it within `Spot` m,
// fading out to `Spot` x 2.5), at `Rate` of a full coat a second, and what is left is wet. The hose runs
// `Hose` from the machine: the lance goes no further.
//
// Here a truck's mud is the wetness system's dirt bands (Sim/Wet/BodyWet.h: one value a 25 cm band up her
// sides, replicated to everyone), which her mud coat and her materials follow. So that the jet washes
// where it is aimed, and not a whole band at once, the host keeps a WASH MAP for each truck being washed:
// her two sides cut into cells along her (`CellM` long) and up her (one a band), each holding how much of
// its mud is left (1 untouched .. 0 washed). A band's dirt is then its mud when washing began, less what
// its cells have lost. Her ends and roof (a hit near her middle line) wash both sides' cells there.
//
// The person (2026-12-01): "When the vehicle is at 80% clean it auto finishes". Clean is the share of her
// mud the jet has taken off, weighted by how much mud each band had (a muddy sill counts for more than a
// clean roof): at `AutoDone` the rest comes off by itself (the wash bay's full hose-down).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"
#include "Wet/BodyWet.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronWash
{
using DeadIronSim::V3;
using DeadIronSim::WetBands;

struct WashTuning
{
	// The jet (Dead Iron's config.wash).
	double HoseCm = 1800;        // the high-pressure hose from the machine to the gun
	double ReachCm = 400;        // the jet carries this far
	double SpotM = 0.45;         // all the mud off within this of where it hits
	double FadeM = 0.675;        // and less and less for this beyond (Dead Iron: spot x 1.5)
	double Rate = 0.9;           // of a full coat a second, at the spot
	double AutoDone = 0.8;       // clean share at which the rest comes off by itself
	// The wash map.
	double CellM = 0.5;          // a cell's length along her
	double CleanEnough = 0.06;   // a truck with less mud on her than this (summed over her bands) is clean already
	double MuddierBy = 0.08;     // a band this much muddier than the map says (she was driven in mud): start again
	// The machine (its 3-pin plug is the work lights': Data/Lights/lights.json power).
	double RunW = 1800;          // what its motor draws while the trigger is held
	double IdleW = 5;            // plugged in, trigger let go (a total-stop machine: the motor stops)
	double SendEvery = 0.1;      // s: how often held spraying tells the host where it hits
	double SprayHold = 0.3;      // s the jet keeps running after the last word from the hands
	// The mud the jet knocks off, drawn (each machine's own: UDIMudSubsystem::ShedAt, thrown by the Niagara system).
	double FlecksPerCoat = 900;  // specks thrown per full coat washed off
	double GlobsPerCoat = 90;    // and globs
};

bool ReadWash(const DeadIronSim::Json& Root, WashTuning& Out, std::string* Why = nullptr);
const WashTuning& DefaultWash();

struct WashMap
{
	bool bBegun = false;
	int Cols = 0;                 // cells along her, each side
	double Z0 = 0, Z1 = 0;        // her length (design frame z, m)
	double HalfX = 1;             // her half width (m)
	double Clean = -0.7;          // a band's dirt when washed as clean as it gets (-MostClean)
	std::array<double, WetBands> Start{};   // each band's dirt when washing began
	std::vector<float> Left;      // [side][col][band]: share of that cell's mud left

	int Index(int Side, int Col, int Band) const { return (Side * Cols + Col) * WetBands + Band; }
};

// Starts a truck's wash map from her bands as they are now, along her from Z0 to Z1, HalfX wide.
void Begin(WashMap& M, const std::array<double, WetBands>& Dirt, double Z0, double Z1, double HalfX, const WashTuning& T = DefaultWash(),
	const DeadIronSim::FBodyWetConfig& C = DeadIronSim::BodyWetConfig());

// The jet on her at P (her design frame, m: x across, y up from her ground line, z along) for Dt s.
// Returns how much of a full coat it took off this step, summed over the cells it touched (for the mud
// it throws off).
double WashAt(WashMap& M, const V3& P, double Dt, const WashTuning& T = DefaultWash(), const DeadIronSim::FBodyWetConfig& C = DeadIronSim::BodyWetConfig());

// The share of her mud washed off (0 .. 1), weighted by each band's mud when washing began. 1 for a
// truck that was clean already.
double CleanShare(const WashMap& M, const WashTuning& T = DefaultWash());

// Each band's dirt now, as the wash map has it.
void Bands(const WashMap& M, std::array<double, WetBands>& Out);

// Whether the jet has taken off enough for the rest to come off by itself.
bool Done(const WashMap& M, const WashTuning& T = DefaultWash());

// Whether her bands now (the wetness system's) are muddier than the map says by MuddierBy anywhere: she
// has been out in the mud since, and her wash starts again.
bool MuddierThan(const WashMap& M, const std::array<double, WetBands>& Dirt, const WashTuning& T = DefaultWash());
} // namespace DeadIronWash
