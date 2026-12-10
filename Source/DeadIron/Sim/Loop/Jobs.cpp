#include "Loop/Jobs.h"

#include "Contracts/Contracts.h"
#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace DeadIronLoop
{
bool BonusTuning::Load(const DeadIronSim::Json& J)
{
	PayShare = std::max(0.0, J.Num("payShare", PayShare));
	Rep = std::max(0, int(J.Num("rep", Rep)));
	Near = std::max(1.0, J.Num("near", Near));
	return true;
}

std::vector<Need> ParseNeeds(const std::vector<std::string>& Texts, std::vector<std::string>* Bad)
{
	std::vector<Need> Out;
	for (const std::string& T : Texts)
	{
		Need N;
		if (Need::Parse(T, N)) Out.push_back(N);
		else if (Bad) Bad->push_back(T);
	}
	return Out;
}

std::vector<size_t> Able(const Fleet& F, const std::vector<std::string>& Needs)
{
	const std::vector<Need> Ns = ParseNeeds(Needs);
	std::vector<size_t> Out;
	for (size_t I = 0; I < F.size(); ++I)
		if (MeetsAll(F[I].Caps, Ns)) Out.push_back(I);
	return Out;
}

bool FleetCan(const Fleet& F, const std::vector<std::string>& Needs)
{
	if (Needs.empty()) return true;
	return !Able(F, Needs).empty();
}

std::string FleetMissing(const Fleet& F, const std::vector<std::string>& Needs)
{
	if (FleetCan(F, Needs)) return std::string();
	const std::vector<Need> Ns = ParseNeeds(Needs);
	// (The truck that comes nearest: the fewest needs it can't do. No trucks: everything is missing.)
	std::string Best = Missing(Capabilities(), Ns);
	size_t BestN = Ns.size() + 1;
	for (const FleetTruck& T : F)
	{
		size_t N = 0;
		for (const Need& X : Ns)
			if (!Meets(T.Caps, X)) ++N;
		if (N < BestN)
		{
			BestN = N;
			Best = Missing(T.Caps, Ns);
		}
	}
	return Best;
}

int CreditPick(const Fleet& Near, const std::vector<std::string>& Needs)
{
	if (Near.empty()) return -1;
	const std::vector<Need> Ns = ParseNeeds(Needs);
	int Best = -1, BestScore = -1;
	for (size_t I = 0; I < Near.size(); ++I)
	{
		const int Score = (MeetsAll(Near[I].Caps, Ns) ? 2 : 0) + (Near[I].bOwnRestoration ? 1 : 0);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = int(I);
		}
	}
	return Best;
}

std::string RecoveredWords(const std::string& Lie)
{
	if (Lie == "barn") return "you pulled out of a barn";
	if (Lie == "trees") return "you dragged out of the trees";
	if (Lie == "buried") return "you dug out of the ground";
	if (Lie == "sections") return "you brought in in pieces";
	if (Lie == "fire") return "you saved from a burnt-out wreck";
	if (Lie == "flood") return "you dragged out of the flood";
	return "you brought back from a wreck";
}

std::string TruckWords(const FleetTruck& T)
{
	const std::string Name = "the " + (T.Title.empty() ? T.Kind : T.Title);
	return T.bOwnRestoration ? Name + " " + RecoveredWords(T.Lie) : Name;
}

void ApplyVariant(DeadIronContracts::Offer& O, const std::vector<std::string>& Needs, double PayBy, const std::string& Words)
{
	for (const std::string& N : Needs)
		if (std::find(O.Needs.begin(), O.Needs.end(), N) == O.Needs.end()) O.Needs.push_back(N);
	if (PayBy > 0.0 && PayBy != 1.0 && O.Pay > 0) O.Pay = std::max(5, int(std::lround(O.Pay * PayBy / 5.0)) * 5);
	if (!Words.empty()) O.Brief = O.Brief.empty() ? Words : O.Brief + " " + Words;
}

std::string NeedsLine(const std::vector<std::string>& Needs)
{
	const std::vector<Need> Ns = ParseNeeds(Needs);
	if (Ns.empty()) return std::string();
	std::string O;
	for (const Need& N : Ns) O += (O.empty() ? "" : ", ") + N.Words();
	O[0] = char(std::toupper(static_cast<unsigned char>(O[0])));
	return O + ".";
}
} // namespace DeadIronLoop
