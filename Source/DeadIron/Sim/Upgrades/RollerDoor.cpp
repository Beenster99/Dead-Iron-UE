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
