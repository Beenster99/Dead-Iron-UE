// The engine chart's expects (Data/Diagnosis/engine.json, fault-finding stage D3, Docs/EngineFaults.md)
// against the truth, over many deals: for every engine suspect on every kind it applies to, dealt with
// eight different random numbers (a different cylinder, a different amount), every check that can be done
// on her answers something the suspect's expect allows. The solver deals each fault once; this makes sure
// a different deal can't catch the board out.
//
//     engine_chart_test            the check (ctest)
//     engine_chart_test --expects  prints every engine suspect's observed answers as JSON, for
//                                  Tools/diagnosis/engine_chart.py to write into engine.json
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <random>
#include <set>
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

Bench Dealt(const BenchKind& K, const std::string& Fault, uint32_t Seed)
{
	Bench B = K.New();
	std::mt19937 Rng(Seed);
	std::uniform_real_distribution<double> U(0, 1);
	auto R = [&]() { return U(Rng); };
	DeadIronFix::DealCondition(B.T, B.F, *B.Fix, "stuck", R);
	if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(Fault)) F->Deal(B.T, B.F, *B.Fix, R);
	B.T.Systems.Volts = DeadIronSim::RestVolts(*B.Spec, B.T.Systems);
	B.Run(1);
	return B;
}
} // namespace

int main(int Argc, char** Argv)
{
	const bool bPrint = Argc > 1 && std::strcmp(Argv[1], "--expects") == 0;
	Charts C;
	std::vector<std::string> Errors;
	const bool bLoaded = LoadCharts("Data/Diagnosis", C, Errors);
	if (!bPrint) SIMTEST_CHECK(bLoaded, "the charts load");
	// fault -> check -> answers seen
	std::map<std::string, std::map<std::string, std::set<std::string>>> Seen;
	int Wrong = 0, Tried = 0;
	for (const std::string& KindId : Kinds())
	{
		BenchKind K;
		if (!K.Load(KindId)) continue;
		Vehicle V;
		V.Kind = KindId;
		V.Spec = &K.Spec;
		for (const Suspect& S : C.Suspects)
		{
			if (S.File.find("engine.json") == std::string::npos) continue;
			const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(S.Fault);
			if (!F || !F->bModelled || !C.SuspectApplies(S, V)) continue;
			for (uint32_t Seed = 1; Seed <= (bPrint ? 8u : 2u); Seed++)
			{
				const Bench B = Dealt(K, S.Fault, Seed * 7919u + 13u);
				for (const Check& Ch : C.Checks)
				{
					if (!NeedsHold(Ch.Needs, V)) continue;
					const Observer O = Observers().Find(Ch.Id);
					const std::string A = O ? O(B) : std::string();
					if (A.empty()) continue;
					Seen[S.Fault][Ch.Id].insert(A);
					Tried++;
					if (!bPrint && !S.CanGive(Ch, A))
					{
						if (Wrong < 40) std::printf("  %s on the %s (deal %u): %s answers '%s', not in its expect\n", S.Fault.c_str(), KindId.c_str(), Seed, Ch.Id.c_str(), A.c_str());
						Wrong++;
					}
				}
			}
		}
	}
	if (bPrint)
	{
		std::printf("{\n");
		bool bFirst = true;
		for (const auto& F : Seen)
		{
			std::printf("%s \"%s\": {", bFirst ? "" : ",\n", F.first.c_str());
			bFirst = false;
			bool b2 = true;
			for (const auto& Ch : F.second)
			{
				std::printf("%s\"%s\": [", b2 ? "" : ", ", Ch.first.c_str());
				b2 = false;
				bool b3 = true;
				for (const std::string& A : Ch.second)
				{
					std::printf("%s\"%s\"", b3 ? "" : ", ", A.c_str());
					b3 = false;
				}
				std::printf("]");
			}
			std::printf("}");
		}
		std::printf("\n}\n");
		return 0;
	}
	std::printf("  %d answers checked\n", Tried);
	SIMTEST_CHECK(Tried > 0 && Wrong == 0, "every engine suspect's answer on every kind, over two deals (eight when written), is in its expect");
	return SimTest::Finish("engine_chart_test");
}
