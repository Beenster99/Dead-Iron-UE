// Six oil leaks you can trace (Docs/OilLeaks.md; the fault-finding plan's stage D3L). Plain C++17, no Unreal
// types, header only (every SimTest that builds Engine.cpp gets it with no new source to list).
//
// Dead Iron had one oil leak, the engine's fault `leak`, mended only by a new engine. Here each engine is in
// pieces (Tools/vehicles/blender/engine_split.py) and each piece that seals oil can leak on its own, by its
// own rule, as the person's plan has it:
//
//   where          her slot       its faults                     leaks
//   sump plug      sumpPlug       leak (washer flat), loose      always, more hot
//   oil filter     oilFilter      leak (seal perished), loose    only running, with her oil pressure
//   rocker cover   rockerCover    leak (gasket)                  mostly running, with her revs
//   sump gasket    sump           leak (gasket)                  always, more hot
//   rear seal      rearSeal       leak                           while her crank turns
//   head gasket    cylinderHead   leak (its oil side)            running, under load
//
// Their total is what her oil level loses (OilLeakShare, Sim/Vehicle/Engine.cpp), so the drips and puddles
// (Sim/Leak) still match the level falling. The rear seal's oil reaches her clutch (it slips more each hour
// it runs) and the head gasket's mixes into her coolant (sludge under her radiator cap). The rates are her
// kind's own leak tuning (oil.leakStanding, oil.leakRunning) times each rule. A kind with no engine split
// (the Sixty) keeps Dead Iron's single `leak` on her engine, and her sump plug.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "Truck.h"
#include "VehicleSpec.h"

