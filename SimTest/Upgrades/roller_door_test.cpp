// The fourth wall's two roller doors (Source/DeadIron/Sim/Upgrades/RollerDoor). Docs/Upgrades.md.
#include "simtest.h"

#include "Upgrades/RollerDoor.h"

#include <cmath>
#include <vector>

using namespace DeadIronRollerDoor;

namespace
{
// Runs a door Seconds at 60 steps a second; the last event that wasn't None.
EEvent Run(State& S, double Seconds, bool bBlocked = false)
{
	EEvent Last = EEvent::None;
	for (int k = 0; k < int(Seconds * 60.0 + 0.5); k++)
	{
		const EEvent E = Step(S, 1.0 / 60.0, bBlocked);
		if (E != EEvent::None) Last = E;
	}
	return Last;
}
} // namespace

int main()
{
	SIMTEST_SECTION("Where they hang: on the barn's own column, no pier of their own between them");
	{
		const Span W = DoorSpan(0), E = DoorSpan(1);
		SIMTEST_CHECK(W.X0 < W.X1 && E.X0 < E.X1, "each door has a width");
		SIMTEST_CHECK(W.X1 < PostX - PostHalf && E.X0 > PostX + PostHalf, "they stop either side of the column, not on it");
		SIMTEST_NEAR(W.X1 - Into, PostX - PostHalf - ChannelW, 1e-9, "the west door's edge runs into its channel on the column's west flange");
		SIMTEST_NEAR(E.X0 + Into, PostX + PostHalf + ChannelW, 1e-9, "the east door's edge runs into its channel on the column's east flange");
		SIMTEST_NEAR(W.X0 + Into, -PierX + ChannelW, 1e-9, "the west door's other edge in its channel on the west pier");
		SIMTEST_NEAR(E.X1 - Into, PierX - ChannelW, 1e-9, "the east door's other edge in its channel on the east pier");
		SIMTEST_CHECK(std::fabs(PostX) > 2.0, "the split is the barn's column at x -3, not the middle");
		SIMTEST_CHECK(E.X0 - W.X1 < 2.0 * PostHalf + 2.0 * ChannelW, "between them only the column and its two channels");
		// The truck bay's way out (Data/Shed/layout.json's clear box "way out", Unreal x 0 to 1050) is all in
		// the east doorway, so a truck in the bay drives out through one door.
		SIMTEST_CHECK(E.X0 < 0.0 && E.X1 > 10.5, "the truck bay's way out is all in the east doorway");
		SIMTEST_CHECK(SwitchX(0) < -PierX && SwitchX(1) > PierX, "each door's switches are on its pier, out of the doorway");
	}

	SIMTEST_SECTION("Down and up");
	{
		State S;
		SIMTEST_CHECK(S.IsOpen(), "it starts up (as bought: the shed stays open)");
		SIMTEST_NEAR(BottomY(S), OpenY, 1e-9, "up, its bottom rail hangs just under the hood");
		SIMTEST_CHECK(TruckCanPass(S), "up, a truck goes under it");
		SIMTEST_CHECK(Press(S, false) == EEvent::Started && S.Dir < 0, "a press sends it down");
		SIMTEST_CHECK(Run(S, RunSeconds * 0.5) == EEvent::None && S.Up > 0.4 && S.Up < 0.6, "half way down in half its time");
		SIMTEST_CHECK(!TruckCanPass(S), "half way down, a truck can't pass");
		SIMTEST_CHECK(Run(S, RunSeconds * 0.6) == EEvent::Shut && S.IsShut(), "shut, and it stops there");
		SIMTEST_NEAR(BottomY(S), 0.0, 1e-9, "shut, it's on the floor");
		SIMTEST_CHECK(Press(S, true) == EEvent::Started && S.Dir > 0, "shut, a press sends it up, whoever stands by it");
		SIMTEST_CHECK(Run(S, RunSeconds * 1.1) == EEvent::Opened && S.IsOpen(), "and it's up again in its time");
	}

	SIMTEST_SECTION("It never comes down on anything");
	{
		State S;
		SIMTEST_CHECK(Press(S, true) == EEvent::Refused && S.IsOpen(), "something in the doorway: a press doesn't start it down");
		Press(S, false);
		Run(S, RunSeconds * 0.4);
		const double Was = S.Up;
		SIMTEST_CHECK(Step(S, 1.0 / 60.0, true) == EEvent::Reversed && S.Dir > 0, "something comes under it on its way down: it goes straight back up");
		SIMTEST_CHECK(S.Up <= Was + 1e-9, "without coming down any further");
		SIMTEST_CHECK(Run(S, RunSeconds, true) == EEvent::Opened && S.IsOpen(), "all the way up, and it stays there");
		// Turned round on its way up, into something: refused (up is always safe).
		State T;
		Press(T, false);
		Run(T, 2.0);
		Press(T, false);
		SIMTEST_CHECK(T.Dir > 0, "pressed again on its way down, it turns round");
		SIMTEST_CHECK(Press(T, true) == EEvent::Refused && T.Dir > 0, "pressed on its way up with something under it: it keeps going up");
	}

	SIMTEST_SECTION("What's drawn and what stops a truck");
	{
		std::vector<double> Y;
		State S;
		Slats(S, Y);
		SIMTEST_CHECK(Y.size() == 1, "up, only the bottom rail shows under the hood");
		S.Up = 0.0;
		Slats(S, Y);
		SIMTEST_CHECK(int(Y.size()) == int(std::ceil(Clear / Pitch - 1e-9)), "shut, slats from the floor to the hood");
		SIMTEST_CHECK(!Y.empty() && Y.front() == 0.0 && Y.back() < Clear && Y.back() + Pitch >= Clear - 1e-9, "with no gap at the bottom or the top");
		std::vector<Circle> C;
		State Up;
		Circles(1, Up, C);
		SIMTEST_CHECK(C.empty(), "up, nothing in a truck's way");
		Circles(1, S, C);
		const Span E = DoorSpan(1);
		bool bCovered = C.size() >= 2, bOnPlane = true;
		for (size_t k = 1; k < C.size(); k++) bCovered = bCovered && C[k].X - C[k - 1].X < 2.0 * C[k].R;
		for (const Circle& c : C) bOnPlane = bOnPlane && c.Z == PlaneZ && c.X >= E.X0 - 1e-9 && c.X <= E.X1 + 1e-9;
		SIMTEST_CHECK(bCovered, "shut, the circles overlap from one side of the doorway to the other");
		SIMTEST_CHECK(bOnPlane, "along the curtain, inside its doorway");
	}
	SIMTEST_SECTION("The switch stations' UP and DOWN buttons (the person, 2026-12-03: click spots for up and down)");
	{
		State S;
		SIMTEST_CHECK(PressUp(S) == EEvent::None && S.Dir == 0, "UP on an open door does nothing");
		SIMTEST_CHECK(PressDown(S, true) == EEvent::Refused && S.Dir == 0, "DOWN with something in the doorway: it stays up");
		SIMTEST_CHECK(PressDown(S, false) == EEvent::Started && S.Dir < 0, "DOWN brings it down");
		SIMTEST_CHECK(PressDown(S, false) == EEvent::None && S.Dir < 0, "DOWN again on its way down changes nothing");
		SIMTEST_CHECK(PressUp(S) == EEvent::Turned && S.Dir > 0, "UP on its way down sends it back up");
		SIMTEST_CHECK(PressDown(S, false) == EEvent::Turned && S.Dir < 0, "DOWN on its way up brings it back down");
		Run(S, RunSeconds + 1.0);
		SIMTEST_CHECK(S.IsShut() && PressDown(S, false) == EEvent::None, "shut, DOWN does nothing");
		SIMTEST_CHECK(PressUp(S) == EEvent::Started && S.Dir > 0, "UP opens it");
		SIMTEST_CHECK(ButtonDY > 0.03 && ButtonDY < 0.15, "the buttons a hand's width apart");
	}

	SIMTEST_SECTION("The round roller (the person, 2026-12-03: \"make the roller round at the top and animate\")");
	{
		State Shut;
		Shut.Up = 0.0;
		State Half;
		Half.Up = 0.5;
		State Open;
		SIMTEST_CHECK(std::fabs(RollRadius(Shut) - RollCore) < 1e-9 && RollAngle(Shut) == 0.0, "shut, the bare barrel, not turned");
		SIMTEST_CHECK(RollRadius(Half) > RollRadius(Shut) && RollRadius(Open) > RollRadius(Half), "the coil grows as the curtain winds on");
		SIMTEST_CHECK(RollRadius(Open) <= RollMax + 1e-12, "and fits its brackets fully up");
		SIMTEST_CHECK(RollY - RollRadius(Open) > Clear, "the coil stays above the doorway's clear height");
		SIMTEST_CHECK(RollAngle(Half) > 0.0 && RollAngle(Open) > RollAngle(Half), "it turns one way going up");
		// The angle is the length over the radius it was wound at: between the bare barrel's and the full coil's turns.
		const double L = Wound(Open);
		SIMTEST_CHECK(RollAngle(Open) < L / RollCore && RollAngle(Open) > L / RollMax, "turned by the length wound over its radius");
		// A small step turns it by that much length over the radius now.
		State A;
		A.Up = 0.6;
		State B = A;
		B.Up += 0.001;
		const double dA = RollAngle(B) - RollAngle(A), dL = Wound(B) - Wound(A);
		SIMTEST_CHECK(std::fabs(dA - dL / RollRadius(A)) < 0.02 * dA, "a step turns it by the step over its radius");
	}
	return SimTest::Finish("roller_door_test");
}
