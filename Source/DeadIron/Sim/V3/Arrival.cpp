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

namespace
{
const char* const Lies[] = {"barn", "trees", "buried", "sections", "fire", "flood"};
}

WreckStories ReadWreckStories(const DeadIronSim::Json& J, const Research& R, std::vector<std::string>* Errors)
{
	WreckStories W;
	W.PoolLow = std::max(0, int(J.Num("pool_low", W.PoolLow)));
	W.PoolHigh = std::max(0, int(J.Num("pool_high", W.PoolHigh)));
	const DeadIronSim::Json* L = J.Get("lies");
	if (!L || !L->IsObject())
	{
		if (Errors) Errors->push_back("wrecks.json: no \"lies\"");
		return W;
	}
	for (const auto& KV : L->O)
	{
		if (std::find(std::begin(Lies), std::end(Lies), KV.first) == std::end(Lies))
		{
			if (Errors) Errors->push_back("wrecks.json: " + KV.first + " is not a wreck's lie");
			continue;
		}
		if (!KV.second.IsArray()) continue;
		for (const DeadIronSim::Json& E : KV.second.A)
		{
			const std::string Id = E.IsArray() && E.A.size() == 2 && E.A[0].T == DeadIronSim::Json::Type::String ? E.A[0].S : std::string();
			const double Wt = E.IsArray() && E.A.size() == 2 && E.A[1].T == DeadIronSim::Json::Type::Number ? E.A[1].N : 0.0;
			if (!R.Wrecks.count(Id) || Wt <= 0)
			{
				if (Errors) Errors->push_back("wrecks.json: " + KV.first + " has a story '" + Id + "' that is not a research wreck with a weight");
				continue;
			}
			W.ByLie[KV.first].push_back({Id, Wt});
		}
	}
	return W;
}

const Wreck* PickWreck(const WreckStories& W, const Research& R, const std::string& Lie, double U)
{
	const auto It = W.ByLie.find(Lie);
	if (It == W.ByLie.end() || It->second.empty()) return nullptr;
	double Sum = 0;
	for (const auto& P : It->second) Sum += P.second;
	double At = std::clamp(U, 0.0, 0.999999) * Sum;
	for (const auto& P : It->second)
	{
		if (At < P.second)
		{
			const auto Wr = R.Wrecks.find(P.first);
			return Wr == R.Wrecks.end() ? nullptr : &Wr->second;
		}
		At -= P.second;
	}
	const auto Wr = R.Wrecks.find(It->second.back().first);
	return Wr == R.Wrecks.end() ? nullptr : &Wr->second;
}

std::vector<std::string> WreckFaults(const WreckStories& W, const Wreck& Story, const FaultMap& M, const std::vector<std::string>& Has,
	const std::function<bool(const std::string&)>& Fits, const std::function<double()>& R)
{
	std::vector<std::string> Out;
	auto Ok = [&](const std::string& Id) -> std::string {
		const FaultLink* L = M.Find(Id);
		if (!L || L->Game.empty() || (Fits && !Fits(L->Game))) return std::string();
		if (std::find(Has.begin(), Has.end(), L->Game) != Has.end() || std::find(Out.begin(), Out.end(), L->Game) != Out.end()) return std::string();
		return L->Game;
	};
	for (const std::string& Id : Story.Fixed)
		if (const std::string G = Ok(Id); !G.empty()) Out.push_back(G);
	std::vector<std::string> Pool;
	for (const std::string& Id : Story.Pool)
		if (const std::string G = Ok(Id); !G.empty() && std::find(Pool.begin(), Pool.end(), G) == Pool.end()) Pool.push_back(G);
	for (int n = Story.Risk == "Low" ? W.PoolLow : W.PoolHigh; n > 0 && !Pool.empty(); --n)
	{
		const size_t I = std::min(Pool.size() - 1, size_t(R() * double(Pool.size())));
		Out.push_back(Pool[I]);
		Pool.erase(Pool.begin() + std::ptrdiff_t(I));
	}
	return Out;
}
} // namespace DeadIronV3
