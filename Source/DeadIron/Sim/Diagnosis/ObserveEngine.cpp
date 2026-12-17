// The engine area's observers for the fault-finding charts (Data/Diagnosis/engine.json, fault-finding
// stage D3, Docs/EngineFaults.md): each does its test on a copy of the bench, as a player does it with the
// new test tools (spark tester, timing light, feeler gauges, oil gauge, listening rod, thermometer) or by
// eye, and says what the player would find. The readings are Fix/EngineTests.h's (the game's recorder
// calls the same ones when the player really does the test), so the board and its proof can't disagree.
//
// Each test is done as its ask tells the player to do it: the spark tester with her batteries good (a
// booster on if they aren't), the oil gauge and hoses with her hot, a pipe cracked with fuel in her tank.
// So each reads its own part, and what another fault does elsewhere doesn't leak into it.
#include <algorithm>
#include <cmath>

#include "Diagnosis/Observe.h"
#include "Fix/EngineTests.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/EngineParts.h"

namespace DeadIronDiagnosis
{
using namespace DeadIronFix;

namespace ObserveEngineDetail
{
bool Has(const Bench& B, const char* Slot) { return B.Spec->HasSlot(Slot); }
bool Petrol(const Bench& B) { return B.HasEngine() && B.Petrol(); }
bool Diesel(const Bench& B) { return B.HasEngine() && !B.Petrol(); }
int Cyls(const Bench& B) { return std::max(1, B.Spec->Engine.Cylinders); }

// Her, hot from a run (her water over her thermostat's full opening), master on.
TruckState Hot(const Bench& B)
{
	TruckState T = B.T;
	T.Systems.Temp = std::max(T.Systems.Temp, B.Spec->Cooling.Thermostat1 + 5);
	T.Master = true;
	return T;
}

// Volts at her coil with good batteries (or a booster on): well over where her spark starts to fade.
double GoodVolts(const Bench& B) { return B.Spec->Engine.Ignition.Spark.LowVolts + 4; }

bool Seen(const TruckState& T, const char* Slot, const char* Fault) { return !T.IsGone(Slot) && T.FaultIn(Slot, Fault) > 0.3; }

bool AnyOn(const Bench& B, const char* Stem, const char* Fault)
{
	for (int c = 0; c < Cyls(B); c++)
		if (Seen(B.T, (std::string(Stem) + std::to_string(c)).c_str(), Fault)) return true;
	return false;
}

// ---- a petrol engine's ignition ----
std::string SparkCoil(const Bench& B)
{
	if (!Petrol(B)) return "";
	const TruckState T = Hot(B);
	return SparkName(SparkTesterCoil(*B.Fix, T, GoodVolts(B)));
}

std::string DistLook(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "distCap")) return "";
	if (Seen(B.T, "distCap", "cracked")) return "cap-cracked";
	if (Seen(B.T, "rotor", "cracked")) return "rotor-cracked";
	return "good";
}

std::string LeadLook(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "leads")) return "";
	return AnyOn(B, "lead", "bad") ? "bad" : "good";
}

std::string PointsLook(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "points")) return "";
	return PointsPitted(B.T) ? "pitted" : "good";
}

std::string CondenserTest(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "condenser")) return "";
	return Seen(B.T, "condenser", "failed") ? "failed" : "good";
}

std::string TimingLight(const Bench& B)
{
	if (!Petrol(B)) return "";
	return DeadIronSim::TimingRetard(*B.Spec, B.T) > 3 ? "late" : "on-mark";
}

std::string CarbStrip(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "carburettor")) return "";
	if (Seen(B.T, "carburettor", "gummed")) return "gummed";
	if (Seen(B.T, "carburettor", "jet")) return "jet-blocked";
	if (Seen(B.T, "carburettor", "float")) return "float-stuck";
	return "clean";
}

// ---- air ----
std::string AirFilterLook(const Bench& B) { return Has(B, "airFilter") ? (Seen(B.T, "airFilter", "clogged") ? "clogged" : "clean") : ""; }
std::string IntakeLook(const Bench& B) { return Has(B, "intakeHose") ? (Seen(B.T, "intakeHose", "split") ? "split" : "sound") : ""; }

// ---- fuel ----
// A pipe cracked at her filter or carburettor, fuel in her tank, cranking: how it comes.
std::string CrackFlowCheck(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "fuelLine")) return "";
	const TruckState& T = B.T;
	if (T.IsGone("fuelPump") || T.IsGone("fuelLine") || T.IsGone("tankGauze") || DeadIronSim::FuelPumpDead(T)) return "none";
	if (CrackFroth(T)) return "froth";
	using namespace DeadIronSim::EngineFaultTuning;
	// (What reaches the cracked pipe at the filter: pump, gauze and line, V3's crushed line too; not past the filter.)
	const double Supply = DeadIronSim::FuelToFilter(*B.Spec, T);
	return Supply < 0.6 ? "weak" : "strong";
}

