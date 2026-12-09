#include "Shop/TruckSale.h"

#include <algorithm>
#include <cmath>

#include "Condition/Condition.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"

namespace DeadIronShop
{
void SaleTuning::Read(const DeadIronSim::Json& Prices)
{
	const DeadIronSim::Json* J = Prices.Get("sale");
	if (!J) return;
	Margin = std::min(1.0, std::max(0.0, J->Num("margin", Margin)));
	Seeds = std::max(1, int(J->Num("seeds", Seeds)));
	PerNeed = std::max(0.0, J->Num("perNeed", PerNeed));
	MechFloor = std::min(1.0, std::max(0.0, J->Num("runningFloor", MechFloor)));
	Least = std::min(1.0, std::max(0.0, J->Num("least", Least)));
	Buyer = std::max(0.0, J->Num("buyer", Buyer));
}

double ScoreAtAge(const std::vector<DeadIronSurvey::PartLook>& Parts, double Age, const DeadIronSurvey::Tuning& Survey, int Seeds)
{
	// The best of Seeds trucks dealt at that age, so a lucky one is no better than the reference.
	double Best = 1.0;
	for (int Seed = 1; Seed <= std::max(1, Seeds); ++Seed)
	{
		double Weight = 0, Sum = 0;
		for (const DeadIronSurvey::PartLook& P : Parts)
		{
			DeadIronWorkshop::PartFinish F;
			DeadIronCondition::Starting(F, P.Id, Age, Seed * 7919);
			DeadIronSurvey::PartLook A;
			A.Rust = F.Rust;
			A.Holes = F.Holes;
			const double W = std::max(1, P.New);
			Weight += W;
			Sum += W * DeadIronSurvey::Score(A, Survey);
		}
		if (Weight > 0) Best = std::min(Best, Sum / Weight);
	}
	return Best;
}

double BodyScore(const SaleLook& Look, const DeadIronSurvey::Tuning& Survey)
{
	// Each part's score weighed by its price new; a missing part as past saving, weighed as an average part.
	double Weight = 0, Sum = 0;
	for (const DeadIronSurvey::PartLook& P : Look.Parts)
	{
		const double W = std::max(1, P.New);
		Weight += W;
		Sum += W * DeadIronSurvey::Score(P, Survey);
	}
	const double Each = Look.Parts.empty() ? 1.0 : Weight / double(Look.Parts.size());
	Weight += Each * std::max(0, Look.Off);
	Sum += Each * std::max(0, Look.Off);
	return Weight > 0 ? std::min(1.0, Sum / Weight) : 1.0;
}

SaleValue Value(int Refurbished, const SaleLook& Look, const std::vector<VehicleCondition>& Conditions, const DeadIronSurvey::Tuning& Survey, const SaleTuning& T)
{
	SaleValue V;
	V.Score = BodyScore(Look, Survey);
	// The reference points: sound (score 0) is worth all of it; each condition's parts at its age are
	// worth Margin of its share; past saving (score 1) the least. Scores rising, shares falling.
	std::vector<std::pair<double, double>> Points = {{0.0, 1.0}};
	for (const VehicleCondition& C : Conditions)
	{
		if (C.Age <= 0.001) continue;   // new: the sound end already
		const double S = ScoreAtAge(Look.Parts, C.Age, Survey, T.Seeds);
		Points.emplace_back(S, std::min(1.0, C.Share * T.Margin));
	}
	Points.emplace_back(1.0, T.Least);
	std::sort(Points.begin(), Points.end());
	for (size_t I = 1; I < Points.size(); ++I) Points[I].second = std::min(Points[I].second, Points[I - 1].second);
	V.Body = Points.back().second;
	if (V.Score <= Points.front().first) V.Body = Points.front().second;
	else
		for (size_t I = 1; I < Points.size(); ++I)
			if (V.Score <= Points[I].first)
			{
				const double Span = std::max(1e-9, Points[I].first - Points[I - 1].first);
				V.Body = Points[I - 1].second + (V.Score - Points[I - 1].first) / Span * (Points[I].second - Points[I - 1].second);
				break;
			}
	int Needs = 0;
	for (const int N : Look.FaultNeeds) Needs += std::max(1, N);
	V.Running = std::max(T.MechFloor, 1.0 - T.PerNeed * Needs);
	V.Share = std::max(T.Least, V.Body * V.Running);
	V.Pounds = Refurbished > 0 ? std::max(1, int(std::floor(Refurbished * V.Share * T.Buyer))) : 0;
	return V;
}

const char* BodyWords(double Score)
{
	if (Score < 0.05) return "sound";
	if (Score < 0.15) return "tidy";
	if (Score < 0.3) return "fair";
	if (Score < 0.5) return "tired";
	if (Score < 0.75) return "rotten";
	return "scrap";
}

const char* RunningWords(const SaleLook& Look)
{
	if (Look.FaultNeeds.empty()) return "runs well";
	int Needs = 0;
	for (const int N : Look.FaultNeeds) Needs += std::max(1, N);
	return Needs <= 2 ? "runs, with a fault or two" : "needs work to run right";
}

std::string OfferLine(const std::string& Title, const SaleLook& Look, const SaleValue& V)
{
	std::string S = "A buyer offers " + DeadIronSurvey::Pounds(V.Pounds) + " pounds for the " + Title + ": body " + BodyWords(V.Score) + ", " + RunningWords(Look);
	if (Look.Off > 0) S += ", " + std::to_string(Look.Off) + (Look.Off == 1 ? " part missing" : " parts missing");
	return S + ".";
}
} // namespace DeadIronShop
