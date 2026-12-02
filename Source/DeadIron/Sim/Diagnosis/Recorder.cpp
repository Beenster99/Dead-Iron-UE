#include "Diagnosis/Recorder.h"

#include <cctype>
#include <cstring>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"

namespace DeadIronDiagnosis
{
namespace RecorderDetail
{
void Observe(const char* Check, const Bench& B, std::vector<Recorded>& Out)
{
	const Observer O = Observers().Find(Check);
	const std::string A = O ? O(B) : std::string();
	if (!A.empty()) Out.push_back({Check, A});
}
} // namespace RecorderDetail
using namespace RecorderDetail;

const char* TestOnHer(const std::string& Check)
{
	static const std::pair<const char*, const char*> Ways[] = {
		{"volts-rest", "Open her battery locker's door and hold the multimeter's probes on her terminals a moment."},
		{"volts-crank", "Keep the multimeter on her terminals while she's cranked for a good few seconds."},
		{"crank", "Hold her key on the starter a good few seconds (or till she fires), then let go."},
		{"smoke-crank", "Crank her a good few seconds: her stack is watched while she turns."},
		{"tank", "Take her filler cap off and look in a moment."},
		{"bleed", "Bonnet up: crack the bleed screw on her fuel filter with the spanner and work the primer."},
		{"bowl", "Bonnet up: look at the glass bowl under her fuel filter a moment."},
		{"starter-damp", "Bonnet up: a hand on her starter motor a moment."},
		{"tyres-look", "The foot pump's gauge on every tyre of hers in turn."},
		{"bar-turn", "Bonnet up: the torque wrench on the crank pulley's nut (where the fan belt goes round at the bottom) a moment."},
		{"plug-look", "Take her spark plugs out (the torque wrench) and look at each in your hand."},
		{"glow-test", "A burnt-out glow plug out of her says so; the meter across them is up to you."},
		// (The engine's, stage D3: Docs/EngineFaults.md "The tests".)
		{"spark-coil", "Bonnet up: the spark tester on a plug lead (or her coil's) a moment while she's cranked."},
		{"timing-light", "Bonnet up: the timing light on her distributor a moment, running."},
		{"oil-gauge", "Bonnet up: the test oil gauge on her oil pump (or filter, or relief valve) a moment, running."},
		{"compression", "Bonnet up: the compression tester on her cylinder head (a plug or injector out) a moment."},
		{"listen-bottom", "Bonnet up: the listening rod on her block a moment, running."},
		{"listen-top", "Bonnet up: the listening rod on her cylinder head a moment, running."},
		{"listen-pump", "Bonnet up: the listening rod on her water pump a moment, running."},
		{"listen-exhaust", "A hand at her exhaust's tail a moment, running."},
		{"hose-feel", "Bonnet up: the thermometer on her top or bottom hose a moment."},
		{"radiator-bubbles", "Bonnet up: look in her radiator's neck a moment, running."},
		{"belt-give", "Bonnet up: a thumb on her fan belt a moment."},
		{"hose-look", "Bonnet up: look along her hoses a moment."},
		{"intake-look", "Bonnet up: look along her intake hose a moment."},
		{"crack-flow", "Bonnet up: the spanner on her fuel line a moment, cranking."},
		{"points-look", "Bonnet up: the feeler gauges in her points (cap and rotor off) a moment."},
		{"condenser-test", "Bonnet up: the multimeter on her condenser a moment, or take it off and look at it."},
		{"air-filter-look", "Take her air filter off and look at it in your hand."},
		{"gauze-look", "Take her tank's gauze out and look at it in your hand."},
		{"oil-filter-look", "Take her oil filter off and look at it in your hand."},
		{"relief-look", "Take her oil pressure relief valve out and look at it in your hand."},
		{"oil-pump-look", "Take her oil pump off and look at it in your hand."},
		{"carb-strip", "Take her carburettor off and look inside it in your hand."},
		{"dist-look", "Take her distributor cap and rotor arm off and look at each in your hand."},
		{"lead-look", "Take her plug leads off and look at each in your hand."},
		{"injector-bench", "Take her injectors out and look at each in your hand."},
	};
	for (const auto& W : Ways)
		if (Check == W.first) return W.second;
	return nullptr;
}

std::vector<Recorded> ReadAt(const std::string& Place, const Bench& Now)
{
	std::vector<Recorded> Out;
	if (!Now.Spec) return Out;
	if (Place == "terminals")
	{
		if (Now.Spec->HasSlot("battery") && !Now.T.Starter) Out.push_back({"volts-rest", VoltsAnswer(DeadIronFix::MultimeterVolts(Now.T))});
	}
	else if (Place == "bowl") Observe("bowl", Now, Out);
	else if (Place == "starter") Observe("starter-damp", Now, Out);
	else if (Place == "tank") Observe("tank", Now, Out);
	else if (Place == "tyres") Observe("tyres-look", Now, Out);
	else
	{
		// The engine's (D3): each place one check.
		static const std::pair<const char*, const char*> Engine[] = {
			{"spark", "spark-coil"}, {"timing", "timing-light"}, {"oilgauge", "oil-gauge"}, {"compression", "compression"},
			{"listen-bottom", "listen-bottom"}, {"listen-top", "listen-top"}, {"listen-pump", "listen-pump"}, {"exhaust", "listen-exhaust"},
			{"thermometer", "hose-feel"}, {"radneck", "radiator-bubbles"}, {"belt", "belt-give"}, {"hoses", "hose-look"},
			{"intake", "intake-look"}, {"crack", "crack-flow"}, {"crankturn", "bar-turn"}, {"feeler", "points-look"}, {"condenser", "condenser-test"},
		};
		for (const auto& E : Engine)
			if (Place == E.first) Observe(E.second, Now, Out);
	}
	return Out;
}

const char* PartTest(const std::string& Tool, const std::string& Slot)
{
	// (Ids come from Unreal's names: a packaged game keeps one spelling of a name, the first made, so "multimeter"
	// can come here "Multimeter" and "wheel0" "Wheel0": matched whatever their case.)
	auto Same = [](const std::string& A, const char* B) {
		size_t i = 0;
		for (; i < A.size() && B[i]; ++i)
			if (std::tolower((unsigned char)A[i]) != std::tolower((unsigned char)B[i])) return false;
		return i == A.size() && !B[i];
	};
	auto Stem = [&](const char* S) {
		const size_t N = std::strlen(S);
		return Slot.size() >= N && Same(Slot.substr(0, N), S);
	};
	if (Same(Tool, "sparkTester") && (Stem("lead") || Stem("plug") || Same(Slot, "coil") || Same(Slot, "distCap"))) return "spark";
	if (Same(Tool, "timingLight") && (Same(Slot, "distributor") || Same(Slot, "engine") || Same(Slot, "fan"))) return "timing";
	if (Same(Tool, "oilGauge") && (Same(Slot, "oilPump") || Same(Slot, "oilFilter") || Same(Slot, "reliefValve"))) return "oilgauge";
	if (Same(Tool, "compressionTester") && (Same(Slot, "cylinderHead") || Stem("plug") || Stem("glow") || Stem("injector"))) return "compression";
	if (Same(Tool, "listeningRod"))
	{
		if (Same(Slot, "engine") || Same(Slot, "sump")) return "listen-bottom";
		if (Same(Slot, "cylinderHead") || Same(Slot, "rockerCover")) return "listen-top";
		if (Same(Slot, "waterPump")) return "listen-pump";
		if (Same(Slot, "exhaust")) return "exhaust";
	}
	if (Same(Tool, "thermometer") && (Same(Slot, "hoseTop") || Same(Slot, "hoseBottom") || Same(Slot, "thermostat") || Same(Slot, "radiator"))) return "thermometer";
	if (Same(Tool, "spanner") && Same(Slot, "fuelLine")) return "crack";
	// (The torque wrench on the crank pulley's nut, where the fan belt goes round at the bottom: turned by hand.)
	if (Same(Tool, "spanner") && Same(Slot, "fanBelt")) return "crankturn";
	if (Same(Tool, "feelerGauges") && (Same(Slot, "points") || Same(Slot, "distributor"))) return "feeler";
	if (Same(Tool, "multimeter") && Same(Slot, "condenser")) return "condenser";
	if (Tool.empty())
	{
		if (Same(Slot, "exhaust")) return "exhaust";
		if (Same(Slot, "radiator")) return "radneck";
		if (Same(Slot, "fanBelt")) return "belt";
		if (Same(Slot, "hoseTop") || Same(Slot, "hoseBottom")) return "hoses";
		if (Same(Slot, "intakeHose")) return "intake";
	}
	return nullptr;
}

bool EnginePartWatch::Out(const VehicleSpec& Spec, const std::string& Slot, const std::function<double(const char*)>& FaultOf, std::vector<Recorded>& Out)
{
	auto Has = [&](const char* F) { return FaultOf(F) > 0.3; };
	auto Look = [&](const char* Check, const char* Fault, const char* Bad, const char* Good) {
		Out.push_back({Check, Has(Fault) ? Bad : Good});
		return true;
	};
	if (Slot == "airFilter") return Look("air-filter-look", "clogged", "clogged", "clean");
	if (Slot == "intakeHose") return Look("intake-look", "split", "split", "sound");
	if (Slot == "tankGauze") return Look("gauze-look", "blocked", "blocked", "clean");
	if (Slot == "oilFilter") return Look("oil-filter-look", "blocked", "blocked", "clean");
	if (Slot == "reliefValve") return Look("relief-look", "stuck", "stuck", "free");
	if (Slot == "oilPump") return Look("oil-pump-look", "worn", "worn", "good");
	if (Slot == "condenser") return Look("condenser-test", "failed", "failed", "good");
	// (Not the points: dirty points are the distributor's fault, not the points' own; the feeler gauges in
	// them on her say.)
	if (Slot == "carburettor")
	{
		Out.push_back({"carb-strip", Has("gummed") ? "gummed" : Has("jet") ? "jet-blocked" : Has("float") ? "float-stuck" : "clean"});
		return true;
	}
	if (Slot == "distCap" || Slot == "rotor")
	{
		const bool bCap = Slot == "distCap";
		if (Has("cracked"))
		{
			Out.push_back({"dist-look", bCap ? "cap-cracked" : "rotor-cracked"});
			return true;
		}
		(bCap ? bCapClean : bRotorClean) = true;
		if (!bCapClean || !bRotorClean) return false;
		Out.push_back({"dist-look", "good"});
		return true;
	}
	// One of a row, one a cylinder: bad says so at once, all out clean says good.
	const int N = std::max(1, Spec.Engine.Cylinders);
	auto Row = [&](const char* StemName, const char* Fault, const char* Check, const char* Bad, std::vector<bool>& Clean) {
		const std::string Stem(StemName);
		if (Slot.size() <= Stem.size() || Slot.compare(0, Stem.size(), Stem) != 0) return false;
		const int c = std::atoi(Slot.c_str() + Stem.size());
		if (c < 0 || c >= N) return false;
		if (Has(Fault))
		{
			Out.push_back({Check, Bad});
			return true;
		}
		if (int(Clean.size()) != N) Clean.assign(size_t(N), false);
		Clean[size_t(c)] = true;
		if (std::find(Clean.begin(), Clean.end(), false) != Clean.end()) return false;
		Out.push_back({Check, "good"});
		return true;
	};
	if (Row("lead", "bad", "lead-look", "bad", Leads)) return true;
	if (Row("injector", "dribble", "injector-bench", "dribbles", Injectors)) return true;
	return false;
}

Recorded Bled(DeadIronFix::EBleed Last) { return {"bleed", BleedAnswer(Last)}; }

bool PlugWatch::Out(const VehicleSpec& Spec, const std::string& Slot, bool bFouled, bool bBurnt, std::vector<Recorded>& Out)
{
	const int N = Spec.Engine.Cylinders;
	for (int c = 0; c < N; c++)
	{
		if (Slot == DeadIronSim::GlowPlace(c) && Spec.HasSlot("glowPlugs"))
		{
			if (!bBurnt) return false;
			Out.push_back({"glow-test", "dead"});
			return true;
		}
		if (Slot != DeadIronSim::PlugPlace(c) || !DeadIronSim::IsPetrol(Spec)) continue;
		if (bFouled)
		{
			Out.push_back({"plug-look", "fouled"});
			return true;
		}
		if (int(Clean.size()) != N) Clean.assign(size_t(N), false);
		Clean[size_t(c)] = true;
		if (std::find(Clean.begin(), Clean.end(), false) != Clean.end()) return false;
		Out.push_back({"plug-look", "clean"});
		return true;
	}
	return false;
}

bool CrankWatch::Step(const VehicleSpec& Spec, const FixSpec& Fix, const TruckState& T, bool bStarter, bool bMeterOn, double Dt, std::vector<Recorded>& Out)
{
	if (bStarter)
	{
		if (!bOn || bLetGo)
		{
			// A new crank (pressed again while settling starts over).
			bOn = true;
			bLetGo = false;
			bMeter = true;
			Held = 0;
			After = 0;
			C = Bench::Crank();
		}
		Held += Dt;
		bMeter = bMeter && bMeterOn;
		C.MinVolts = std::min(C.MinVolts, DeadIronFix::MultimeterVolts(T));
		const DeadIronFix::Smoke S = DeadIronFix::ExhaustSmoke(Fix, T);
		C.MaxWhite = std::max(C.MaxWhite, S.White);
		C.MaxBlack = std::max(C.MaxBlack, S.Black);
		C.MaxRpm = std::max(C.MaxRpm, std::fabs(T.Engine.Rpm));
		if (T.Engine.Running) C.bFired = true;
		return false;
	}
	if (!bOn) return false;
	if (!bLetGo)
	{
		bLetGo = true;
		After = 0;
		if (T.Engine.Running) C.bFired = true;
	}
	After += Dt;
	if (After < Settle) return false;
	bOn = false;
	C.bRunning = T.Engine.Running;
	if (!C.bFired && Held < MinCrank) return false;
	Out.push_back({"crank", CrankAnswer(C, Spec)});
	Out.push_back({"smoke-crank", SmokeAnswer(C.MaxWhite, C.MaxBlack)});
	if (bMeter && Spec.HasSlot("battery")) Out.push_back({"volts-crank", CrankVoltsAnswer(C.MinVolts)});
	return true;
}
} // namespace DeadIronDiagnosis
