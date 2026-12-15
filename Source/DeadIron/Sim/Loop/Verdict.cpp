#include "Loop/Verdict.h"

#include <algorithm>
#include <cmath>

#include "Loop/Scarcity.h"
#include "Vehicle/SimJson.h"

namespace DeadIronLoop
{
namespace
{
int Round(double V) { return int(std::lround(std::max(0.0, V))); }

std::string Label(const DeadIronSurvey::PartLook& P) { return P.Label.empty() ? P.Id : P.Label; }

std::string Listed(const std::vector<std::string>& L)
{
	std::string S;
	for (size_t I = 0; I < L.size(); ++I) S += (I == 0 ? "" : I + 1 == L.size() ? " and " : ", ") + L[I];
	return S;
}

std::string Lower1(std::string S)
{
	// "Driver's door" -> "driver's door" (but leave a name like "Ranger" alone after the first word).
	if (!S.empty() && S[0] >= 'A' && S[0] <= 'Z' && (S.size() < 2 || !(S[1] >= 'A' && S[1] <= 'Z'))) S[0] = char(S[0] - 'A' + 'a');
	return S;
}
} // namespace

void VerdictTuning::Read(const DeadIronSim::Json& J)
{
	const DeadIronSim::Json* V = J.Get("verdict");
	if (!V) return;
	if (const DeadIronSim::Json* W = V->Get("work"))
		for (size_t I = 0; I < 5 && I < W->Size(); ++I) Work[I] = std::max(0.0, W->At(I));
	UnknownWork = V->Num("unknownWork", UnknownWork);
	Keep = std::clamp(int(V->Num("keep", Keep)), 0, 4);
	KeepNeeded = V->Num("keepNeeded", KeepNeeded);
	KeepSpare = V->Num("keepSpare", KeepSpare);
	ScrapPerKg = V->Num("scrapPerKg", ScrapPerKg);
	RestoredBy = V->Num("restoredBy", RestoredBy);
	Margin = std::max(0.0, V->Num("margin", Margin));
}

const char* ChoiceWord(EChoice C)
{
	switch (C)
	{
	case EChoice::Break: return "break it for parts";
	case EChoice::Sell: return "sell it as found";
	default: return "restore it";
	}
}

Verdict Judge(const VerdictInput& In, const VerdictTuning& T)
{
	Verdict V;
	double Work = 0, KeptKg = 0;
	for (const VerdictPart& P : In.Parts)
	{
		const double New = std::max(0, P.Look.New);
		// Restore: put right as its grade says; a missing part is a new one; one not looked at, a guess.
		const int Gi = std::clamp(int(P.G), 0, 4);
		const double Share = P.bMissing ? T.Work[4] : P.bSurveyed ? T.Work[Gi] : T.UnknownWork;
		Work += New * Share;
		const bool bRenew = P.bMissing || (P.bSurveyed && Gi >= 4);
		if (bRenew && P.bScarce)
			V.HardToGet.push_back(Lower1(Label(P.Look)) + " (" + (P.Supply.empty() ? std::string("scarce") : P.Supply) + ", an order takes " + DaysWords(P.OrderDays) + ")");
		// Break: a big part on it, surveyed and good enough, is kept.
		if (!P.bMissing && P.bSurveyed && P.bBig && Gi <= T.Keep)
		{
			KeptPart K;
			K.Label = Label(P.Look);
			K.G = P.G;
			K.For = P.NeededBy;
			K.Worth = Round(New * (P.NeededBy.empty() ? T.KeepSpare : T.KeepNeeded));
			V.Kept.push_back(K);
			V.KeptWorth += K.Worth;
			KeptKg += P.Look.Mass;
		}
	}
	std::stable_sort(V.Kept.begin(), V.Kept.end(), [](const KeptPart& A, const KeptPart& B) {
		if (A.For.empty() != B.For.empty()) return !A.For.empty();
		return A.Worth > B.Worth;
	});
	V.Work = Round(Work);
	V.RestoredWorth = Round(In.Restored * T.RestoredBy);
	V.Shell = Round(std::max(0.0, In.Kg - KeptKg) * T.ScrapPerKg);
	V.AsFound = std::max(0, In.AsFound);
	V.RestoreNet = V.RestoredWorth - V.Work;
	V.BreakNet = V.KeptWorth + V.Shell;
	V.SellNet = V.AsFound;
	// The best, unless another is within the margin of it: then restoring (the heart of the game), then breaking.
	struct Opt
	{
		EChoice C;
		int Net;
	};
	const Opt All[] = {{EChoice::Restore, V.RestoreNet}, {EChoice::Break, V.BreakNet}, {EChoice::Sell, V.SellNet}};
	int Best = All[0].Net;
	for (const Opt& O : All) Best = std::max(Best, O.Net);
	const double Near = std::abs(double(Best)) * T.Margin;
	for (const Opt& O : All)
		if (double(O.Net) >= Best - Near)
		{
			V.Advice = O.C;
			break;
		}
	return V;
}

std::vector<std::string> Lines(const Verdict& V)
{
	std::vector<std::string> L;
	std::string R = "Restore it: about " + DeadIronSurvey::Pounds(V.Work) + " pounds of parts and supplies, and it sells for about " + DeadIronSurvey::Pounds(V.RestoredWorth) + " restored.";
	if (!V.HardToGet.empty()) R += " Hard to get: the " + Listed(V.HardToGet) + ".";
	L.push_back(R);
	std::string B = "Break it for parts: ";
	if (V.Kept.empty()) B += "nothing on it is worth keeping, " + DeadIronSurvey::Pounds(V.Shell) + " pounds for it as scrap.";
	else
	{
		std::vector<std::string> Each;
		for (size_t I = 0; I < V.Kept.size() && I < 4; ++I)
		{
			const KeptPart& K = V.Kept[I];
			Each.push_back(Lower1(K.Label) + " (" + DeadIronSurvey::GradeName(K.G) + (K.For.empty() ? std::string(", a spare") : ", for " + K.For) + ")");
		}
		if (V.Kept.size() > 4) Each.push_back(std::to_string(V.Kept.size() - 4) + " more");
		B += "keep the " + Listed(Each) + ", about " + DeadIronSurvey::Pounds(V.KeptWorth) + " pounds, and " + DeadIronSurvey::Pounds(V.Shell) + " for the shell as scrap.";
	}
	L.push_back(B);
	L.push_back("Sell it as found: a buyer offers " + DeadIronSurvey::Pounds(V.AsFound) + " pounds.");
	L.push_back(std::string("Advice: ") + ChoiceWord(V.Advice) + ". You choose.");
	return L;
}

std::string ShortWords(const Verdict& V) { return std::string("best: ") + ChoiceWord(V.Advice); }
} // namespace DeadIronLoop
