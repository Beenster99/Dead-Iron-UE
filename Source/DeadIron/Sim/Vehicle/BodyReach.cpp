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

bool StandsClearAt(double X, double Floor, double Z, double Radius, double Height, const BodyCut& Body, const std::vector<ReachBox>& Parts)
{
	auto Hits = [&](const V3& Lo, const V3& Hi) {
		if (Hi.y <= Floor + 0.02 || Lo.y >= Floor + Height) return false;
		const double Dx = std::max({Lo.x - X, 0.0, X - Hi.x}), Dz = std::max({Lo.z - Z, 0.0, Z - Hi.z});
		return Dx * Dx + Dz * Dz < Radius * Radius;
	};
	if (Hits(Body.Lo, Body.Hi)) return false;
	for (const ReachBox& B : Parts)
		if (Hits(B.Lo, B.Hi)) return false;
	return true;
}

std::vector<ClimbSpot> ClimbSpots(const BodyCut& Body, const std::vector<ReachBox>& Parts, double Radius, double Height, double Step)
{
	std::vector<ClimbSpot> Out;
	for (const ReachBox& B : Parts)
	{
		const double Top = B.Hi.y;
		if (Top < FClimb::MinRise || Top > FClimb::MostRise) continue;
		for (double x = B.Lo.x; x <= B.Hi.x + 1e-9; x += Step)
			for (double z = B.Lo.z; z <= B.Hi.z + 1e-9; z += Step)
			{
				if (!StandsClearAt(x, Top, z, Radius, Height, Body, Parts)) continue;
				// Got up to from the ground: somewhere clear to stand within Reach of the part's edge, toward this spot.
				bool bFrom = false;
				for (int a = 0; a < 16 && !bFrom; a++)
				{
					const double Ang = a * 3.14159265358979323846 / 8.0;
					const double Dx = std::cos(Ang), Dz = std::sin(Ang);
					// (Out from the spot until off the part's footprint, then up to Reach further.)
					double d = 0.0;
					while (d < 3.0 && x + Dx * d >= B.Lo.x && x + Dx * d <= B.Hi.x && z + Dz * d >= B.Lo.z && z + Dz * d <= B.Hi.z) d += Step;
					for (double e = Radius; e <= Radius + FClimb::Reach && !bFrom; e += Step)
						bFrom = StandsClear(x + Dx * (d + e), z + Dz * (d + e), Radius, Height, Body, Parts);
				}
				if (bFrom) Out.push_back({V3(x, Top, z), B.Part});
			}
	}
	return Out;
}
} // namespace DeadIronSim
