// Several faults at once and faults that come and go (Docs/Diagnosis.md "The fault-finding board", stage D6).
// A truck with three faults at once is worked on one card the way a team works it: each question answered with
// what the test shows on her (the solver's observers), and when the card finds a suspect (or, when nothing fits
// every answer, names the likeliest), that fault is put right and "fixed it: try her again" goes on. Every
// fault named must be one she really has, all three must be cleared one at a time, and then she starts. Also
// the best fit itself, and a suspect that comes and goes. Run from the repository root.
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "Diagnosis/Chart.h"
#include "Diagnosis/Observe.h"
#include "Fix/Faults.h"
#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"
#include "simtest.h"
#include "charts_load.h"

using namespace DeadIronDiagnosis;

namespace
{
// A truck as the game finds one, with these faults dealt.
Bench WithFaults(const BenchKind& K, const std::vector<std::string>& Faults, uint32_t Seed)
{
	Bench B = K.New();
	std::mt19937 Rng(Seed);
	std::uniform_real_distribution<double> U(0, 1);
	auto R = [&]() { return U(Rng); };
	DeadIronFix::DealCondition(B.T, B.F, *B.Fix, "stuck", R);
	for (const std::string& F : Faults)
		if (const DeadIronFix::FaultDef* D = DeadIronFix::FaultById(F)) D->Deal(B.T, B.F, *B.Fix, R);
	B.T.Systems.Volts = DeadIronSim::RestVolts(*B.Spec, B.T.Systems);
	B.Run(1);
	return B;
}

struct Worked
{
	std::vector<std::string> Named;   // in the order the card named them
	bool bWrong = false;              // it named one she doesn't have
	bool bStuck = false;              // it ended with nothing to put right
	int Asked = 0;
};

Worked Work(const Charts& C, const BenchKind& K, std::vector<std::string> Left, const std::string& Symptom)
{
	Worked Out;
	Vehicle V;
	V.Kind = "ranger";
	V.Spec = &K.Spec;
	Card Kd;
	Kd.Symptom = Symptom;
	uint32_t Seed = 11;
	Bench B = WithFaults(K, Left, Seed);
	for (int Step = 0; Step < 120 && !Left.empty(); Step++)
	{
		const CardView View = Evaluate(C, Kd, V);
		if (View.State == ECardState::Asking && View.Next)
		{
			const Observer O = Observers().Find(View.Next->Id);
			const std::string A = O ? O(B) : std::string();
			if (A.empty()) Kd.Skip(View.Next->Id);
			else
			{
				Given G;
				G.Check = View.Next->Id;
				G.Answer = A;
				G.Who = "team";
				Kd.Give(G);
				Out.Asked++;
			}
			continue;
		}
		const Suspect* S = View.State == ECardState::Found ? View.Found : View.State == ECardState::Nothing ? View.Likely : nullptr;
		if (!S)
		{
			Out.bStuck = true;
			std::printf("  stuck: the card ends with nothing to put right (%zu answers)\n", Kd.Answers.size());
			return Out;
		}
		std::printf("  round %d: %s %s after %zu answers\n", Kd.Round + 1, View.State == ECardState::Found ? "found" : "likeliest", S->Fault.c_str(), Kd.Answers.size());
		Out.Named.push_back(S->Fault);
		auto It = std::find(Left.begin(), Left.end(), S->Fault);
		if (It == Left.end())
		{
			Out.bWrong = true;
			return Out;
		}
		// Put right; she's tried again with what's left.
		Left.erase(It);
		B = WithFaults(K, Left, ++Seed);
		Kd.FixedAndAgain(S->Fault);
	}
	return Out;
}
} // namespace

