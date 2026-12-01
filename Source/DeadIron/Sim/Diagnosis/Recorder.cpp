#include "Diagnosis/Recorder.h"

#include <algorithm>
#include <cmath>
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
		{"volts-rest", "Lift her battery locker's lid and hold the multimeter's probes on her terminals a moment."},
		{"volts-crank", "Keep the multimeter on her terminals while she's cranked for a good few seconds."},
		{"crank", "Hold her key on the starter a good few seconds (or till she fires), then let go."},
		{"smoke-crank", "Crank her a good few seconds: her stack is watched while she turns."},
		{"tank", "Take her filler cap off and look in a moment."},
		{"bleed", "Bonnet up: crack the bleed screw on her fuel filter with the spanner and work the primer."},
		{"bowl", "Bonnet up: look at the glass bowl under her fuel filter a moment."},
		{"starter-damp", "Bonnet up: a hand on her starter motor a moment."},
		{"tyres-look", "The foot pump's gauge on every tyre of hers in turn."},
		{"plug-look", "Take her spark plugs out (the torque wrench) and look at each in your hand."},
		{"glow-test", "A burnt-out glow plug out of her says so; the meter across them is up to you."},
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
	return Out;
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
