// The special machines' faults (fault-finding stage D5: Source/DeadIron/Sim/Fix/MachineRules.h and
// MachineFaults.inl): each dealt onto a kind that has the machine, seen in the readings, and mended by its
// spare or by hands; the winch's faults in the real winch (Sim/Recovery); a worn sprocket throwing a slack
// track sooner in the real truck sim; and the machines chart (Data/Diagnosis/machines.json) worked through
// for every one of its suspects, the way the board's guided mode asks, answering with the same readings
// the game shows, ending at the fault that was dealt. (The board's own solver, SimTest/Diagnosis, does the
// same on every kind with the game's observers; this keeps the machines' chart honest on its own.)
// Docs/Diagnosis.md "Special machines (D5)".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/MachineRules.h"
#include "Recovery/Recovery.h"
#include "Recovery/RecoveryTuning.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;
namespace M = DeadIronFix::Machine;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Kind
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	std::unique_ptr<TruckSim> Sim;
	bool Load(const std::string& Id)
	{
		std::string E;
		const std::string Path = "Data/Sim/Vehicles/" + Id + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E))
		{
			std::printf("  can't load %s: %s\n", Id.c_str(), E.c_str());
			return false;
		}
		FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E);
		Fix.Truck = &Spec;
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
};

Flat Ground;
std::mt19937 Rng{4321};
double U01()
{
	return std::uniform_real_distribution<double>(0, 1)(Rng);
}

TruckState Dealt(Kind& K, const char* Fault)
{
	TruckState T = K.Sim->NewTruck("truck-1", 0, 0, 0, Ground);
	FixState F;
	if (const FaultDef* D = FaultById(Fault)) D->Deal(T, F, K.Fix, U01);
	return T;
}

bool Present(Kind& K, const TruckState& T, const char* Fault)
{
	const FaultDef* D = FaultById(Fault);
	FixState F;
	return D && D->Present(T, F, K.Fix) > 0;
}

// ---- the chart, worked through ----

struct Bench
{
	const VehicleSpec* Spec = nullptr;
	std::vector<std::string> Upgrades;
	TruckState T;
};

// What each check reads on the truck (the same classifiers the game's hands show).
const std::map<std::string, std::function<std::string(const Bench&)>>& Observers()
{
	static const std::map<std::string, std::function<std::string(const Bench&)>> O = {
		{"track-lying", [](const Bench& B) { return M::Read::TrackLying(B.T, M::Read::TrackSide(B.T)); }},
		{"track-sag", [](const Bench& B) { return M::Read::SagAnswer(M::TrackSag(B.T, M::Read::TrackSide(B.T))); }},
		{"tensioner-holds", [](const Bench& B) { return M::Read::TensionerHolds(B.T, M::Read::TrackSide(B.T)); }},
		{"sprocket-teeth", [](const Bench& B) { return M::Read::SprocketTeeth(B.T, M::Read::TrackSide(B.T)); }},
		{"hub-heat", [](const Bench& B) { return M::Read::HubHeat(B.T); }},
		{"pto-shaft", [](const Bench& B) { return M::Read::PtoShaft(B.T); }},
		{"winch-drum", [](const Bench& B) {
			 return M::Read::WinchDrum(B.T, std::find(B.Upgrades.begin(), B.Upgrades.end(), "winchElectric") != B.Upgrades.end());
		 }},
		{"cable-strands", [](const Bench& B) { return M::Read::CableStrands(B.T); }},
		{"winch-slip", [](const Bench& B) { return M::Read::WinchSlip(B.T); }},
		{"ram-look", [](const Bench& B) { return M::Read::RamLook(B.T); }},
		{"crane-hold", [](const Bench& B) { return M::Read::CraneHold(B.T); }},
		{"crane-lift", [](const Bench& B) { return M::Read::CraneLift(B.T); }},
		{"legs-drop", [](const Bench& B) { return M::Read::LegsDrop(B.T); }},
		{"drawbar-play", [](const Bench& B) { return M::Read::DrawbarPlay(B.T); }},
		{"plug-pins", [](const Bench& B) { return M::Read::PlugPins(B.T); }},
		{"air-hiss", [](const Bench& B) { return M::Read::AirHissAt(B.T); }},
		{"kit-fuse", [](const Bench& B) { return M::Read::KitFuse(B.T); }},
	};
	return O;
}

