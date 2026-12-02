// The oil leaks' observers for the fault-finding charts (Data/Diagnosis/leaks.json, Docs/OilLeaks.md): each
// does its test on a copy of the bench as a player does it (looks under her, cleans her engine and runs her,
// takes her radiator cap off) and says what the player would find. They read what the test shows (where
// drops fall, which part goes wet first, the neck of her radiator), never her fault list.
#include "Diagnosis/ObserveLeaks.h"

#include <algorithm>
#include <array>
#include <map>

#include "Diagnosis/Observe.h"
#include "Leak/OilRuns.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/OilLeaks.h"

namespace DeadIronDiagnosis
{
namespace OL = DeadIronSim::OilLeaks;

const char* HighestWetAnswer(const std::string& Part)
{
	if (Part.empty()) return "dry";
	if (Part == "rockerCover") return "rocker-cover";
	if (Part == "cylinderHead") return "head-joint";
	if (Part == "oilFilter") return "oil-filter";
	if (Part == "sump" || Part == "sumpPlug") return "sump";
	if (Part == "rearSeal") return "bellhousing";
	return "engine";
}

const char* DripWhereAnswer(double Plug, double Engine, double Bell)
{
	constexpr double Some = 1e-4;   // litres an hour: a drop now and then
	if (Plug < Some && Engine < Some && Bell < Some) return "none";
	if (Bell >= Plug && Bell >= Engine) return "bellhousing";
	return Plug >= Engine ? "sump-plug" : "engine";
}

const char* SludgeAnswer(double OilInCoolant) { return OilInCoolant > 0.05 ? "sludge" : "clean"; }

namespace ObserveLeaksDetail
{
// Every kind's oil runs (Data/Leaks/oil_sources.json), read once.
const DeadIronLeak::KindOil* OilOf(const std::string& Kind)
{
	static const std::map<std::string, DeadIronLeak::KindOil> All = [] {
		std::map<std::string, DeadIronLeak::KindOil> M;
		DeadIronLeak::LoadOilSourcesFile("Data/Leaks/oil_sources.json", M);
		return M;
	}();
	const auto It = All.find(Kind);
	return It == All.end() ? nullptr : &It->second;
}

// Litres an hour from each of her six leaks (and her whole engine's own, a Thane's), standing and then
// after a minute's running: the most of each.
struct Rates
{
	std::array<double, OL::Count> Each{};
	double Whole = 0;   // a whole engine's single leak (Thane, Sixty)
};
void Take(const Bench& B, Rates& R)
{
	const double Litres = B.Fix->Tools.Sump * 3600;
	double Six = 0;
	for (int W = 0; W < OL::Count; ++W)
	{
		const double L = OL::ShareOf(*B.Spec, B.T, W) * Litres;
		R.Each[W] = std::max(R.Each[W], L);
		Six += L;
	}
	R.Whole = std::max(R.Whole, DeadIronSim::OilLeakShare(*B.Spec, B.T) * Litres - Six);
}
Rates Watch(const Bench& B0, double RunSeconds)
{
	Rates R;
	Bench B = B0;
	Take(B, R);
	if (B.TryStart().bRunning)
	{
		B.Run(RunSeconds);
		Take(B, R);
	}
	return R;
}

std::string DripWhere(const Bench& B)
{
	if (!B.HasEngine()) return "";
	const Rates R = Watch(B, 30);
	double Engine = R.Whole;
	for (int W : {OL::Filter, OL::Cover, OL::SumpGasket, OL::HeadGasket}) Engine += R.Each[W];
	return DripWhereAnswer(R.Each[OL::SumpPlug], Engine, R.Each[OL::RearSeal]);
}

std::string HighestWet(const Bench& B)
{
	if (!B.HasEngine()) return "";
	const DeadIronLeak::KindOil* K = OilOf(B.Spec->Id);
	if (!K) return "";
	// Degreased clean, then a minute or two standing and running: what goes wet with fresh oil.
	const Rates R = Watch(B, 90);
	std::array<double, DeadIronLeak::OilLeakCount> Out{};
	for (int W = 0; W < OL::Count; ++W) Out[W] = R.Each[W] / 3600 * 120;
	DeadIronLeak::OilWet Wet;
	DeadIronLeak::StepOilWet(DeadIronLeak::OilWetSpec(), Wet, Out, 0);
	const auto Runs = DeadIronLeak::TraceAll(*K, {0, -1, 0});
	return HighestWetAnswer(DeadIronLeak::HighestFresh(*K, Wet, Runs));
}

std::string CapSludge(const Bench& B)
{
	if (!B.HasEngine() || !B.Spec->HasSlot("radiator")) return "";
	return SludgeAnswer(B.T.Systems.OilInCoolant);
}
} // namespace ObserveLeaksDetail
using namespace ObserveLeaksDetail;

void AddLeakObservers(ObserverTable& T)
{
	T.Add("drip-where", &DripWhere);
	T.Add("highest-wet", &HighestWet);
	T.Add("cap-sludge", &CapSludge);
}
} // namespace DeadIronDiagnosis
