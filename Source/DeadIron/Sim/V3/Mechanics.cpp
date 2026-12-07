#include "V3/Mechanics.h"

#include "Vehicle/SimJson.h"

#include <algorithm>

namespace DeadIronV3
{
bool FaultMap::Read(const DeadIronSim::Json& J, const Research& R, std::vector<std::string>* ErrorsOut)
{
	std::vector<std::string> Errors;
	Links.clear();
	const DeadIronSim::Json* All = J.Get("faults");
	if (!All || !All->IsObject()) Errors.push_back("fault_map: no faults object");
	else
		for (const auto& KV : All->O)
		{
			FaultLink L;
			L.Research = KV.first;
			L.Game = KV.second.Str("game");
			L.New = KV.second.Str("new");
			L.Plan = KV.second.Str("plan");
			L.bNear = KV.second.Str("fit") == "near";
			const Fault* F = R.FindFault(L.Research);
			if (!F) Errors.push_back("fault_map: " + L.Research + " is no research fault");
			else if (!F->bCore) Errors.push_back("fault_map: " + L.Research + " is an Extension fault");
			if (L.Game.empty() == L.New.empty()) Errors.push_back("fault_map: " + L.Research + " needs one of game or new");
			if (!L.Game.empty() && KV.second.Str("fit") != "same" && KV.second.Str("fit") != "near")
				Errors.push_back("fault_map: " + L.Research + " fit must be same or near");
			Links[L.Research] = L;
		}
	for (const auto& [Id, F] : R.Faults)
		if (F.bCore && !Links.count(Id)) Errors.push_back("fault_map: Core fault " + Id + " is not mapped");
	if (ErrorsOut) *ErrorsOut = Errors;
	return Errors.empty();
}

const FaultLink* FaultMap::Find(const std::string& ResearchId) const
{
	const auto It = Links.find(ResearchId);
	return It == Links.end() ? nullptr : &It->second;
}

std::vector<std::string> FaultMap::ResearchOf(const std::vector<std::string>& GameFaults) const
{
	std::vector<std::string> Out;
	for (const auto& [Id, L] : Links)
		if (!L.Game.empty() && std::find(GameFaults.begin(), GameFaults.end(), L.Game) != GameFaults.end()) Out.push_back(Id);
	return Out;
}

std::vector<std::string> FaultMap::GameOf(const std::vector<std::string>& ResearchFaults, std::vector<std::string>* NotBuilt) const
{
	std::vector<std::string> Out;
	for (const std::string& Id : ResearchFaults)
	{
		const FaultLink* L = Find(Id);
		if (!L || L->Game.empty())
		{
			if (NotBuilt) NotBuilt->push_back(Id);
			continue;
		}
		if (std::find(Out.begin(), Out.end(), L->Game) == Out.end()) Out.push_back(L->Game);
	}
	return Out;
}

std::map<std::string, double> Outputs(const Research& R, const std::vector<std::string>& Active, const Context& C)
{
	std::map<std::string, double> Out;
	for (const auto& [Key, O] : R.Outputs) Out[Key] = O.Healthy;
	for (const std::string& Id : Active)
	{
		const Fault* F = R.FindFault(Id);
		if (!F) continue;
		if ((F->Gate == EGate::Load && !C.bUnderLoad) || (F->Gate == EGate::Cold && !C.bCold)) continue;
		const auto O = R.Outputs.find(F->Output);
		if (O == R.Outputs.end()) continue;
		double& V = Out[F->Output];
		V = O->second.bMax ? std::max(V, F->Value) : std::min(V, F->Value);
	}
	return Out;
}
} // namespace DeadIronV3