std::string GauzeLook(const Bench& B) { return Has(B, "tankGauze") ? (Seen(B.T, "tankGauze", "blocked") ? "blocked" : "clean") : ""; }

std::string InjectorBench(const Bench& B)
{
	if (!Diesel(B) || !Has(B, "injectors")) return "";
	return AnyOn(B, "injector", "dribble") ? "dribbles" : "good";
}

// ---- oil pressure ----
// The test gauge in her gallery, hot: at tick-over and revved.
std::string OilGauge(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "oilPump")) return "";
	const TruckState T = Hot(B);
	const auto& K = *B.Spec;
	const double Idle = DeadIronSim::OilPressureFaults(K, T, K.Oil.BarAtIdle, K.Engine.IdleRpm);
	const double Revved = DeadIronSim::OilPressureFaults(K, T, K.Oil.ReliefBar, K.Engine.MaxRpm);
	const std::string AtIdle = OilGaugeAnswer(*B.Fix, Idle, false);
	if (AtIdle == "none") return "none";
	if (AtIdle == "low") return "low-idle";
	return std::string(OilGaugeAnswer(*B.Fix, Revved, true)) == "good" ? "good" : "low-revved";
}

std::string OilFilterLook(const Bench& B) { return Has(B, "oilFilter") ? (Seen(B.T, "oilFilter", "blocked") ? "blocked" : "clean") : ""; }
std::string ReliefLook(const Bench& B) { return Has(B, "reliefValve") ? (Seen(B.T, "reliefValve", "stuck") ? "stuck" : "free") : ""; }
std::string OilPumpLook(const Bench& B) { return Has(B, "oilPump") ? (Seen(B.T, "oilPump", "worn") ? "worn" : "good") : ""; }

// ---- the engine's health, by ear ----
std::string ListenBottom(const Bench& B)
{
	if (!B.HasEngine()) return "";
	return DeadIronSim::BearingWear(B.T) > 0.3 ? "knock" : "quiet";
}

std::string ListenTop(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "cylinderHead")) return "";
	if (Seen(B.T, "cylinderHead", "sticking")) return "tap";
	// (Gunner) Worn cam followers: every valve's clearance opens up, a clatter warm or cold.
	return Seen(B.T, "engine", "followers") ? "clatter" : "quiet";
}

std::string ListenExhaust(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "cylinderHead")) return "";
	for (int c = 0; c < Cyls(B); c++)
		if (B.T.FaultIn("cylinderHead", ("valve" + std::to_string(c)).c_str()) > 0.3) return "puff";
	return "even";
}

std::string RadiatorBubblesCheck(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "cylinderHead") || !Has(B, "radiator")) return "";
	return DeadIronSim::GasketBetween(*B.Spec, B.T) >= 0 ? "bubbles" : "none";
}

// ---- cooling ----
// Her top and bottom hoses felt once she should be hot, and while she warms.
std::string HoseFeel(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "thermostat")) return "";
	const double HotOpen = DeadIronSim::ThermostatOpen(*B.Spec, B.T, 1.0);
	const double ColdOpen = DeadIronSim::ThermostatOpen(*B.Spec, B.T, 0.0);
	if (HotOpen < 0.3) return "bottom-cold";
	if (ColdOpen > 0.5) return "never-hot";
	return "normal";
}

std::string ListenPump(const Bench& B) { return Has(B, "waterPump") ? (Seen(B.T, "waterPump", "failed") ? "whine" : "quiet") : ""; }

std::string BeltGive(const Bench& B)
{
	if (!Has(B, "fanBelt")) return "";
	const double Mm = BeltGiveMm(B.T);
	return Mm < 0 ? "none" : Mm > 20 ? "slack" : "good";
}

