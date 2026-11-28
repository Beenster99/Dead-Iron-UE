// Dead Iron's controller: the shaping numbers, the layout, and the F1 topic that shows it.
#include "simtest.h"
#include "Pad/PadLayout.h"

#include <fstream>
#include <sstream>
#include <string>

using namespace DeadIronPad;

static std::string ReadFile(const char* Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

static std::string Control(const FBinding& B)
{
	return std::string("**") + (B.bWithLB ? "LB + " : "") + ButtonName(B.Button) + "**";
}

int main()
{
	SIMTEST_SECTION("Sticks and triggers, as Dead Iron's CONFIG.gamepad");
	SIMTEST_NEAR(Shape(0.1f), 0.0, 1e-6, "inside the dead zone is nothing");
	SIMTEST_NEAR(Shape(0.15f), 0.0, 1e-6, "the dead zone's edge is still nothing");
	SIMTEST_NEAR(Shape(1.f), 1.0, 1e-6, "right over is all");
	SIMTEST_NEAR(Shape(-1.f), -1.0, 1e-6, "and the other way");
	SIMTEST_NEAR(Shape(0.575f), 0.5, 1e-5, "halfway past the dead zone is a half");
	SIMTEST_NEAR(Steer(1.f), 1.0, 1e-6, "full lock at full push");
	SIMTEST_NEAR(Steer(0.575f), 0.30779, 1e-4, "half push is 0.5^1.7 of the lock: fine near the middle");
	SIMTEST_CHECK(Steer(-0.575f) < 0.f, "steering left stays left");
	SIMTEST_NEAR(Trigger(0.05f), 0.0, 1e-6, "a trigger barely touched is let go");
	SIMTEST_NEAR(Trigger(0.4f), 0.4, 1e-6, "past it, the trigger is the pedal as pulled");
	SIMTEST_CHECK(!Runs(0.f, 0.85f), "pushed most of the way walks");
	SIMTEST_CHECK(Runs(0.f, 1.f), "pushed right over runs");
	SIMTEST_CHECK(Runs(0.7f, 0.7f), "right over on a diagonal runs too");
	SIMTEST_NEAR(LookRateDegrees(), 126.05, 0.05, "the right stick turns 2.2 rad/s at full push");

	SIMTEST_SECTION("The layout");
	const std::vector<FBinding>& L = Layout();
	int Clashing = 0;
	for (size_t I = 0; I < L.size(); ++I)
		for (size_t J = I + 1; J < L.size(); ++J)
			if (Clashes(L[I], L[J]))
			{
				std::printf("    %s and %s share %s%s\n", L[I].Id, L[J].Id, L[I].bWithLB ? "LB + " : "", ButtonName(L[I].Button));
				++Clashing;
			}
	SIMTEST_CHECK(Clashing == 0, "no two actions share a button in the same place");
	auto Find = [&](const char* Id, EPlace Where) -> const FBinding* {
		for (const FBinding& B : L)
			if (std::string(B.Id) == Id && (B.Where & Where)) return &B;
		return nullptr;
	};
	// Spot checks against App.ts PAD_SEAT, driveFromSeat and promptBar.ts.
	const FBinding* Starter = Find("Starter", Seat);
	SIMTEST_CHECK(Starter && Starter->Button == EButton::A && Starter->bWithLB && Starter->bHold, "the starter is LB + A, held");
	const FBinding* Gear = Find("GearDown", Seat);
	SIMTEST_CHECK(Gear && Gear->Button == EButton::LB && !Gear->bWithLB, "gear down is LB tapped");
	const FBinding* Crouch = Find("Crouch", Foot);
	SIMTEST_CHECK(Crouch && Crouch->Button == EButton::RS, "crouch is the right stick's click");
	const FBinding* Jump = Find("Jump", Foot);
	SIMTEST_CHECK(Jump && Jump->Button == EButton::X, "jump is X");
	const FBinding* Leave = Find("Leave", Seat);
	SIMTEST_CHECK(Leave && Leave->Button == EButton::Y, "Y gets out");
	const FBinding* HelpSeat = Find("Help", Seat);
	const FBinding* HelpFoot = Find("Help", Foot);
	SIMTEST_CHECK(HelpSeat && HelpSeat->Button == EButton::Menu && HelpFoot && HelpFoot->Button == EButton::Up, "help is Menu in the seat, D-pad up on foot");

	SIMTEST_SECTION("The F1 topic shows every button the game has");
	const std::string Topic = ReadFile("Data/Help/Topics/controller.md");
	SIMTEST_CHECK(!Topic.empty(), "Data/Help/Topics/controller.md is there");
	for (const FBinding& B : L)
	{
		if (!B.bPorted) continue;
		const std::string Row = std::string("| ") + Control(B) + " | " + B.What + " |";
		const bool bIn = Topic.find(Row) != std::string::npos;
		if (!bIn) std::printf("    missing row: %s\n", Row.c_str());
		SIMTEST_CHECK(bIn, B.Id);
	}
	return SimTest::Finish("pad_test");
}
