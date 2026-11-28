#include "Contracts/Fixed.h"

#include "Vehicle/SimJson.h"

#include <cmath>

namespace DeadIronContracts
{
std::vector<FixedCard> ReadFixed(const DeadIronSim::Json& J, const std::vector<TypeDef>& Types, std::vector<std::string>* Skipped)
{
	std::vector<FixedCard> Out;
	const DeadIronSim::Json* A = J.Get("cards");
	if (!A || !A->IsArray()) return Out;
	for (const DeadIronSim::Json& R : A->A)
	{
		const std::string Type = R.Str("type");
		const TypeDef* T = FindType(Types, Type);
		if (!T)
		{
			if (Skipped) Skipped->push_back(Type);
			continue;
		}
		FixedCard C;
		C.Job = R.Str("job");
		C.What = FromType(*T, Source::Board);
		C.What.Title = R.Str("title", C.What.Title);
		C.What.Brief = R.Str("brief", C.What.Brief);
		C.What.Caller = R.Str("caller");
		C.What.PlaceName = R.Str("place");
		C.What.X = R.Num("x");
		C.What.Z = R.Num("z");
		if (R.Get("pay")) C.What.Pay = static_cast<int>(std::lround(R.Num("pay")));
		if (R.Get("boardMinutes")) C.What.BoardSeconds = R.Num("boardMinutes") * 60.0;
		if (R.Get("workMinutes")) C.What.WorkSeconds = R.Num("workMinutes") * 60.0;
		C.What.Seed = "fixed:" + C.Job;
		Goal G;
		G.Kind = "custom";
		G.Arg = RecoveryJobKey();
		G.Who = C.Job;
		C.What.Goals.push_back(G);
		Out.push_back(C);
	}
	return Out;
}

Prices Prices::Read(const DeadIronSim::Json& J)
{
	Prices P;
	P.bFirstFree = J.Bool("firstFree", true);
	P.Other = static_cast<int>(std::lround(J.Num("other", 0)));
	if (const DeadIronSim::Json* K = J.Get("kinds"); K && K->IsObject())
		for (const auto& KV : K->O) P.Kinds[KV.first] = static_cast<int>(std::lround(KV.second.N));
	return P;
}

int Prices::Of(const std::string& Kind) const
{
	const auto It = Kinds.find(Kind);
	return It == Kinds.end() ? Other : It->second;
}

int PriceNow(const Prices& P, const std::string& Kind, bool bIsTruck, bool bHadFreeTruck)
{
	if (P.bFirstFree && bIsTruck && !bHadFreeTruck) return 0;
	return P.Of(Kind);
}
} // namespace DeadIronContracts
