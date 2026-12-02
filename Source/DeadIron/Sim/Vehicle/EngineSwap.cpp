// Docs/DieselConversion.md; see EngineSwap.h.
#include "EngineSwap.h"

#include "SimJson.h"

namespace DeadIronSim
{
std::vector<std::string> EngineChoices(const Json& Tuning)
{
	std::vector<std::string> Out;
	if (const Json* E = Tuning.Get("engines"); E && E->IsObject())
		for (const auto& KV : E->O) Out.push_back(KV.first);
	return Out;
}

bool WithEngine(Json& Tuning, const std::string& Place, std::string* Error)
{
	if (Place.empty() || Place == "engine") return true;
	const Json* All = Tuning.Get("engines");
	const Json* E = All && All->IsObject() ? All->Get(Place) : nullptr;
	if (!E || !E->IsObject())
	{
		if (Error) *Error = "no tuning for the engine " + Place + " (\"engines\" in her Data/Sim/Vehicles file)";
		return false;
	}
	const Json Entry = *E;   // (a copy: Tuning's members change under it)
	Tuning.T = Json::Type::Object;
	for (const auto& KV : Entry.O)
	{
		if (!KV.first.empty() && KV.first[0] == '_') continue;   // (its notes)
		if (KV.first == "slots" && KV.second.IsObject())
		{
			Json& Slots = Tuning.O["slots"];
			if (!Slots.IsObject())
			{
				Slots = Json();
				Slots.T = Json::Type::Object;
			}
			for (const auto& S : KV.second.O) Slots.O[S.first] = S.second;
			continue;
		}
		Tuning.O[KV.first] = KV.second;
	}
	return true;
}

std::string EngineFuel(const Json& Tuning, const std::string& Place)
{
	Json T = Tuning;
	if (!WithEngine(T, Place)) return std::string();
	const Json* E = T.Get("engine");
	return E ? E->Str("fuel", "diesel") : std::string();
}
} // namespace DeadIronSim
