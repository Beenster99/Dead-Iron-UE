// Oil you can trace (Docs/OilLeaks.md), plain C++17 with no Unreal types: where each of her six oil leaks
// wets her, and how much of it is fresh or old.
//
// THE RUNS. Each leak starts at a point on her piece that leaks (Data/Leaks/oil_sources.json, written by
// Tools/vehicles/blender/engine_split.py) and its oil runs DOWN, by gravity, over the main boxes of her
// engine's pieces (block, head, rocker cover, sump, filter) in her own frame. On a top face it spreads to
// the nearest edge (or the way she leans), down a side to its bottom edge, and where a piece below
// stands just under that edge (wider, or near enough for the oil to creep along the underside to it) it
// carries on down that one: a rocker cover leak wets the cover, the block's side and the sump. Where
// nothing is under it, it drips: that is where the drops fall from, which is not always the sump. The
// down is the world's, in her frame, so a truck on a slope runs differently. Two leaks wet a band all
// round a joint instead (the sump gasket, the head gasket) as well as running down from it.
//
// THE OIL ON IT. For each leak: how far down its run FRESH oil reaches (0..1 of the run; dark and
// mirror-glossy) and how far OLD oil does (caked grime: black, matte, dusty). Fresh oil grows from the
// leak with the oil let out since she was last clean; standing dry, fresh oil turns to grime over hours.
// The rag wipes one part, and every run over it comes clean; the degreaser cleans them all. So after a
// wipe and a minute's running, the top of the fresh oil IS the leak: the board's question "what is the
// highest part that is wet?".
#pragma once

#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Vehicle/SimJson.h"
#include "Vehicle/OilLeaks.h"
#include "Vehicle/Truck.h"

