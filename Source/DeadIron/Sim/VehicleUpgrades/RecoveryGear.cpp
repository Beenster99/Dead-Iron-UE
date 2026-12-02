#include "RecoveryGear.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronVehicleUpgrades
{
bool Outline::Read(const Json& Tuning)
{
	const Json* Body = Tuning.Get("body");
	const Json* Rub = Body ? Body->Get("rub") : nullptr;
	if (!Rub || !Rub->IsObject()) return false;
	if (const Json* E = Rub->Get("ends"))
		if (E->IsArray() && E->A.size() >= 2) FrontZ = E->At(0), RearZ = E->At(1);
	Half = Rub->Num("half", Half);
	Sides = Rub->Num("sides", Sides);
	RubY = Rub->Num("y", RubY);
	return true;
}

bool InZone(const std::string& Zone, const Outline& O, const V3& At, const V3& Into)
{
	if (Zone == "front") return At.z < O.FrontZ + 0.6 && At.y < O.RubY + 0.9 && Into.z > 0.3;
	if (Zone == "under") return At.y < O.RubY && Into.y > 0.4;
	if (Zone == "sills")
		return std::fabs(At.x) > O.Sides - 0.35 && At.y < O.RubY + 0.4 && At.z > O.FrontZ + 0.6 && At.z < O.RearZ - 0.6 && std::fabs(Into.x) > 0.4;
	// (V5, the roll cage) high on her, over her doors' tops, hit from above or the side (not from below).
	if (Zone == "roof") return At.y > O.RubY + 0.7 && Into.y < 0.4;
	return false;
}

Guarded GuardKnock(const Book& B, const Fitted& On, const Outline& O, const V3& At, const V3& Into)
{
	Guarded G;
	for (const auto& E : On)
	{
		const Upgrade* U = B.Find(E.first);
		if (!U || U->GuardZone.empty() || !InZone(U->GuardZone, O, At, Into)) continue;
		const double Share = std::clamp(U->GuardShare, 0.0, 1.0) * std::clamp(E.second, 0.0, 1.0);
		if (Share > G.Taken) G.Taken = Share, G.By = U->Id;
	}
	return G;
}

double GuardBend(double TakenDepth)
{
	// (A 5 cm dent's worth bends it a fifth of the way to useless: its first knock or two cost nothing,
	// Tuning::WearFrom; four or five hard ones and it needs straightening.)
	return std::clamp(TakenDepth * 4.0, 0.0, 1.0);
}
} // namespace DeadIronVehicleUpgrades