namespace DeadIronSim
{
namespace OilLeaks
{
enum EWhere : int
{
	SumpPlug,
	Filter,
	Cover,
	SumpGasket,
	RearSeal,
	HeadGasket,
	Count
};

// The slot each lives on, and its fault's id in Sim/Fix (Faults.cpp).
inline const char* SlotOf(int W)
{
	static const char* const S[Count] = {"sumpPlug", "oilFilter", "rockerCover", "sump", "rearSeal", "cylinderHead"};
	return W >= 0 && W < Count ? S[W] : "";
}
inline const char* FaultOf(int W)
{
	static const char* const S[Count] = {"sumpPlugLeak", "oilFilterLeak", "rockerCoverLeak", "sumpGasketLeak", "rearSealLeak", "headGasketLeak"};
	return W >= 0 && W < Count ? S[W] : "";
}
// What it takes, in words for the docs and the tests.
inline const char* WordsOf(int W)
{
	static const char* const S[Count] = {"the sump plug", "the oil filter", "the rocker cover gasket", "the sump gasket", "the rear crankshaft seal", "the head gasket"};
	return W >= 0 && W < Count ? S[W] : "";
}

// Each rule, as multiples of her kind's leak tuning. (Shares of a full sump a second; "standing" is
// oil.leakStanding, "running" oil.leakRunning.)
struct Rule
{
	double Standing = 0;   // x leakStanding, stopped or running
	double Hot = 0;        // x leakStanding more at her full working heat
	double Running = 0;    // x leakRunning while she runs
	double Revs = 0;       // the running part follows her revs (0: no, 1: wholly)
	double Pressure = 0;   // the running part follows her oil pressure (0: no, 1: wholly)
	double Load = 0;       // the running part follows how hard she is pulling (0: no, 1: wholly)
	bool Turning = false;  // the running part counts whenever her crank turns (cranking too)
};
inline const Rule& RuleOf(int W)
{
	static const Rule R[Count] = {
		{1.0, 1.5, 0.15, 0, 0, 0, false},   // sump plug: a weep standing, more hot
		{0.0, 0.0, 0.8, 0, 1, 0, false},    // filter: only under pressure, dry after a night
		{0.1, 0.0, 0.6, 1, 0, 0, false},    // rocker cover: splashed by the rockers, with her revs
		{1.2, 1.2, 0.3, 0, 0, 0, false},    // sump gasket: always, more hot
		{0.0, 0.0, 0.7, 1, 0, 0, true},     // rear seal: while the crank turns
		{0.0, 0.0, 0.5, 0, 0, 1, false},    // head gasket: running, under load
	};
	return R[W >= 0 && W < Count ? W : 0];
}

inline double Clamp01(double X) { return X < 0 ? 0 : (X > 1 ? 1 : X); }

// Whether her kind has this leak's piece (her tuning's slots; a diesel Scout's engine is whole).
inline bool Has(const VehicleSpec& T, int W) { return T.HasSlot(SlotOf(W)); }

// How bad it is, 0..1: its fault on the part in her (a loose plug or filter adds to a worn washer or seal).
// None with the piece (or her engine) off her: a piece off leaks nothing of its own.
inline double Amount(const TruckState& t, int W)
{
	const char* S = SlotOf(W);
	if (t.IsGone(S) || t.IsGone("engine")) return 0;
	double A = t.FaultIn(S, "leak");
	if (W == SumpPlug || W == Filter) A += t.FaultIn(S, "loose");
	return std::min(1.0, A);
}

// How hard she is pulling, 0..1: her pedal or hand throttle while she runs.
inline double LoadOf(const TruckState& t) { return t.Engine.Running ? Clamp01(std::max(t.Throttle, t.HandThrottle)) : 0.0; }

// This leak's share of a full sump a second, now.
inline double ShareOf(const VehicleSpec& T, const TruckState& t, int W)
{
	const double A = Amount(t, W);
	if (A <= 0 || t.Systems.OilLevel <= 0) return 0;
	const auto& O = T.Oil;
	const Rule& R = RuleOf(W);
	const double rpm = std::fabs(t.Engine.Rpm);
	const double hot = Clamp01((t.Systems.Temp - 40) / 50);
	double Out = O.LeakStanding * (R.Standing + R.Hot * hot);
	const bool turning = R.Turning ? rpm > 40 : t.Engine.Running;
	if (turning && R.Running > 0)
	{
		double K = O.LeakRunning * R.Running;
		if (R.Revs > 0) K *= 1 - R.Revs + R.Revs * std::clamp(rpm / std::max(1.0, T.Engine.IdleRpm), 0.3, 2.5);
		if (R.Pressure > 0) K *= 1 - R.Pressure + R.Pressure * std::clamp(t.Systems.OilPressure / std::max(0.1, O.BarAtIdle), 0.0, 2.0);
		if (R.Load > 0) K *= 1 - R.Load + R.Load * (0.15 + 1.6 * LoadOf(t));
		Out += K;
	}
	return A * Out;
}

// All six together.
inline double Total(const VehicleSpec& T, const TruckState& t)
{
	double S = 0;
	for (int W = 0; W < Count; ++W) S += ShareOf(T, t, W);
	return S;
}

// ---- mending ----
// The kit (Data/Kit/items.json) a piece's seal is renewed with as it goes back on: the sump plug's copper
// washer, the rocker cover's and sump's gaskets, the head gasket set. "" for a piece that brings its own
// (a new oil filter or rear seal is the cure in itself).
inline const char* SealKitFor(const char* Slot)
{
	const std::string S = Slot ? Slot : "";
	if (S == "sumpPlug") return "copperWasher";
	if (S == "rockerCover") return "rockerGasket";
	if (S == "sump") return "sumpGasket";
	if (S == "cylinderHead") return "headGasketSet";
	return "";
}
// Whether a seal kit is endless: always to hand and never used up (the person, 2026-12-16: copper washers and
// the rocker cover and sump gaskets "a box on the workbench that never runs out"). The head gasket set is
// still bought.
inline bool SealKitEndless(const char* KitId)
{
	const std::string K = KitId ? KitId : "";
	return K == "copperWasher" || K == "rockerGasket" || K == "sumpGasket";
}
// A piece put back on her (Workshop HostFit, after its record is in her slot): done up, it is no longer
// loose; with its seal kit to hand (bWithKit) its worn seal is renewed. True if the kit was used up.
inline bool Refitted(TruckState& t, const char* Slot, bool bWithKit)
{
	const std::string S = Slot ? Slot : "";
	if ((S == "sumpPlug" || S == "oilFilter") && t.FaultIn(Slot, "loose") > 0) t.SetFault(Slot, "loose", 0);
	if (!bWithKit || !*SealKitFor(Slot) || t.FaultIn(Slot, "leak") <= 0) return false;
	t.SetFault(Slot, "leak", 0);
	return true;
}

// ---- what the oil does where it goes ----
// Rear seal oil on her clutch: its fault `oily` on her clutch (a clutch slot where she has one, else her
// gearbox, whose bellhousing holds it), 0..1, rising with the oil the seal lets by. Her clutch grips less
// for it (StepClutch): a fully oily plate holds 45 % of its torque.
inline const char* ClutchSlot(const VehicleSpec& T) { return T.HasSlot("clutch") ? "clutch" : "gearbox"; }
constexpr double OilyPerShare = 0.9;     // oily a share of a full sump let past the seal (about 1/1.1 of a sump soaks it)
constexpr double OilyGripLoss = 0.55;
inline double ClutchGrip(const VehicleSpec& T, const TruckState& t)
{
	return 1 - OilyGripLoss * Clamp01(t.FaultIn(ClutchSlot(T), "oily"));
}
// Head gasket oil into her coolant: SystemsState::OilInCoolant, 0 clean .. 1 thick brown sludge.
constexpr double SludgePerShare = 6.0;

// Once a step, from StepSystems (Engine.cpp): an old save's single engine leak becomes a sump gasket leak
// where she has a sump; the seal's oil soaks her clutch; the head gasket's mixes into her water.
inline void Step(const VehicleSpec& T, TruckState& t, double dt)
{
	if (T.HasSlot("sump") && !t.IsGone("engine") && !t.IsGone("sump"))
	{
		const double Old = t.FaultIn("engine", "leak");
		if (Old > 0)
		{
			t.SetFault("sump", "leak", std::max(Old, t.FaultIn("sump", "leak")));
			t.SetFault("engine", "leak", 0);
		}
	}
	const double Seal = ShareOf(T, t, RearSeal);
	if (Seal > 0 && !t.IsGone(ClutchSlot(T)))
		t.SetFault(ClutchSlot(T), "oily", Clamp01(t.FaultIn(ClutchSlot(T), "oily") + Seal * OilyPerShare * dt));
	const double Head = ShareOf(T, t, HeadGasket);
	if (Head > 0 && t.Systems.Coolant > 0) t.Systems.OilInCoolant = Clamp01(t.Systems.OilInCoolant + Head * SludgePerShare * dt);
	// (Her water drained right out: the sludge goes with it. A flush is the cure once the gasket is.)
	if (t.Systems.Coolant <= 0.02) t.Systems.OilInCoolant = 0;
}
} // namespace OilLeaks
} // namespace DeadIronSim