int main()
{
	Charts C;
	std::vector<std::string> Errors;
	SIMTEST_CHECK(LoadCharts("Data/Diagnosis", C, Errors), "the charts load");
	BenchKind K;
	SIMTEST_CHECK(K.Load("ranger"), "the Ranger loads");

	SIMTEST_SECTION("Three faults at once, cleared one at a time");
	const std::vector<std::vector<std::string>> Sets = {
		{"flatBatteries", "emptyTank", "seizedStop"},
		{"dampStarter", "waterInFilter", "emptyTank"},
		{"flatBatteries", "waterInFilter", "seizedStop"},
	};
	for (const std::vector<std::string>& Three : Sets)
	{
		std::printf("  the Ranger with %s, %s and %s:\n", Three[0].c_str(), Three[1].c_str(), Three[2].c_str());
		const Worked W = Work(C, K, Three, "wont-start");
		std::vector<std::string> Named = W.Named, Want = Three;
		std::sort(Named.begin(), Named.end());
		std::sort(Want.begin(), Want.end());
		SIMTEST_CHECK(!W.bWrong && !W.bStuck, "  every fault the card names is one she has");
		SIMTEST_CHECK(Named == Want && W.Named.size() == 3, "  all three are found, one a round");
		const Bench Clear = WithFaults(K, {}, 99);
		Bench Try = Clear;
		SIMTEST_CHECK(Try.TryStart().bRunning, "  and with all three put right she starts");
	}

	SIMTEST_SECTION("The likeliest when nothing fits every answer");
	{
		Vehicle V;
		V.Kind = "ranger";
		V.Spec = &K.Spec;
		Card Kd;
		Kd.Symptom = "wont-start";
		auto Give = [&](const char* Ch, const char* A) {
			Given G;
			G.Check = Ch;
			G.Answer = A;
			Kd.Give(G);
		};
		// Flat batteries (low at rest, slow crank) and a dry tank: no one suspect gives both.
		Give("volts-rest", "low");
		Give("crank", "slow");
		Give("tank", "dry");
		const CardView View = Evaluate(C, Kd, V);
		SIMTEST_CHECK(View.State == ECardState::Nothing, "nothing on the chart fits every answer");
		SIMTEST_CHECK(View.Likely && View.Likely->Fault == "flatBatteries", "the likeliest explains the most found wrong (the batteries: two of three)");
		SIMTEST_CHECK(View.LikelyExplains == 2 && View.LikelyAgainst == 1, "it says how much it explains and how much is against it");
		Card Sound;
		Sound.Symptom = "wont-start";
		Given G;
		G.Check = "crank";
		G.Answer = "fires";
		Sound.Give(G);
		G.Check = "tank";
		G.Answer = "ok";
		const Check* Tank = C.CheckById("tank");
		if (Tank && Tank->Ok()) G.Answer = Tank->Ok()->Id;
		Sound.Give(G);
		const CardView V2 = Evaluate(C, Sound, V);
		SIMTEST_CHECK(V2.State != ECardState::Nothing || V2.Likely == nullptr || V2.LikelyExplains > 0, "a likeliest always explains something");
	}

	SIMTEST_SECTION("A fault that comes and goes");
	{
		// A chart of its own: a loose terminal that only sometimes shows at the meter.
		Charts T;
		std::vector<std::string> E;
		const char* Text = R"({
			"symptoms": [ { "id": "dies", "title": "She dies", "say": "She dies now and then", "order": 10 } ],
			"checks": [ { "id": "volts-rest", "ask": "Volts at rest?", "why": "w", "where": "battery", "order": 10,
				"answers": [ { "id": "good", "say": "Good", "ok": true }, { "id": "low", "say": "Low" } ] } ],
			"suspects": [
				{ "fault": "flatBatteries", "symptoms": ["dies"], "part": "p", "expect": { "volts-rest": ["low"] } },
				{ "fault": "weakStarter", "symptoms": ["dies"], "part": "p", "expect": { "volts-rest": ["good", "low"] }, "comesAndGoes": true }
			] })";
		SIMTEST_CHECK(T.AddText("t.json", Text, E) && T.Finish(E), "a chart with a fault that comes and goes reads");
		for (const std::string& Er : E) std::printf("  %s\n", Er.c_str());
		Vehicle V;
		V.Kind = "ranger";
		V.Spec = &K.Spec;
		Card Kd;
		Kd.Symptom = "dies";
		const CardView V0 = Evaluate(T, Kd, V);
		SIMTEST_CHECK(V0.bComesAndGoes, "the board knows a suspect still in comes and goes");
		Given G;
		G.Check = "volts-rest";
		G.Answer = "good";
		Kd.Give(G);
		const CardView V1 = Evaluate(T, Kd, V);
		SIMTEST_CHECK(V1.In.size() == 1 && V1.In[0]->Fault == "weakStarter", "a sound reading doesn't clear a fault that comes and goes");
		G.Answer = "low";
		Kd.Give(G);
		const CardView V2 = Evaluate(T, Kd, V);
		SIMTEST_CHECK(V2.In.size() == 2, "the same test again, reading low this time, changes the card (answers can be changed)");
	}
	return SimTest::Finish("several_test");
}