// A needs list holding on a bench (the words the machines chart uses).
bool Holds(const Json* Needs, const Bench& B)
{
	if (!Needs) return true;
	for (const Json& N : Needs->A)
	{
		const std::string W = N.S;
		bool Ok = false;
		if (W == "tracks") Ok = B.Spec->Tracked;
		else if (W == "trailer") Ok = !B.Spec->HasSlot("engine");
		else if (W == "engine") Ok = B.Spec->HasSlot("engine");
		else if (W.rfind("slot:", 0) == 0) Ok = B.Spec->HasSlot(W.substr(5));
		else if (W.rfind("kind:", 0) == 0) Ok = B.Spec->Id == W.substr(5);
		else if (W.rfind("upgrade:", 0) == 0)
		{
			std::string Rest = W.substr(8);
			for (size_t At = 0; At <= Rest.size();)
			{
				const size_t Bar = Rest.find('|', At);
				const std::string One = Rest.substr(At, Bar == std::string::npos ? std::string::npos : Bar - At);
				if (std::find(B.Upgrades.begin(), B.Upgrades.end(), One) != B.Upgrades.end()) Ok = true;
				if (Bar == std::string::npos) break;
				At = Bar + 1;
			}
		}
		if (!Ok) return false;
	}
	return true;
}

// The kind each suspect is played on.
std::string KindFor(const std::string& Fault)
{
	static const std::set<std::string> Tracks = {"thrownTrack", "brokenTrack", "slackTrack", "wornSprocket", "seizedRoadWheel"};
	static const std::set<std::string> Trailer = {"wornTowEye", "corrodedTrailerPlug"};
	if (Tracks.count(Fault)) return "thane";
	if (Trailer.count(Fault)) return "sixty";
	return "ranger";
}
} // namespace

// The special machines' faults (stage D5).
static const char* All[] = {"thrownTrack", "brokenTrack", "seizedRoadWheel", "slackTrack", "wornSprocket", "shearedWinchPin", "wornPtoSelector", "wornWinchClutch",
		"frayedWinchCable", "burntWinchSolenoid", "leakingCraneRam", "wornCranePump", "stuckLegValve", "wornTowEye", "corrodedTrailerPlug", "leakingAirLine",
		"blownKitFuse"};

