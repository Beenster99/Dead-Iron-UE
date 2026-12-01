#include "Fix/Locker.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronFix
{
LockerLayout LayoutOf(const V3& BoxMin, const V3& BoxMax)
{
	using namespace LockerModel;
	LockerLayout L;
	L.BoxMin = BoxMin;
	L.BoxMax = BoxMax;
	// Outboard: the side of her centre line its far face is on.
	L.Side = std::fabs(BoxMax.x) >= std::fabs(BoxMin.x) ? 1.0 : -1.0;
	const double Out = L.Side > 0 ? BoxMax.x : BoxMin.x;
	const double W = BoxMax.x - BoxMin.x, H = BoxMax.y - BoxMin.y, D = BoxMax.z - BoxMin.z;
	L.Hinge = V3(Out, BoxMin.y, 0.5 * (BoxMin.z + BoxMax.z));
	L.Scale = std::min({1.0, (W - Room) / PairX, (D - Room) / PairZ, (H - Over) / PairY});
	L.Scale = std::max(0.3, L.Scale);
	// Standing on the floor (the box's sheet, 3 mm), pushed out toward the door so the posts can be seen.
	const double Spare = std::max(0.0, W - PairX * L.Scale - Room);
	const double Mid = 0.5 * (BoxMin.x + BoxMax.x) + L.Side * Spare * 0.5;
	L.PairFoot = V3(Mid, BoxMin.y + 0.003, 0.5 * (BoxMin.z + BoxMax.z));
	L.Plus = PairToDesign(L, V3(PlusX, PostY, PostZ));
	L.Minus = PairToDesign(L, V3(MinusX, PostY, PostZ));
	L.Terminals = (L.Plus + L.Minus) * 0.5 + V3(0, 0.03, 0);
	return L;
}

V3 PairToDesign(const LockerLayout& L, const V3& P)
{
	// (On her left the pair is turned end for end, so its outboard stays outboard and its posts' row stays
	// toward her front.)
	return L.PairFoot + V3(P.x * L.Side, P.y, P.z * L.Side) * L.Scale;
}

double StepDoor(double Open, bool bOpen, double Dt)
{
	const double Step = Dt / LockerModel::SwingTime;
	return bOpen ? std::min(1.0, Open + Step) : std::max(0.0, Open - Step);
}

double DoorDegrees(double Open)
{
	const double U = std::max(0.0, std::min(1.0, Open));
	return LockerModel::OpenDeg * (U * U * (3.0 - 2.0 * U));
}

std::string MultimeterLcd(bool bOnTerminals, double Volts)
{
	const double V = bOnTerminals ? std::max(0.0, std::min(99.9, std::round(Volts * 10.0) / 10.0)) : 0.0;
	char Buf[16];
	std::snprintf(Buf, sizeof(Buf), "%.1f", V);
	return Buf;
}
} // namespace DeadIronFix
