#include "V3/Arrival.h"

#include "Vehicle/SimJson.h"

#include <algorithm>

namespace DeadIronV3
{
Arrival ReadArrival(const DeadIronSim::Json& J, const FaultMap& M, std::vector<std::string>* Errors)
{
	Arrival A;
	A.RunnerExtra = std::max(0, int(J.Num("runner_extra", A.RunnerExtra)));
	A.NonStarterExtra = std::max(0, int(J.Num("nonstarter_extra", A.NonStarterExtra)));
	if (const DeadIronSim::Json* L = J.Get("runner"); L && L->IsArray())
		for (const DeadIronSim::Json& E : L->A)
		{
			const std::string Id = E.T == DeadIronSim::Json::Type::String ? E.S : std::string();
			const FaultLink* F = M.Find(Id);
			if (!F || F->Game.empty())
			{
				if (Errors) Errors->push_back("arrival.json: runner " + Id + " is not a built Core fault");
				continue;
			}
			A.Runner.push_back(Id);
		}
	return A;
}

std::vector<std::string> PickArrival(const Arrival& A, const FaultMap& M, bool bRunner, const std::vector<std::string>& Has,
	const std::function<bool(const std::string&)>& Fits, const std::function<double()>& R)
{
	std::vector<std::string> Pool;
	auto Add = [&](const FaultLink& L) {
		if (L.Game.empty() || (Fits && !Fits(L.Game))) return;
		if (std::find(Has.begin(), Has.end(), L.Game) != Has.end()) return;
		if (std::find(Pool.begin(), Pool.end(), L.Game) == Pool.end()) Pool.push_back(L.Game);
	};
	if (bRunner)
	{
		for (const std::string& Id : A.Runner)
			if (const FaultLink* L = M.Find(Id)) Add(*L);
	}
	else
		for (const auto& KV : M.Links) Add(KV.second);
	std::vector<std::string> Out;
	for (int n = bRunner ? A.RunnerExtra : A.NonStarterExtra; n > 0 && !Pool.empty(); --n)
	{
		const size_t I = std::min(Pool.size() - 1, size_t(R() * double(Pool.size())));
		Out.push_back(Pool[I]);
		Pool.erase(Pool.begin() + std::ptrdiff_t(I));
	}
	return Out;
}
} // namespace DeadIronV3
