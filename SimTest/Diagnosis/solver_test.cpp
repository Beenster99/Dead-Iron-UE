// The fault-finding board's solver (Docs/Diagnosis.md "The fault-finding board", stage D0): the charts
// in Data/Diagnosis load and keep their rules, every check has an observer, every modelled fault has a
// suspect, and for every vehicle kind, every fault that can be had on her, and every symptom it shows
// under, a card worked in guided mode with every answer taken truthfully from the test done on a bench
// copy of the truck arrives at that fault and nothing else. A sound truck is never blamed: every card on
// her ends "nothing on this chart". Run from the repository root (ctest does).
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>

#include "Diagnosis/Chart.h"
#include "Diagnosis/Observe.h"
#include "Fix/Faults.h"
#include "Vehicle/EngineModel.h"
#include "simtest.h"
#include "charts_load.h"

using namespace DeadIronDiagnosis;

namespace
{
std::vector<std::string> Kinds()
{
	std::vector<std::string> Out;
	for (const auto& E : std::filesystem::directory_iterator("Data/Sim/Vehicles"))
	{
		const std::string N = E.path().filename().string();
		if (E.path().extension() == ".json" && N[0] != '_') Out.push_back(E.path().stem().string());
	}
	std::sort(Out.begin(), Out.end());
	return Out;
}

std::vector<std::string> UpgradesOf(const Suspect& S)
{
	std::vector<std::string> Out;
	for (const std::string& N : S.Needs)
		if (Lower(N).rfind("upgrade:", 0) == 0) Out.push_back(N.substr(8, N.find('|') == std::string::npos ? std::string::npos : N.find('|') - 8));   // (any-of: the first)
	return Out;
}

// A truck on the bench as the game finds one: stood (cold, stopped by the knob, in good order), then the fault dealt.
Bench Dealt(const BenchKind& K, const std::string& Fault, const std::vector<std::string>& Upgrades, uint32_t Seed, bool bAirBrakes = false)
{
	Bench B = K.New();
	B.Upgrades = Upgrades;
	B.T.AirKit = bAirBrakes;   // (V3 M7b: the Surveyor III's brakes plumbed for air)
	std::mt19937 Rng(Seed);
	std::uniform_real_distribution<double> U(0, 1);
	auto R = [&]() { return U(Rng); };
	DeadIronFix::DealCondition(B.T, B.F, *B.Fix, "stuck", R);
	if (!Fault.empty())
		if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(Fault)) F->Deal(B.T, B.F, *B.Fix, R);
	B.T.Systems.Volts = DeadIronSim::RestVolts(*B.Spec, B.T.Systems);
	B.Run(1);
	return B;
}

struct Outcome
{
	CardView View;
	std::string Trace;
	std::string Wrong;   // an observed answer the true suspect says it can't give
	int Asked = 0;
};

// Works a card in guided mode, every answer from the observers on the bench.
Outcome Work(const Charts& C, const Vehicle& V, const Bench& B, const std::string& Symptom, const Suspect* Truth)
{
	Outcome O;
	Card K;
	K.Symptom = Symptom;
	for (int Step = 0; Step < 40; Step++)
	{
		O.View = Evaluate(C, K, V);
		if (O.View.State != ECardState::Asking || !O.View.Next) break;
		const Check& Ch = *O.View.Next;
		const Observer Obs = Observers().Find(Ch.Id);
		const std::string A = Obs ? Obs(B) : std::string();
		O.Trace += " " + Ch.Id + "=" + (A.empty() ? "(can't)" : A);
		if (A.empty())
		{
			K.Skip(Ch.Id);
			continue;
		}
		if (!Ch.AnswerById(A))
		{
			O.Wrong = "observer for " + Ch.Id + " said '" + A + "', not one of its answers";
			break;
		}
		if (Truth && !Truth->CanGive(Ch, A) && O.Wrong.empty()) O.Wrong = Truth->Fault + " gives '" + A + "' at " + Ch.Id + ", not in its expect";
		Given G;
		G.Check = Ch.Id;
		G.Answer = A;
		G.Who = "solver";
		G.bByTest = true;
		K.Give(G);
		O.Asked++;
	}
	return O;
}

const char* StateName(ECardState S)
{
	switch (S)
	{
	case ECardState::NoSymptom: return "no symptom";
	case ECardState::Asking: return "still asking";
	case ECardState::Found: return "found";
	case ECardState::Nothing: return "nothing";
	case ECardState::Several: return "several left";
	}
	return "?";
}
} // namespace

