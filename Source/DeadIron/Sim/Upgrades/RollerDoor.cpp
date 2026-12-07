#include "Upgrades/RollerDoor.h"

#include <algorithm>
#include <cmath>

namespace DeadIronRollerDoor
{
Span DoorSpan(int Door)
{
	Span S;
	if (Door == 0)
	{
		S.X0 = -PierX + ChannelW - Into;
		S.X1 = PostX - PostHalf - ChannelW + Into;
	}
	else
	{
		S.X0 = PostX + PostHalf + ChannelW - Into;
		S.X1 = PierX - ChannelW + Into;
	}
	return S;
}

double SwitchX(int Door) { return Door == 0 ? -PierX - SwitchIn : PierX + SwitchIn; }

double BottomY(const State& S) { return std::clamp(S.Up, 0.0, 1.0) * OpenY; }

bool TruckCanPass(const State& S) { return BottomY(S) > TruckClear; }

EEvent Press(State& S, bool bBlocked)
{
	if (S.Dir != 0)
	{
		// Moving: turned round (coming down into something can't be asked for: up is always safe).
		if (S.Dir > 0 && bBlocked) return EEvent::Refused;
		S.Dir = -S.Dir;
		return EEvent::Turned;
	}
	if (S.Up >= 1.0)
	{
		if (bBlocked) return EEvent::Refused;
		S.Dir = -1;
		return EEvent::Started;
	}
	// Shut, or stopped part way: up.
	S.Dir = +1;
	return EEvent::Started;
}

EEvent PressUp(State& S)
{
	if (S.Dir > 0 || (S.Dir == 0 && S.Up >= 1.0)) return EEvent::None;
	const bool bTurn = S.Dir < 0;
	S.Dir = +1;
	return bTurn ? EEvent::Turned : EEvent::Started;
}

EEvent PressDown(State& S, bool bBlocked)
{
	if (S.Dir < 0 || (S.Dir == 0 && S.Up <= 0.0)) return EEvent::None;
	if (bBlocked) return EEvent::Refused;
	const bool bTurn = S.Dir > 0;
	S.Dir = -1;
	return bTurn ? EEvent::Turned : EEvent::Started;
}

double Wound(const State& S) { return BottomY(S); }

double RollRadius(const State& S)
{
	// A spiral of the curtain's thickness: each turn adds Thick to the radius, so the area wound on is the
	// length times the thickness.
	const double Pi = 3.14159265358979323846;
	return std::min(RollMax, std::sqrt(RollCore * RollCore + Wound(S) * Thick / Pi));
}

double RollAngle(const State& S)
{
	// d(angle) = d(length) / r, with r^2 = core^2 + length * thick / pi: the angle is 2 pi (r - core) / thick.
	const double Pi = 3.14159265358979323846;
	const double R = std::sqrt(RollCore * RollCore + Wound(S) * Thick / Pi);
	return 2.0 * Pi * (R - RollCore) / Thick;
}

EEvent Step(State& S, double Dt, bool bBlocked)
{
	if (S.Dir == 0 || Dt <= 0.0) return EEvent::None;
	if (S.Dir < 0 && bBlocked)
	{
		S.Dir = +1;
		return EEvent::Reversed;
	}
	S.Up += S.Dir * Dt / RunSeconds;
	if (S.Up <= 0.0)
	{
		S.Up = 0.0;
		S.Dir = 0;
		return EEvent::Shut;
	}
	if (S.Up >= 1.0)
	{
		S.Up = 1.0;
		S.Dir = 0;
		return EEvent::Opened;
	}
	return EEvent::None;
}

void Slats(const State& S, std::vector<double>& Out)
{
	Out.clear();
	for (double Y = BottomY(S); Y < Clear - 1e-9; Y += Pitch) Out.push_back(Y);
}

void Circles(int Door, const State& S, std::vector<Circle>& Out)
{
	if (TruckCanPass(S)) return;
	const Span Sp = DoorSpan(Door);
	const double R = 0.35, Step = 0.4;
	const int N = std::max(2, int(std::ceil(Sp.Width() / Step)) + 1);
	for (int k = 0; k < N; k++)
		Out.push_back({Sp.X0 + Sp.Width() * k / (N - 1), PlaneZ, R});
}
} // namespace DeadIronRollerDoor
