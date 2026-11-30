#include "Vehicle/BodyReach.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
bool IsWholeBodyPart(const std::string& Id) { return Id == "shell" || Id == "fixed" || Id == "fixtures"; }

BodyCut CutBodyAtBay(const V3& BodyLo, const V3& BodyHi, const std::vector<ReachBox>& Parts)
{
	BodyCut Out;
	Out.Lo = BodyLo;
	Out.Hi = BodyHi;
	const ReachBox* Engine = nullptr;
	for (const ReachBox& B : Parts)
		if (B.Part == "engine") Engine = &B;
	if (!Engine) return Out;
	// (Her nose is -z: an engine whose middle is ahead of her body's middle is in her front half.)
	const double Mid = 0.5 * (BodyLo.z + BodyHi.z);
	if (0.5 * (Engine->Lo.z + Engine->Hi.z) >= Mid) return Out;
	const double From = std::min(std::max(Engine->Hi.z, BodyLo.z), BodyHi.z);
	if (From <= BodyLo.z) return Out;
	Out.Lo.z = From;
	Out.bCut = true;
	return Out;
}

bool StandsClear(double X, double Z, double Radius, double Height, const BodyCut& Body, const std::vector<ReachBox>& Parts)
{
	// A standing cylinder against a box: the box's footprint within Radius of the axis, and overlapping in height.
	auto Hits = [&](const V3& Lo, const V3& Hi) {
		if (Hi.y < 0.0 || Lo.y > Height) return false;
		const double Dx = std::max({Lo.x - X, 0.0, X - Hi.x}), Dz = std::max({Lo.z - Z, 0.0, Z - Hi.z});
		return Dx * Dx + Dz * Dz < Radius * Radius;
	};
	if (Hits(Body.Lo, Body.Hi)) return false;
	for (const ReachBox& B : Parts)
		if (Hits(B.Lo, B.Hi)) return false;
	return true;
}
} // namespace DeadIronSim
