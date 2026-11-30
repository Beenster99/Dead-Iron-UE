// The core chart's observers (Data/Diagnosis/core.json): each does its test on a copy of the bench, as
// a player does it, and says what the player would find. An observer may read anything the test itself
// shows (the meter's volts, the bowl's water, whether the engine turns by hand), never her fault list.
#include <algorithm>
#include <cmath>

#include "Diagnosis/Observe.h"
#include "Vehicle/EngineModel.h"

namespace DeadIronDiagnosis
{
using namespace DeadIronFix;

// ---- classifiers (shared with the game's recorder) ----

const char* VoltsAnswer(double Volts) { return Volts >= 24.0 ? "good" : "low"; }
const char* CrankVoltsAnswer(double MinVolts) { return MinVolts >= 12.0 ? "holds" : "collapses"; }

const char* CrankAnswer(const Bench::Crank& C, const VehicleSpec& Spec)
{
	if (C.bFired) return C.bRunning ? "fires" : "dies";
	if (C.MaxRpm < 20) return "none";
	// Too slow to fire: under half the speed her starter spins free at (a sound one cranks her at 60 % or more).
	const double Want = Spec.Engine.Starter.FreeRpm > 0 ? Spec.Engine.Starter.FreeRpm : 160;
	return C.MaxRpm < 0.5 * Want ? "slow" : "spins";
}

const char* SmokeAnswer(double White, double Black) { return std::max(White, Black) < 0.05 ? "none" : "smoke"; }

const char* BleedAnswer(EBleed Last)
{
	switch (Last)
	{
	case EBleed::Fuel: return "fuel";
	case EBleed::Air:
	case EBleed::Froth: return "air";
	default: return "nothing";
	}
}

const char* BowlAnswer(double Water) { return Water > 0.05 ? "water" : "clear"; }
const char* DampAnswer(double Damp) { return Damp > 0.15 ? "wet" : "dry"; }
const char* TankAnswer(double Litres) { return Litres > 0.5 ? "fuel" : "dry"; }

const char* TyreAnswer(double Pressure, bool bTyreOn, bool bRimCracked)
{
	if (bRimCracked) return "cracked-rim";
	if (!bTyreOn) return "no-tyre";
	if (Pressure < 0.15) return "flat";
	if (Pressure < 0.8) return "low";
	return "up";
}

const char* CompressionAnswer(double Worst, double Sound) { return Worst >= 0.8 * Sound ? "good" : "low"; }

const char* UnderAnswer(double OilPerHour, double WaterPerHour)
{
	const bool bOil = OilPerHour > 1e-4, bWater = WaterPerHour > 1e-4;
	return bOil && bWater ? "both" : bOil ? "oil" : bWater ? "water" : "dry";
}

namespace ObserveCoreDetail
{
std::string Crank(const Bench& B0)
{
	if (!B0.HasEngine()) return "";
	Bench B = B0;
	return CrankAnswer(B.TryStart(), *B.Spec);
}

std::string VoltsRest(const Bench& B0)
{
	if (!B0.Spec->HasSlot("battery")) return "";
	Bench B = B0;
	B.T.Starter = false;
	B.Run(0.5);
	return VoltsAnswer(MultimeterVolts(B.T));
}

std::string VoltsCrank(const Bench& B0)
{
	if (!B0.HasEngine() || !B0.Spec->HasSlot("battery")) return "";
	Bench B = B0;
	return CrankVoltsAnswer(B.TryStart(2).MinVolts);
}

std::string SmokeCrank(const Bench& B0)
{
	if (!B0.HasEngine()) return "";
	Bench B = B0;
	const Bench::Crank C = B.TryStart();
	return SmokeAnswer(C.MaxWhite, C.MaxBlack);
}

std::string Tank(const Bench& B) { return TankAnswer(B.T.Systems.Tank); }

std::string Bleed(const Bench& B0)
{
	if (!B0.HasEngine() || B0.Petrol()) return "";
	Bench B = B0;
	B.F.bBonnetOpen = true;
	SetBleed(B.T, B.F, true);
	EBleed Last = EBleed::Nothing;
	for (int k = 0; k < 3; k++) Last = PrimerStroke(*B.Fix, B.T, B.F, 1);
	return BleedAnswer(Last);
}

std::string Bowl(const Bench& B) { return B.Spec->HasSlot("fuelFilter") ? BowlAnswer(BowlWater(B.T)) : ""; }

std::string StopLever(const Bench& B0)
{
	if (!B0.Spec->HasSlot("injection")) return "";
	// Pull the knob out, then push it in, and watch the lever on the pump.
	Bench B = B0;
	B.T.Master = true;
	B.T.Stop = true;
	B.Run(0.5);
	const double Out = B.T.Systems.StopLever;
	B.T.Stop = false;
	B.Run(0.5);
	return std::fabs(B.T.Systems.StopLever - Out) > 0.3 || (B.T.Systems.StopLever < 0.5 && !B.T.Systems.StopSeized) ? "moves" : "stuck";
}

std::string StarterDampCheck(const Bench& B) { return B.Spec->HasSlot("starter") ? DampAnswer(StarterDamp(B.T)) : ""; }

// A bar on the crank pulley: the engine turns by hand unless it is seized or full of water.
std::string BarTurn(const Bench& B)
{
	if (!B.HasEngine()) return "";
	const double LockAt = B.Spec->Engine.Drown.LockAt;
	const bool bLocked = B.T.FaultIn("engine", "seized") > 0.5 || (B.T.FaultIn("engine", "water") >= LockAt && !B.T.Systems.Cracked);
	return bLocked ? "locked" : "turns";
}

// Her cylinders opened (injector pipes cracked, or the plugs out) and turned over: water spurts out of a drowned one.
std::string CylinderWater(const Bench& B)
{
	if (!B.HasEngine()) return "";
	return B.T.FaultIn("engine", "water") > 0.02 ? "water" : "nothing";
}

std::string PlugLook(const Bench& B)
{
	if (!B.HasEngine() || !B.Petrol()) return "";
	for (int c = 0; c < B.Spec->Engine.Cylinders; c++)
		if (B.T.FaultIn(DeadIronSim::PlugPlace(c).c_str(), "fouled") > 0.5) return "fouled";
	return "clean";
}

// The multimeter across each glow plug: a burnt-out one reads open.
std::string GlowTest(const Bench& B)
{
	if (!B.Spec->HasSlot("glowPlugs")) return "";
	for (int c = 0; c < B.Spec->Engine.Cylinders; c++)
		if (!DeadIronSim::GlowWorks(*B.Spec, B.T, c)) return "dead";
	return "good";
}

std::string Compression(const Bench& B)
{
	if (!B.HasEngine()) return "";
	const double Rpm = B.Fix->CompressionFullAt;
	const double Sound = B.Fix->CompressionSound;
	double Worst = Sound;
	for (int c = 0; c < B.Spec->Engine.Cylinders; c++) Worst = std::min(Worst, CompressionAt(*B.Fix, B.T, c, Rpm));
	return CompressionAnswer(Worst, Sound);
}

// Started and put in first, handbrake off, clutch out gently for a few seconds.
std::string Drive(const Bench& B0)
{
	if (!B0.HasEngine()) return "";
	Bench B = B0;
	const Bench::Crank C = B.TryStart();
	if (!C.bRunning) return "";
	B.T.Handbrake = false;
	B.T.Gear = 1;
	B.T.Throttle = 0.5;
	const DeadIronSim::V3 From = B.T.Pos;
	double MaxRpm = 0;
	for (int k = 0; k < 6 * 60; k++)
	{
		B.Run(1.0 / 60);
		MaxRpm = std::max(MaxRpm, std::fabs(B.T.Engine.Rpm));
	}
	const DeadIronSim::V3 D = B.T.Pos - From;
	const double Moved = std::sqrt(D.x * D.x + D.z * D.z);
	if (Moved < 0.5) return B.T.Engine.Running ? "revs-nothing" : "stalls";
	return Moved < 4.0 ? "drags" : "drives";
}

// Jacked up, the driven wheels spun by hand: a seized brake holds its wheel.
std::string WheelsSpin(const Bench& B)
{
	if (B.T.Wheels.empty() || B.Spec->Tracked) return "";
	for (const auto& W : B.T.Wheels)
		if (W.Seized > 0.5) return "stuck";
	return "free";
}

// The handbrake lever pulled up: it bites firmly after a few clicks, or comes right up (its linkage slack).
std::string HandbrakeHold(const Bench& B)
{
	if (!B.Spec->HasSlot("axleRear")) return "";
	return B.T.FaultIn("axleRear", "slack") > 0.5 ? "right-up" : "bites";
}

std::string TyresLook(const Bench& B)
{
	if (B.Spec->Tracked || !B.Spec->HasSlot("wheel")) return "";
	// The worst wheel she has, as you walk round her.
	static const char* Rank[] = {"up", "low", "flat", "no-tyre", "cracked-rim"};
	int Worst = 0;
	for (size_t i = 0; i < B.T.Wheels.size(); i++)
	{
		const std::string Slot = "wheel" + std::to_string(i);
		const char* A = TyreAnswer(B.T.Wheels[i].Pressure, B.T.FaultIn(Slot.c_str(), "noTyre") < 0.5, B.T.FaultIn(Slot.c_str(), "broken") > 0.5);
		for (int r = 0; r < 5; r++)
			if (std::string(Rank[r]) == A) Worst = std::max(Worst, r);
	}
	return Rank[Worst];
}

// The foot pump on the worst tyre, then a few minutes: holds, leaks down, or won't take air at all.
std::string PumpHold(const Bench& B0)
{
	if (B0.Spec->Tracked || B0.T.Wheels.empty()) return "";
	Bench B = B0;
	int Worst = 0;
	for (size_t i = 0; i < B.T.Wheels.size(); i++)
	{
		const std::string Slot = "wheel" + std::to_string(i);
		if (B.T.FaultIn(Slot.c_str(), "noTyre") > 0.5 || B.T.FaultIn(Slot.c_str(), "broken") > 0.5) return "wont-take";
		if (B.T.Wheels[i].Pressure < B.T.Wheels[Worst].Pressure) Worst = int(i);
	}
	for (int k = 0; k < 400 && B.T.Wheels[Worst].Pressure < 1; k++) Inflate(*B.Fix, B.T, Worst, 0.5);
	const double Full = B.T.Wheels[Worst].Pressure;
	B.Run(120);
	return Full - B.T.Wheels[Worst].Pressure > 0.03 ? "leaks-down" : "holds";
}

std::string Under(const Bench& B)
{
	if (!B.HasEngine()) return "dry";
	// What drips while she stands, and while she runs a while (oil weeps standing; a radiator once hot).
	Bench R = B;
	double Oil = DeadIronSim::OilLeakShare(*R.Spec, R.T), Water = DeadIronSim::CoolantLeakShare(*R.Spec, R.T);
	const Bench::Crank C = R.TryStart();
	if (C.bRunning)
	{
		R.Run(30);
		Oil = std::max(Oil, DeadIronSim::OilLeakShare(*R.Spec, R.T));
		Water = std::max(Water, DeadIronSim::CoolantLeakShare(*R.Spec, R.T));
	}
	return UnderAnswer(Oil * 3600, Water * 3600);
}
} // namespace ObserveCoreDetail
using namespace ObserveCoreDetail;

void AddCoreObservers(ObserverTable& T)
{
	T.Add("crank", &Crank);
	T.Add("volts-rest", &VoltsRest);
	T.Add("volts-crank", &VoltsCrank);
	T.Add("smoke-crank", &SmokeCrank);
	T.Add("tank", &Tank);
	T.Add("bleed", &Bleed);
	T.Add("bowl", &Bowl);
	T.Add("stop-lever", &StopLever);
	T.Add("starter-damp", &StarterDampCheck);
	T.Add("bar-turn", &BarTurn);
	T.Add("cylinder-water", &CylinderWater);
	T.Add("plug-look", &PlugLook);
	T.Add("glow-test", &GlowTest);
	T.Add("compression", &Compression);
	T.Add("drive", &Drive);
	T.Add("wheels-spin", &WheelsSpin);
	T.Add("handbrake-hold", &HandbrakeHold);
	T.Add("tyres-look", &TyresLook);
	T.Add("pump-hold", &PumpHold);
	T.Add("under", &Under);
}
} // namespace DeadIronDiagnosis
