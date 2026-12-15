#include "V3/Pilot.h"

#include "Vehicle/SimJson.h"

namespace DeadIronV3
{
std::vector<Variant> ReadVariants(const DeadIronSim::Json& Pilot, std::vector<std::string>* Bad)
{
	std::vector<Variant> Out;
	const DeadIronSim::Json* All = Pilot.Get("variants");
	if (!All || !All->IsObject()) return Out;
	for (const auto& KV : All->O)
	{
		if (!KV.second.IsObject()) continue;
		Variant V;
		V.Id = KV.first;
		V.Kind = KV.second.Str("kind", "");
		V.Offer = KV.second.Str("offer", "");
		V.Name = KV.second.Str("name", V.Offer);
		V.bMech = KV.second.Bool("mech", false);
		V.bAudio = KV.second.Bool("audio", false);
		V.bOnly = KV.second.Bool("only", false);
		if (V.Kind.empty() || V.Offer.empty() || V.Offer == V.Kind)
		{
			if (Bad) Bad->push_back(V.Id);
			continue;
		}
		Out.push_back(V);
	}
	return Out;
}

const Variant* FindById(const std::vector<Variant>& All, const std::string& Id)
{
	for (const Variant& V : All)
		if (V.Id == Id) return &V;
	return nullptr;
}

const Variant* FindByOffer(const std::vector<Variant>& All, const std::string& Offer)
{
	for (const Variant& V : All)
		if (V.Offer == Offer) return &V;
	return nullptr;
}

const Variant* OnlyFor(const std::vector<Variant>& All, const std::string& Kind)
{
	for (const Variant& V : All)
		if (V.bOnly && V.Kind == Kind) return &V;
	return nullptr;
}
} // namespace DeadIronV3