namespace DeadIronLeak
{
using DeadIronSim::V3;
constexpr int OilLeakCount = DeadIronSim::OilLeaks::Count;

// An axis-aligned box of one of her pieces (design frame, metres: x right, y up, -z forward).
struct PieceBox
{
	std::string Part;
	V3 Lo, Hi;
};

// Where a leak starts (oil_sources.json "leaks").
struct OilSource
{
	std::string Part;                 // the piece that leaks
	enum class EKind { Spot, Run, Band } Kind = EKind::Run;
	V3 At;                            // a spot or run's start
	double Radius = 0.03;             // the wet patch round the start, m
	double BandY = 0;                 // a band's height (her joint)
	std::vector<std::string> BandParts;
	std::vector<V3> BandRuns;         // where runs leave a band
};

struct KindOil
{
	std::vector<PieceBox> Boxes;
	std::array<OilSource, OilLeakCount> Leaks;
	std::array<bool, OilLeakCount> Has{};
	const PieceBox* Box(const std::string& Part) const;
};

// Every kind's, from oil_sources.json. False (Error says why) if it doesn't read.
bool LoadOilSources(const DeadIronSim::Json& J, std::map<std::string, KindOil>& Out, std::string* Error = nullptr);
bool LoadOilSourcesFile(const std::string& Path, std::map<std::string, KindOil>& Out, std::string* Error = nullptr);

// One straight stretch of a run, on one piece (design frame).
struct RunSeg
{
	std::string Part;
	V3 A, B;
	double From = 0, To = 0;   // its share of the whole run, 0..1, from the leak down
	double Width = 0.03;       // across, m, at A (it thins towards B)
};
struct OilRun
{
	std::vector<RunSeg> Segs;
	V3 Drip;                   // where it drips from (the bottom of the run)
	double Length = 0;         // m
	// A band leak's band: its height and the pieces it wets (empty for a run or spot).
	double BandY = 0;
	std::vector<std::string> BandParts;
};

// Her down in her own frame (unit; {0, -1, 0} standing level).
// The run of one leak from its start, traced down her pieces.
OilRun TraceRun(const KindOil& K, int Leak, const V3& Down);
// Every leak's run (an empty run for a leak she hasn't).
std::array<OilRun, OilLeakCount> TraceAll(const KindOil& K, const V3& Down);
// The pieces a leak wets, top first.
std::vector<std::string> PartsWet(const OilRun& R);

// ---- the oil on her ----
struct OilWetSpec
{
	double SoakLitres = 0.06;     // fresh oil reaches 63 % of its run after this much is let out
	double AgeHours = 5;          // standing dry, fresh oil becomes grime over about this (game hours)
	double GrimeFromFresh = 0.8;  // how much of the fresh run is left as grime once it has dried
};

struct OilWet
{
	std::array<double, OilLeakCount> Fresh{};   // 0..1 of the run, fresh
	std::array<double, OilLeakCount> Grime{};   // 0..1 of the run, old grime
	std::array<double, OilLeakCount> Litres{};  // let out since the run was last wiped clean
	bool Any() const;
};

// A step: Leaked[i] litres let out by leak i over Dt seconds of game time (Hours of it).
void StepOilWet(const OilWetSpec& S, OilWet& W, const std::array<double, OilLeakCount>& Leaked, double Hours);
// How she is found: an old leak has grimed its run and is wet fresh at its top (Age 0..1 of her years).
void DealOilWet(OilWet& W, int Leak, double Amount, double Age);
// The rag on one piece: every run over it comes clean (fresh and grime), to start again from its leak.
// True if anything was wiped.
bool Wipe(OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part);
// The degreaser: every run comes clean.
void Degrease(OilWet& W);

// The highest piece wet with FRESH oil (the board's "highest-wet"): "" when nothing is.
std::string HighestFresh(const KindOil& K, const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs);
// Whether a piece has fresh oil on it, and old.
bool FreshOn(const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part);
bool GrimeOn(const OilWet& W, const std::array<OilRun, OilLeakCount>& Runs, const std::string& Part);

// ---- kept on her: each leak's oil is a record on its own piece's slot (faults "oilFresh", "oilGrime",
// "oilLitres": saved and sent with her parts, and it goes with the piece when it comes off) ----
void ReadWet(const DeadIronSim::TruckState& T, OilWet& W);
// Only what changed is written (a sound truck's slots get no records).
void WriteWet(DeadIronSim::TruckState& T, const OilWet& W);

// The host's step for one truck (Leak/DILeakSubsystem): each leak lets out its share of SumpLitres a
// second (OilLeaks::ShareOf) over Dt seconds, Hours of game time pass; her records are read, stepped and
// written back. Out: the oil on her now; Rates (optional): each leak's litres a second now. True if she has
// any oil on her.
bool StepTruckOil(const OilWetSpec& S, const DeadIronSim::VehicleSpec& Spec, DeadIronSim::TruckState& T, double SumpLitres, double Dt, double Hours, OilWet& Out,
	std::array<double, OilLeakCount>* Rates = nullptr);
// How she is found when ordered (Shed): the older and rougher (Age 0 new .. 1), the likelier one or two oil
// leaks, mostly the cheap ones (plug, filter, cover), each found grimed with fresh oil at its top. A new
// truck (Age under 0.05) never. R gives uniform randoms in [0, 1). The leaks dealt (EWhere), in order.
std::vector<int> DealAgedOil(const DeadIronSim::VehicleSpec& Spec, DeadIronSim::TruckState& T, double Age, const std::function<double()>& R);

// ---- the look on one piece (Leak/DIOilLook draws it) ----
// The oil on one of her pieces: up to four stretches of runs over it and two bands round its joints, each
// with how much of it (from its top) is fresh and how much grime. Design frame, metres.
struct PartOilLook
{
	static constexpr int MaxSegs = 4, MaxBands = 2;
	struct Seg
	{
		V3 A, B;
		double Width = 0.03;
		double Fresh = 0, Grime = 0;   // share of this stretch, from A, wet fresh / caked
	};
	struct Band
	{
		double Y = 0;
		double Fresh = 0, Grime = 0;   // 0..1 how wet the band is
	};
	int NumSegs = 0, NumBands = 0;
	Seg Segs[MaxSegs];
	Band Bands[MaxBands];
	bool Any() const { return NumSegs > 0 || NumBands > 0; }
};
PartOilLook LookOn(const std::array<OilRun, OilLeakCount>& Runs, const OilWet& W, const std::string& Part);
// The leak dripping hardest now (its run's Drip is where the drops fall from), or -1.
int Strongest(const std::array<double, OilLeakCount>& Rates);

// Saved and sent as bytes: 6 x (fresh, grime) 0..255.
std::array<uint8_t, OilLeakCount * 2> Pack(const OilWet& W);
void Unpack(const uint8_t* Bytes, int N, OilWet& W);
} // namespace DeadIronLeak
