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

bool CutBodyAtFloor(BodyCut& Body, double X, double Z0, double Z1, double Y, const std::vector<ReachBox>& Parts, ReachBox& Under, bool& bWhole)
{
	bWhole = false;
	if (X <= 0.0 || Z1 <= Z0) return false;
	// (Not over her body box, or lower than its foot: nothing to cut.)
	if (Y <= Body.Lo.y + 0.05 || Y >= Body.Hi.y || Z1 <= Body.Lo.z || Z0 >= Body.Hi.z) return false;
	const double Mx = 0.0, Mz = 0.5 * (Z0 + Z1);
	for (const ReachBox& B : Parts)
		if (B.Part == "roof" && B.Lo.y > Y && Mx >= B.Lo.x && Mx <= B.Hi.x && Mz >= B.Lo.z && Mz <= B.Hi.z) return false;
	Under.Part = "underFloor";
	Under.Lo = V3(Body.Lo.x, Body.Lo.y, std::max(Z0, Body.Lo.z));
	Under.Hi = V3(Body.Hi.x, Y, Body.Hi.z);
	Under.bFloor = true;
	if (Z0 <= Body.Lo.z + 0.05)
	{
		Body.Hi.y = Y;
		Body.bFloor = true;
		bWhole = true;
		return true;
	}
	Body.Hi.z = Z0;
	return true;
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

namespace
{
// The tops of a truck's ledges ahead of Feet, in the order they are tried.
std::vector<V3> LedgesAhead(const V3& Feet, const V3& Fwd, double Radius, double LeastRise, double MostRise, const ClimbRay& Ray)
{
	std::vector<V3> Out;
	const V3 Up(0, 1, 0);
	// Each face met ahead (a low one may be a spring under her, a higher one her bumper or wing), and the
	// tops found a little way past it.
	for (const double H : FClimb::SideAt)
	{
		const V3 A = Feet + Up * H;
		ClimbHit Side;
		if (!Ray(A, A + Fwd * (Radius + FClimb::Reach), Side) || !Side.bTruck || Side.bStartInside) continue;
		for (const double In : FClimb::InAt)
		{
			const V3 Over = V3(Side.At.x, Feet.y, Side.At.z) + Fwd * In;
			ClimbHit Top;
			if (!Ray(Over + Up * (MostRise + 0.2), Over + Up * (LeastRise - 0.05), Top)) continue;
			if (!Top.bTruck || Top.bStartInside || Top.Normal.y < 0.6) continue;
			const double Rise = Top.At.y - Feet.y;
			if (Rise < LeastRise || Rise > MostRise) continue;
			bool bSeen = false;
			for (const V3& P : Out) bSeen = bSeen || (P - Top.At).LengthSq() < 0.03 * 0.03;
			if (!bSeen) Out.push_back(Top.At);
		}
	}
	return Out;
}

// Her open load floor's edge ahead of Feet on the ground (FClimb::MostOntoFloor): its face met ahead, and a
// floor top a little past it, higher than a ledge is climbed, up to MostOntoFloor. Nothing if a ledge is
// found the usual way first.
bool FloorAhead(const V3& Feet, const V3& Fwd, double Radius, const ClimbRay& Ray, V3& Out)
{
	const V3 Up(0, 1, 0);
	for (const double H : FClimb::SideAt)
	{
		const V3 A = Feet + Up * H;
		ClimbHit Side;
		if (!Ray(A, A + Fwd * (Radius + FClimb::Reach), Side) || !Side.bTruck || Side.bStartInside) continue;
		for (const double In : FClimb::InAt)
		{
			const V3 Over = V3(Side.At.x, Feet.y, Side.At.z) + Fwd * In;
			ClimbHit Top;
			if (!Ray(Over + Up * (FClimb::MostOntoFloor + 0.2), Over + Up * (FClimb::MostRise - 0.05), Top)) continue;
			if (!Top.bTruck || !Top.bFloor || Top.bStartInside || Top.Normal.y < 0.6) continue;
			const double Rise = Top.At.y - Feet.y;
			if (Rise <= FClimb::MostRise || Rise > FClimb::MostOntoFloor) continue;
			Out = Top.At;
			return true;
		}
	}
	return false;
}

// Feet is where they stand now (Start on the ground, or a ledge on the way up: bRoom whether there is
// room to stand on it).
bool ClimbOn(const V3& Start, const V3& Feet, bool bRoom, const V3& Fwd, double Radius, int Step, const ClimbRay& Ray, const ClimbRoom& Room, ClimbPath& Out)
{
	if (Step >= FClimb::MostSteps) return false;
	const double Least = Step == 0 ? FClimb::MinRise : FClimb::MinStep;
	const double Most = Step == 0 ? FClimb::MostRise : (bRoom ? FClimb::MostStepUp : FClimb::MostFromFoothold);
	for (const V3& Top : LedgesAhead(Feet, Fwd, Radius, Least, Most, Ray))
	{
		if (Top.y - Start.y > FClimb::MostScramble) continue;
		// Higher and beyond first; else this ledge, if there is room on it.
		const bool bFits = Room(Top);
		if (ClimbOn(Start, Top, bFits, Fwd, Radius, Step + 1, Ray, Room, Out)) return true;
		if (bFits)
		{
			Out.Feet = Top;
			Out.Steps = Step + 1;
			return true;
		}
	}
	return false;
}
} // namespace

bool FindClimbPath(const V3& Feet, const V3& Fwd, double Radius, const ClimbRay& Ray, const ClimbRoom& Room, ClimbPath& Out)
{
	if (ClimbOn(Feet, Feet, true, Fwd, Radius, 0, Ray, Room, Out)) return true;
	// (Else straight up onto her bed's or deck's edge, higher than a ledge: FClimb::MostOntoFloor.)
	V3 Top;
	if (!FloorAhead(Feet, Fwd, Radius, Ray, Top) || !Room(Top)) return false;
	Out.Feet = Top;
	Out.Steps = 1;
	return true;
}

bool RayBoxes(const V3& From, const V3& To, const BodyCut& Body, const std::vector<ReachBox>& Parts, ClimbHit& Hit)
{
	const V3 D = To - From;
	double Best = 2.0;
	auto Try = [&](const V3& Lo, const V3& Hi, bool bFloor) {
		const double F[3] = {From.x, From.y, From.z}, Dd[3] = {D.x, D.y, D.z}, L[3] = {Lo.x, Lo.y, Lo.z}, H[3] = {Hi.x, Hi.y, Hi.z};
		double T0 = 0.0, T1 = 1.0;
		int Axis = -1;
		double Sign = 0.0;
		for (int a = 0; a < 3; a++)
		{
			if (std::fabs(Dd[a]) < 1e-12)
			{
				if (F[a] < L[a] || F[a] > H[a]) return;
				continue;
			}
			double Ta = (L[a] - F[a]) / Dd[a], Tb = (H[a] - F[a]) / Dd[a];
			double S = -1.0;
			if (Ta > Tb) std::swap(Ta, Tb), S = 1.0;
			if (Ta > T0) T0 = Ta, Axis = a, Sign = S;
			T1 = std::min(T1, Tb);
			if (T0 > T1) return;
		}
		if (T0 >= Best) return;
		Best = T0;
		Hit.At = From + D * T0;
		Hit.Normal = V3(Axis == 0 ? Sign : 0.0, Axis == 1 ? Sign : 0.0, Axis == 2 ? Sign : 0.0);
		Hit.bTruck = true;
		Hit.bStartInside = Axis < 0;
		Hit.bFloor = bFloor;
	};
	Try(Body.Lo, Body.Hi, Body.bFloor);
	for (const ReachBox& B : Parts) Try(B.Lo, B.Hi, B.bFloor);
	return Best <= 1.0;
}
} // namespace DeadIronSim