std::string HoseLook(const Bench& B)
{
	if (!Has(B, "hoseTop")) return "";
	return Seen(B.T, "hoseTop", "perished") || Seen(B.T, "hoseBottom", "perished") ? "wet" : "dry";
}
// ---- the V3 pilot's (Docs/V3.md M3b) ----
std::string FuelLineLook(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "fuelLine")) return "";
	return Seen(B.T, "fuelLine", "crushed") ? "crushed" : Seen(B.T, "fuelLine", "perished") ? "perished" : "sound";
}
// Bled, the stop pushed in, an injector's pipe union cracked, and cranked: does fuel spurt from it each turn?
std::string UnionCrack(const Bench& B)
{
	if (!Diesel(B) || !Has(B, "injection") || !Has(B, "injectors")) return "";
	const TruckState& T = B.T;
	const bool bFed = T.Systems.Tank > 0.5 && !T.IsGone("injection") && !T.IsGone("fuelPump") && !T.IsGone("fuelLine") && !T.IsGone("tankGauze") && !T.IsGone("fuelFilter");
	return bFed && !DeadIronSim::InjectionFailed(*B.Spec, T) ? "spurts" : "none";
}
std::string FuelFilterLook(const Bench& B) { return B.HasEngine() && Has(B, "fuelFilter") ? (Seen(B.T, "fuelFilter", "blocked") ? "blocked" : "clean") : ""; }
std::string PumpWeep(const Bench& B) { return B.HasEngine() && Has(B, "waterPump") ? (Seen(B.T, "waterPump", "leaking") ? "weeping" : "dry") : ""; }
std::string FinsLook(const Bench& B) { return B.HasEngine() && Has(B, "radiator") ? (Seen(B.T, "radiator", "fins") ? "packed" : "clear") : ""; }
std::string SumpLook(const Bench& B) { return B.HasEngine() && Has(B, "sump") && Has(B, "oilPump") ? (Seen(B.T, "sump", "pickup") ? "sludged" : "clean") : ""; }
// ---- the Morvern Gunner's (Docs/NewVehicles.md N2b) ----
// The listening rod on her fuel pump, the master on, cranking: does it tick as it pumps?
std::string FuelPumpListen(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "fuelPump")) return "";
	if (B.T.IsGone("fuelPump")) return "silent";
	return DeadIronSim::FuelPumpDead(B.T) ? "silent" : "pumping";
}
// Her air filter off, ticking over: blip the throttle and watch the carburettor's piston.
std::string CarbPiston(const Bench& B)
{
	if (!Petrol(B) || !Has(B, "carburettor")) return "";
	return Seen(B.T, "carburettor", "diaphragm") ? "stays" : "lifts";
}
// The torch on her exhaust manifold's joint at the head.
std::string ManifoldLook(const Bench& B)
{
	if (!B.HasEngine() || !Has(B, "cylinderHead")) return "";
	return DeadIronSim::ManifoldBlow(B.T) > 0.3 ? "sooty" : "clean";
}
} // namespace ObserveEngineDetail
using namespace ObserveEngineDetail;

void AddEngineObservers(ObserverTable& T)
{
	T.Add("spark-coil", &SparkCoil);
	T.Add("dist-look", &DistLook);
	T.Add("lead-look", &LeadLook);
	T.Add("points-look", &PointsLook);
	T.Add("condenser-test", &CondenserTest);
	T.Add("timing-light", &TimingLight);
	T.Add("carb-strip", &CarbStrip);
	T.Add("air-filter-look", &AirFilterLook);
	T.Add("intake-look", &IntakeLook);
	T.Add("crack-flow", &CrackFlowCheck);
	T.Add("gauze-look", &GauzeLook);
	T.Add("injector-bench", &InjectorBench);
	T.Add("oil-gauge", &OilGauge);
	T.Add("oil-filter-look", &OilFilterLook);
	T.Add("relief-look", &ReliefLook);
	T.Add("oil-pump-look", &OilPumpLook);
	T.Add("listen-bottom", &ListenBottom);
	T.Add("listen-top", &ListenTop);
	T.Add("listen-exhaust", &ListenExhaust);
	T.Add("radiator-bubbles", &RadiatorBubblesCheck);
	T.Add("hose-feel", &HoseFeel);
	T.Add("listen-pump", &ListenPump);
	T.Add("belt-give", &BeltGive);
	T.Add("hose-look", &HoseLook);
	T.Add("fuel-line-look", &FuelLineLook);
	T.Add("fuel-filter-look", &FuelFilterLook);
	T.Add("union-crack", &UnionCrack);
	T.Add("pump-weep", &PumpWeep);
	T.Add("fins-look", &FinsLook);
	T.Add("sump-look", &SumpLook);
	T.Add("fuel-pump-listen", &FuelPumpListen);
	T.Add("carb-piston", &CarbPiston);
	T.Add("manifold-look", &ManifoldLook);
}

int SparkSeen(const Bench& B)
{
	using namespace ObserveEngineDetail;
	if (!Petrol(B)) return -1;
	const TruckState T = Hot(B);
	return int(SparkTesterCoil(*B.Fix, T, GoodVolts(B)));
}
} // namespace DeadIronDiagnosis
