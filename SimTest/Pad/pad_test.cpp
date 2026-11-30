// Dead Iron's controller: the shaping numbers, the layout, and the F1 topic that shows it.
#include "simtest.h"
#include "Pad/PadLayout.h"

#include <fstream>
#include <map>
#include <regex>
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
	const FBinding* MapSeat = Find("Map", Seat);
	const FBinding* MapFoot = Find("Map", Foot);
	SIMTEST_CHECK(MapFoot && MapFoot->Button == EButton::Down && !MapFoot->bWithLB, "the map is D-pad down on foot");
	SIMTEST_CHECK(MapSeat && MapSeat->Button == EButton::View && MapSeat->bWithLB, "the map is LB + View in the seat, off the D-pad");
	const FBinding* Further = Find("CamFurther", Seat);
	SIMTEST_CHECK(Further && Further->Button == EButton::Down && !Further->bWithLB, "D-pad down in the seat moves the camera further off");

	SIMTEST_SECTION("The game's default pad bindings (Game/DIKeys.cpp) are Dead Iron's");
	{
		const std::string Keys = ReadFile("Source/DeadIron/Game/DIKeys.cpp");
		SIMTEST_CHECK(!Keys.empty(), "Source/DeadIron/Game/DIKeys.cpp is there");
		const std::map<std::string, EButton> Names = {
			{"Gamepad_FaceButton_Bottom", EButton::A}, {"Gamepad_FaceButton_Right", EButton::B}, {"Gamepad_FaceButton_Left", EButton::X},
			{"Gamepad_FaceButton_Top", EButton::Y}, {"Gamepad_LeftShoulder", EButton::LB}, {"Gamepad_RightShoulder", EButton::RB},
			{"Gamepad_LeftTrigger", EButton::LT}, {"Gamepad_RightTrigger", EButton::RT}, {"Gamepad_Special_Left", EButton::View},
			{"Gamepad_Special_Right", EButton::Menu}, {"Gamepad_LeftThumbstick", EButton::LS}, {"Gamepad_RightThumbstick", EButton::RS},
			{"Gamepad_DPad_Up", EButton::Up}, {"Gamepad_DPad_Down", EButton::Down}, {"Gamepad_DPad_Left", EButton::Left},
			{"Gamepad_DPad_Right", EButton::Right}};
		// {TEXT("Id"), ..., {keys}, {pad on foot (or its only place), pad driving}},
		const std::regex Row("\\{TEXT\\(\"(\\w+)\"\\)[^\\n]*\\{(PAD_\\((\\w+)\\)|LB_\\((\\w+)\\)|NO_), (PAD_\\((\\w+)\\)|LB_\\((\\w+)\\)|NO_)\\}\\},");
		struct FPad { EButton B = EButton::None; bool bLB = false; };
		std::map<std::string, FPad[2]> Game;
		for (std::sregex_iterator It(Keys.begin(), Keys.end(), Row), End; It != End; ++It)
		{
			const std::smatch& M = *It;
			FPad* P = Game[M[1].str()];
			for (int S = 0; S < 2; ++S)
			{
				const std::string Plain = M[3 + S * 3].str(), Lb = M[4 + S * 3].str();
				const std::string Name = !Plain.empty() ? Plain : Lb;
				P[S].bLB = !Lb.empty();
				P[S].B = Names.count(Name) ? Names.at(Name) : EButton::None;
			}
		}
		SIMTEST_CHECK(Game.size() > 40, "read the game's action list");
		for (const FBinding& B : L)
		{
			if (!B.bPorted || !Game.count(B.Id)) continue;
			// A both-places action keeps the driving button in its second pad slot.
			const bool bTwo = Game[B.Id][1].B != EButton::None;
			const FPad& Have = Game[B.Id][bTwo && B.Where == Seat ? 1 : 0];
			const bool bSame = Have.B == B.Button && Have.bLB == B.bWithLB;
			if (!bSame) std::printf("    %s: the game has %s%s, Dead Iron %s%s\n", B.Id, Have.bLB ? "LB + " : "", ButtonName(Have.B), B.bWithLB ? "LB + " : "", ButtonName(B.Button));
			SIMTEST_CHECK(bSame, B.Id);
		}
	}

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