int main()
{
	Charts C;
	std::vector<std::string> Errors;
	SIMTEST_SECTION("The charts load and keep their rules");
	const bool bLoaded = LoadCharts("Data/Diagnosis", C, Errors);
	for (const std::string& E : Errors) std::printf("  %s\n", E.c_str());
	SIMTEST_CHECK(bLoaded && Errors.empty(), "every file in Data/Diagnosis loads, ids unique, every id known");
	SIMTEST_CHECK(C.Symptoms.size() >= 9 && C.Checks.size() >= 20 && C.Suspects.size() >= 22, "the core's symptoms, checks and suspects are there");

	{
		Charts Bad;
		std::vector<std::string> E;
		Bad.AddText("bad.json", R"({"checks":[{"id":"x","ask":"a","why":"b","where":"cab","answers":[{"id":"a","say":"A"},{"id":"b","say":"B"}]}]})", E);
		SIMTEST_CHECK(!E.empty(), "a check with no ok answer is refused");
		Charts Twice;
		std::vector<std::string> E2;
		const std::string One = R"({"symptoms":[{"id":"s","title":"S","order":1}]})";
		Twice.AddText("a.json", One, E2);
		Twice.AddText("b.json", One, E2);
		SIMTEST_CHECK(!Twice.Finish(E2), "the same id in two files is refused");
	}

	SIMTEST_SECTION("Every check has an observer; every modelled fault a suspect");
	int Missing = 0;
	for (const Check& Ch : C.Checks)
		if (!Observers().Find(Ch.Id))
		{
			std::printf("  check %s (%s): no observer\n", Ch.Id.c_str(), Ch.File.c_str());
			Missing++;
		}
	SIMTEST_CHECK(Missing == 0, "every check can be done on the bench");
	int NoSuspect = 0;
	// (Faults no kind in the game can have since the Thane went, 14 Dec 2026: a tracked kind's five track faults,
	// and the whole engine's single oil leak (her engine was the last one in one piece). The sim keeps them.)
	static const std::set<std::string> NoKindHas = {"thrownTrack", "brokenTrack", "slackTrack", "wornSprocket", "seizedRoadWheel", "oilLeak"};
	for (const DeadIronFix::FaultDef& F : DeadIronFix::Faults())
		if (F.bModelled && !NoKindHas.count(F.Id) && !C.SuspectOf(F.Id))
		{
			std::printf("  fault %s: no suspect on any chart\n", F.Id);
			NoSuspect++;
		}
	SIMTEST_CHECK(NoSuspect == 0, "every fault the game can deal is on a chart");

	SIMTEST_SECTION("Every fault on every kind, from every symptom it shows, found by tests alone");
	int Solved = 0, Failed = 0, Sound = 0, Blamed = 0, MaxAsked = 0, TotalAsked = 0;
	std::set<std::string> FoundSomewhere;
	// (Every kind as it comes, and the Surveyor once more as the Surveyor III, its brakes plumbed for air: V3 M7b.)
	std::vector<std::pair<std::string, bool>> Runs;
	for (const std::string& KindId : Kinds()) Runs.push_back({KindId, false});
	Runs.push_back({"surveyor", true});
	for (const auto& [KindId, bAir] : Runs)
	{
		BenchKind K;
		std::string E;
		if (!K.Load(KindId, &E))
		{
			std::printf("  %s: can't load: %s\n", KindId.c_str(), E.c_str());
			Failed++;
			continue;
		}
		Vehicle V;
		V.Kind = KindId;
		V.Spec = &K.Spec;
		V.bAirBrakes = bAir;
		uint32_t Seed = 7;
		for (const Suspect& S : C.Suspects)
		{
			const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault);
			if (!F || !F->bModelled) continue;
			Vehicle VS = V;
			VS.Upgrades = UpgradesOf(S);
			if (!C.SuspectApplies(S, VS)) continue;
			const Bench B = Dealt(K, S.Fault, VS.Upgrades, Seed++, bAir);
			for (const std::string& Sy : S.Symptoms)
			{
				const Symptom* SyP = C.SymptomById(Sy);
				if (!SyP || !NeedsHold(SyP->Needs, VS)) continue;
				const Outcome O = Work(C, VS, B, Sy, &S);
				const bool bOk = O.View.State == ECardState::Found && O.View.Found == &S && O.Wrong.empty();
				if (bOk)
				{
					Solved++;
					FoundSomewhere.insert(S.Fault);
					MaxAsked = std::max(MaxAsked, O.Asked);
					TotalAsked += O.Asked;
				}
				else
				{
					Failed++;
					std::string Left;
					for (const Suspect* In : O.View.In) Left += " " + In->Fault;
					std::printf("  %s, %s from '%s': %s%s%s, left:%s\n    asked:%s\n", KindId.c_str(), S.Fault.c_str(), Sy.c_str(),
						StateName(O.View.State), O.Wrong.empty() ? "" : "; ", O.Wrong.c_str(), Left.c_str(), O.Trace.c_str());
					for (size_t i = 0; i < O.View.Out.size(); i++)
						if (O.View.Out[i] == &S) std::printf("    ruled out by %s\n", O.View.OutBy[i].c_str());
				}
			}
		}
		// A sound truck: every card she can have ends with nothing to blame.
		const Bench Healthy = Dealt(K, "", {}, 1, bAir);
		for (const Symptom* Sy : C.SymptomsFor(V))
		{
			const Outcome O = Work(C, V, Healthy, Sy->Id, nullptr);
			if (O.View.State == ECardState::Nothing) Sound++;
			else
			{
				Blamed++;
				std::printf("  %s, sound, from '%s': %s%s\n    asked:%s\n", KindId.c_str(), Sy->Id.c_str(), StateName(O.View.State),
					O.View.Found ? (" blames " + O.View.Found->Fault).c_str() : "", O.Trace.c_str());
			}
		}
	}
	std::printf("  %d cards solved (at most %d questions, %.1f on average), %d sound-truck cards cleared\n", Solved, MaxAsked,
		Solved ? double(TotalAsked) / Solved : 0.0, Sound);
	SIMTEST_CHECK(Failed == 0, "every fault found from every symptom on every kind it can be had on");
	SIMTEST_CHECK(Blamed == 0, "a sound truck is never blamed");
	int NeverFound = 0;
	for (const Suspect& S : C.Suspects)
		if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault); F && F->bModelled && !NoKindHas.count(S.Fault) && !FoundSomewhere.count(S.Fault))
		{
			std::printf("  %s: found on no kind\n", S.Fault.c_str());
			NeverFound++;
		}
	SIMTEST_CHECK(NeverFound == 0, "every modelled suspect is found on at least one kind");
	return SimTest::Finish("solver_test");
}