int main()
{
	std::map<std::string, std::unique_ptr<Kind>> Kinds;
	for (const char* Id : {"thane", "ranger", "sixty", "boxtrailer", "scout", "colossus"})
	{
		auto K = std::make_unique<Kind>();
		if (!SIMTEST_CHECK(K->Load(Id), (std::string(Id) + "'s numbers load").c_str())) return SimTest::Finish("machines_test");
		Kinds[Id] = std::move(K);
	}
	Kind& Thane = *Kinds["thane"];
	Kind& Ranger = *Kinds["ranger"];
	Kind& Sixty = *Kinds["sixty"];

	SIMTEST_SECTION("The special machines' faults, and where they can be had");
	{
		int Missing = 0;
		for (const char* F : All)
			if (!FaultById(F) || !FaultById(F)->bModelled) Missing++;
		SIMTEST_CHECK(Missing == 0, "all seventeen are faults the sim models (the tracks' three are dealt now too)");
		SIMTEST_CHECK(FaultApplies(*FaultById("slackTrack"), Thane.Spec) && !FaultApplies(*FaultById("slackTrack"), Ranger.Spec), "a slack track only on the tank");
		SIMTEST_CHECK(FaultApplies(*FaultById("shearedWinchPin"), Ranger.Spec) && !FaultApplies(*FaultById("shearedWinchPin"), Sixty.Spec), "a winch's shear pin on a truck, not on a trailer");
		SIMTEST_CHECK(FaultApplies(*FaultById("wornTowEye"), Sixty.Spec) && FaultApplies(*FaultById("corrodedTrailerPlug"), *&Kinds["boxtrailer"]->Spec) &&
						  !FaultApplies(*FaultById("wornTowEye"), Ranger.Spec),
			"a towing eye and a trailer plug on both trailers, not on a truck");
		SIMTEST_CHECK(!FaultById("leakingCraneRam")->bEstate && !FaultById("blownKitFuse")->bEstate && !FaultById("burntWinchSolenoid")->bEstate,
			"faults on fitted kit are never dealt onto an estate wreck (she may not have the kit)");
		SIMTEST_CHECK(ConditionFits("slackTrack", Thane.Spec) && !ConditionFits("slackTrack", Ranger.Spec) && ConditionFits("shearPin", Ranger.Spec) &&
						  ConditionFits("towEye", Sixty.Spec),
			"their conditions fit the kinds that have them");
		int NotDealt = 0;
		for (const char* F : All)
		{
			Kind& K = *Kinds[KindFor(F)];
			TruckState T = Dealt(K, F);
			if (!Present(K, T, F))
			{
				std::printf("  %s: not there once dealt\n", F);
				NotDealt++;
			}
		}
		SIMTEST_CHECK(NotDealt == 0, "each, dealt onto a new truck, is there");
		TruckState Sound = Thane.Sim->NewTruck("t", 0, 0, 0, Ground);
		SIMTEST_CHECK(FaultsOf(Sound, FixState(), Thane.Fix).empty(), "a new tank has none of them");
	}

	SIMTEST_SECTION("Tracks: tensioners, a thrown track walked on, a seized road wheel oiled free");
	{
		TruckState T = Dealt(Thane, "slackTrack");
		const int S = T.FaultIn("tensionerL", "leaking") > 0 ? 0 : 1;
		SIMTEST_CHECK(T.Slack[S] && M::TrackSag(T, S) > M::SagLimit && M::TrackSag(T, 1 - S) < M::SagLimit, "the leaking side sags a hand's breadth, the other a few centimetres");
		SIMTEST_CHECK(!M::SetTensioner(T, S, true).empty() && T.Slack[S], "a leaking tensioner won't take up: grease weeps out");
		SIMTEST_CHECK(!M::FitSpare(T, "tensioner", M::TensionerSlot(1 - S)).empty(), "a new tensioner on the sound side is refused (keep the spare)");
		SIMTEST_CHECK(M::FitSpare(T, "tensioner", M::TensionerSlot(S)).empty() && !Present(Thane, T, "slackTrack") && T.Slack[S], "a new tensioner fitted: the fault's gone, it goes in slack");
		SIMTEST_CHECK(M::SetTensioner(T, S, true).empty() && !T.Slack[S], "taken up with the torque wrench, it holds");
		M::MachineTick Mt;
		M::StepMachines(T, Mt, 1.0);
		SIMTEST_CHECK(!T.Slack[S], "and stays tight");

		TruckState Th = Dealt(Thane, "thrownTrack");
		const int Off = Th.FaultIn("trackL", "thrown") > 0 ? 0 : 1;
		SIMTEST_CHECK(M::TrackSag(Th, Off) < 0 && std::string(M::Read::TrackLying(Th, Off)) == "off-whole", "a thrown track: off its sprocket, nothing to measure");
		SIMTEST_CHECK(!M::SetTensioner(Th, Off, true).empty(), "it can't be taken up while it's off");
		SIMTEST_CHECK(M::SetTensioner(Th, Off, false).empty() && Th.Slack[Off], "slackened with the torque wrench");
		// Walked back on: slowly forward in first, steering straight (the truck sim's StepTracks).
		Th.Master = true;
		Th.Engine.Running = true;
		Th.Engine.Rpm = Thane.Spec.Engine.IdleRpm;
		Th.Stop = false;
		Th.Handbrake = false;
		Th.Gear = 1;
		Th.Range = 0;
		Th.Throttle = 0.35;
		for (int k = 0; k < 60 * 40 && M::TrackOff(Th, Off); k++)
			for (int s = 0; s < 4; s++) Thane.Sim->Step(Th, 1.0 / 240, Ground);
		SIMTEST_CHECK(!M::TrackOff(Th, Off), "driven slowly forward in first, the sprocket walks it back on");
		SIMTEST_CHECK(M::SetTensioner(Th, Off, true).empty() && !Th.Slack[Off] && !Present(Thane, Th, "thrownTrack"), "taken up again: mended");

		TruckState Br = Dealt(Thane, "brokenTrack");
		const int Bs = Br.FaultIn("trackL", "broken") > 0 ? 0 : 1;
		SIMTEST_CHECK(std::string(M::Read::TrackLying(Br, Bs)) == "parted" && !M::SetTensioner(Br, Bs, true).empty(), "a parted track lies off her");
		SIMTEST_CHECK(M::FitSpare(Br, "trackLink", M::TrackSlot(Bs)).empty() && !Present(Thane, Br, "brokenTrack") && M::TrackOff(Br, Bs),
			"a new link joins it: still off, to be walked on");

		TruckState Sz = Dealt(Thane, "seizedRoadWheel");
		const int Ss = Sz.FaultIn("trackL", "seized") > 0 ? 0 : 1;
		SIMTEST_CHECK(std::string(M::Read::HubHeat(Sz)) == "one-side-hot", "a seized road wheel's hub gets hot");
		SIMTEST_CHECK(M::OilRoadWheels(Sz, Ss, Thane.Spec.Track.OilFrees) && Sz.FaultIn(M::TrackSlot(Ss), "seized") < 0.5, "penetrating oil loosens it");
		SIMTEST_CHECK(!M::OilRoadWheels(Sz, Ss, Thane.Spec.Track.OilFrees), "once is enough");
		Sz.Speed = 2.0;
		uint32_t Ev = 0;
		for (int k = 0; k < 60 * 60 && Present(Thane, Sz, "seizedRoadWheel"); k++) Ev |= M::StepMachines(Sz, Mt, 1.0 / 60);
		SIMTEST_CHECK(!Present(Thane, Sz, "seizedRoadWheel") && (Ev & M::MvFreed), "driven to and fro, it turns free");

		TruckState Sp = Dealt(Thane, "wornSprocket");
		SIMTEST_CHECK(std::string(M::Read::SprocketTeeth(Sp, M::Read::TrackSide(Sp))) == "hooked", "a worn sprocket's teeth are hooked");
		Sp.Engine.Running = true;
		Sp.Gear = 1;
		Sp.Throttle = 1;
		Sp.Speed = 0.5;
		Ev = 0;
		for (int k = 0; k < 60 * 5; k++) Ev |= M::StepMachines(Sp, Mt, 1.0 / 60);
		SIMTEST_CHECK(Ev & M::MvJump, "pulling hard, its track jumps a tooth (a clack)");
		const int Ws = Sp.FaultIn("sprocketL", "worn") > 0 ? 0 : 1;
		SIMTEST_CHECK(M::FitSpare(Sp, "sprocketRing", M::SprocketSlot(Ws)).empty() && !Present(Thane, Sp, "wornSprocket"), "a new sprocket ring mends it");
	}

	SIMTEST_SECTION("A worn sprocket throws a slack track sooner (the truck sim)");
	{
		auto TimeToThrow = [&](bool bWorn) {
			TruckState T = Thane.Sim->NewTruck("t", 0, 0, 0, Ground);
			T.Slack[0] = T.Slack[1] = true;
			if (bWorn) T.SetFault("sprocketL", "worn", 1), T.SetFault("sprocketR", "worn", 1);
			T.Master = true;
			T.Engine.Running = true;
			T.Engine.Rpm = Thane.Spec.Engine.IdleRpm;
			T.Stop = false;
			T.Handbrake = false;
			T.Gear = 0;
			T.Throttle = 1;
			SteerTracked(T, 1);
			for (int k = 0; k < 60 * 30; k++)
			{
				for (int s = 0; s < 4; s++) Thane.Sim->Step(T, 1.0 / 240, Ground);
				if (M::TrackOff(T, 0) || M::TrackOff(T, 1)) return k / 60.0;
			}
			return 99.0;
		};
		const double Sound = TimeToThrow(false), Worn = TimeToThrow(true);
		std::printf("    pivoting on slack tracks: thrown after %.1f s (sound sprockets), %.1f s (worn)\n", Sound, Worn);
		SIMTEST_CHECK(Sound < 30 && Worn < Sound, "pivoting with slack tracks throws one, sooner off worn sprockets");
	}

	SIMTEST_SECTION("The winch and its power take-off, in the real winch");
	{
		KitTuning Kit;
		std::string E;
		SIMTEST_CHECK(KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit, &E), "the kit's numbers load");
		RecoverySpec R;
		SIMTEST_CHECK(RecoverySpec::LoadFile("Data/Sim/Vehicles/ranger.json", R, &E), "the Ranger's winch loads");
		auto Drum = [&](const char* Fault, double& Speed, double& Pull) {
			TruckState T = Ranger.Sim->NewTruck("t", 0, 0, 0, Ground);
			FixState Fx;
			if (Fault) FaultById(Fault)->Deal(T, Fx, Ranger.Fix, U01);
			T.Engine.Running = true;
			T.Engine.Rpm = 1000;
			RecoveryWorld W(Kit, Ground);
			const int Slot = W.AddTruck(&T, Ranger.Sim.get(), &R, false);
			Speed = W.DrumSpeed(Slot);
			Pull = W.DrumPull(Slot);
		};
		double S0, P0, S1, P1;
		Drum(nullptr, S0, P0);
		SIMTEST_CHECK(S0 > 0.1 && P0 >= 80000, "a sound winch winds, and holds its rating");
		Drum("shearedWinchPin", S1, P1);
		SIMTEST_CHECK(S1 == 0, "a sheared pin: the drum doesn't wind");
		Drum("wornPtoSelector", S1, P1);
		SIMTEST_CHECK(S1 == 0, "a worn PTO selector: nothing winds");
		Drum("wornWinchClutch", S1, P1);
		SIMTEST_CHECK(S1 > 0.1 && P1 < 0.6 * P0, "a worn safety clutch winds, but slips at well under its rating");
		Drum("frayedWinchCable", S1, P1);
		SIMTEST_CHECK(S1 > 0.1 && P1 < 0.7 * P0, "a frayed cable gives long before its rating");
		TruckState T = Dealt(Ranger, "shearedWinchPin");
		SIMTEST_CHECK(std::string(M::Read::PtoShaft(T)) == "turns" && std::string(M::Read::WinchDrum(T, false)) == "still", "the PTO shaft spins, the drum stands still");
		SIMTEST_CHECK(M::FitSpare(T, "shearPin", "winch").empty() && !Present(Ranger, T, "shearedWinchPin"), "a new shear pin mends it");
		SIMTEST_CHECK(!M::FitSpare(T, "shearPin", "winch").empty(), "and a second one is kept");
		TruckState E2 = Dealt(Ranger, "burntWinchSolenoid");
		SIMTEST_CHECK(!M::WinchDriven(E2, true) && M::WinchDriven(E2, false), "a burnt solenoid stops an electric winch (an engine-driven one has none)");
	}

	SIMTEST_SECTION("Cranes, legs, trailers and fitted kit");
	{
		TruckState C = Dealt(Ranger, "leakingCraneRam");
		SIMTEST_CHECK(M::CraneCreep(C, 1) > 0 && M::CraneCreep(C, 0) == 0 && M::RamOily(C), "a leaking ram: the hook creeps down under a load, the rod's oily");
		SIMTEST_CHECK(M::FitSpare(C, "ramSeals", "upg_loadingCrane").empty() && !Present(Ranger, C, "leakingCraneRam"), "a seal kit on her crane mends it");
		TruckState P = Dealt(Ranger, "wornCranePump");
		SIMTEST_CHECK(M::CraneLiftShare(P) < 0.6 && !M::RamOily(P), "a worn pump lifts half, its ram dry");
		TruckState L = Dealt(Ranger, "stuckLegValve");
		SIMTEST_CHECK(!M::LegsWork(L) && std::string(M::Read::CraneLift(L)) == "stalls", "stuck legs stay up: the crane lifts less");
		SIMTEST_CHECK(M::FitSpare(L, "legValve", "upg_stabiliserLegs").empty() && M::LegsWork(L), "a new valve: they come down");
		TruckState E = Dealt(Sixty, "wornTowEye");
		SIMTEST_CHECK(M::CouplingPlay(E) > 0.01 && M::CouplingPlay(Sixty.Sim->NewTruck("s", 0, 0, 0, Ground)) < 0.005, "a worn towing eye has play; a sound one hardly any");
		SIMTEST_CHECK(M::FitSpare(E, "towEye", "coupling").empty() && std::string(M::Read::DrawbarPlay(E)) == "tight", "a new towing eye: tight");
		TruckState G = Dealt(Sixty, "corrodedTrailerPlug");
		SIMTEST_CHECK(!M::TrailerLampsLight(G) && M::FitSpare(G, "trailerPlug", "trailerPlug").empty() && M::TrailerLampsLight(G), "green pins: dark lamps; a new plug lights them");
		TruckState A = Dealt(Ranger, "leakingAirLine");
		A.Engine.Running = true;
		M::MachineTick Mt;
		SIMTEST_CHECK(M::AirTankFull(A) < 0.5 && (M::StepMachines(A, Mt, 0.1) & M::MvHiss) && M::UpgradeWorks(A, M::CompressorPlace) == 0, "a split coupling hisses, the tank never fills");
		SIMTEST_CHECK(M::FitSpare(A, "airCoupling", M::CompressorPlace).empty() && M::UpgradeWorks(A, M::CompressorPlace) == 1, "a new coupling: it works");
		TruckState F = Dealt(Ranger, "blownKitFuse");
		SIMTEST_CHECK(!M::KitLampLit(F, "upg_spotLamps") && M::FitSpare(F, "kitFuse", "upg_spotLamps").empty() && M::KitLampLit(F, "upg_spotLamps"), "a blown fuse: dark; a new holder lights it");
		int Bad = 0;
		for (const M::SpareFor& S : M::Spares())
		{
			bool Mends = false;
			for (const char* F : All)
			{
				TruckState T = Dealt(*Kinds[KindFor(F)], F);
				for (const std::string& Sl : M::SpareSlots(S))
					if (T.FaultIn(Sl.c_str(), S.Fault) > 0) Mends = true;
			}
			if (M::SpareSlots(S).empty() || !Mends) ++Bad;
		}
		SIMTEST_CHECK(M::Spares().size() == 15 && Bad == 0, "fifteen spares, each for a fault");
	}

	SIMTEST_SECTION("The machines chart worked through for every suspect (guided, one question at a time)");
	{
		Json Chart;
		std::string E;
		if (!SIMTEST_CHECK(Json::ParseFile("Data/Diagnosis/machines.json", Chart, &E), ("machines.json reads " + E).c_str())) return SimTest::Finish("machines_test");
		const Json* Checks = Chart.Get("checks");
		const Json* Suspects = Chart.Get("suspects");
		const Json* Symptoms = Chart.Get("symptoms");
		std::map<std::string, const Json*> CheckOf;
		for (const Json& C : Checks->A) CheckOf[C.Str("id")] = &C;
		int NoObserver = 0, BadOk = 0;
		for (const auto& KV : CheckOf)
		{
			if (!Observers().count(KV.first)) NoObserver++;
			int Ok = 0;
			for (const Json& A : KV.second->Get("answers")->A) Ok += A.Bool("ok") ? 1 : 0;
			if (Ok != 1) BadOk++;
		}
		SIMTEST_CHECK(NoObserver == 0 && BadOk == 0, "every check has a reading, and one ok answer");
		auto OkOf = [&](const std::string& Check) {
			for (const Json& A : CheckOf[Check]->Get("answers")->A)
				if (A.Bool("ok")) return A.Str("id");
			return std::string();
		};
		int Wrong = 0, Solved = 0, Played = 0;
		for (const Json& S : Suspects->A)
		{
			const std::string Fault = S.Str("fault");
			Kind& K = *Kinds[KindFor(Fault)];
			for (const Json& Sym : S.Get("symptoms")->A)
			{
				Bench B;
				B.Spec = &K.Spec;
				if (const Json* N = S.Get("needs"))
					for (const Json& W : N->A)
						if (W.S.rfind("upgrade:", 0) == 0) B.Upgrades.push_back(W.S.substr(8, W.S.find('|') == std::string::npos ? std::string::npos : W.S.find('|') - 8));
				B.T = Dealt(K, Fault.c_str());
				// Its readings agree with what the chart expects of it.
				const Json* Ex = S.Get("expect");
				for (const auto& KV : CheckOf)
				{
					if (!Holds(KV.second->Get("needs"), B)) continue;
					const std::string Got = Observers().at(KV.first)(B);
					const Json* L = Ex ? Ex->Get(KV.first) : nullptr;
					bool Fine = false;
					if (!L) Fine = Got == OkOf(KV.first);
					else
						for (const Json& A : L->A) Fine |= A.S == Got || A.S == "*";
					if (!Fine)
					{
						std::printf("  %s on the %s: %s reads %s, the chart doesn't expect that\n", Fault.c_str(), K.Spec.Id.c_str(), KV.first.c_str(), Got.c_str());
						Wrong++;
					}
				}
				// The card: the symptom's suspects that apply to her, narrowed by the best splitting check.
				std::vector<const Json*> In;
				for (const Json& O : Suspects->A)
				{
					bool Lists = false;
					for (const Json& Y : O.Get("symptoms")->A) Lists |= Y.S == Sym.S;
					const FaultDef* D = FaultById(O.Str("fault"));
					if (Lists && D && FaultApplies(*D, K.Spec) && Holds(O.Get("needs"), B)) In.push_back(&O);
				}
				auto Gives = [&](const Json* O, const std::string& Check) -> std::vector<std::string> {
					const Json* X = O->Get("expect") ? O->Get("expect")->Get(Check) : nullptr;
					if (!X) return {OkOf(Check)};
					std::vector<std::string> V;
					for (const Json& A : X->A) V.push_back(A.S);
					return V;
				};
				std::set<std::string> Asked;
				Played++;
				for (int Q = 0; Q < 10 && In.size() > 1; Q++)
				{
					std::string Best;
					size_t BestWorst = In.size();
					int BestOrder = 1 << 30;
					for (const auto& KV : CheckOf)
					{
						if (Asked.count(KV.first) || !Holds(KV.second->Get("needs"), B)) continue;
						size_t Worst = 0;
						for (const Json& A : KV.second->Get("answers")->A)
						{
							size_t N = 0;
							for (const Json* O : In)
							{
								const auto G = Gives(O, KV.first);
								N += std::find(G.begin(), G.end(), A.Str("id")) != G.end() || std::find(G.begin(), G.end(), "*") != G.end();
							}
							Worst = std::max(Worst, N);
						}
						const int Order = int(KV.second->Num("order"));
						if (Worst < BestWorst || (Worst == BestWorst && !Best.empty() && Order < BestOrder))
						{
							Best = KV.first;
							BestWorst = Worst;
							BestOrder = Order;
						}
					}
					if (Best.empty()) break;
					Asked.insert(Best);
					const std::string Got = Observers().at(Best)(B);
					std::vector<const Json*> Left;
					for (const Json* O : In)
					{
						const auto G = Gives(O, Best);
						if (std::find(G.begin(), G.end(), Got) != G.end() || std::find(G.begin(), G.end(), "*") != G.end()) Left.push_back(O);
					}
					In = Left;
				}
				if (In.size() == 1 && In[0]->Str("fault") == Fault) Solved++;
				else std::printf("  %s from \"%s\" on the %s: the card ends with %zu suspects\n", Fault.c_str(), Sym.S.c_str(), K.Spec.Id.c_str(), In.size());
			}
		}
		std::printf("    %d cards played, %d solved\n", Played, Solved);
		SIMTEST_CHECK(Wrong == 0, "every suspect's readings are what the chart expects of it, and a sound part reads ok");
		SIMTEST_CHECK(Played > 0 && Solved == Played, "every card ends with the fault that was dealt");
		SIMTEST_CHECK(Symptoms && Symptoms->Size() == 10, "ten symptoms");
	}
	return SimTest::Finish("machines_test");
}
