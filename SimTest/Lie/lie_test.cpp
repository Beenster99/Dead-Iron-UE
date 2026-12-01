// Lying on your back and the mechanic's creeper (Source/DeadIron/Sim/Lie, Docs/Lie.md).
//
//   1. The keys: Lie lies down (on a creeper when one is near), again / Jump / Crouch get up, never under a truck.
//   2. The look lying: straight up is his face's own way.
//   3. The avatar on the real skeleton laid on the floor: on his back, his head where he stands and his feet
//      back along the floor, nothing through the floor or floating, every bone its own length; shuffling
//      along, his heels push in turn and stay on the floor; a tool held over his face is reached.
//   4. Laid on a creeper: his back on its pad, his heels down on the floor past its foot end.
//   5. The creeper's model (Data/Shed/measured.json, made by Tools/upgrades/make_upgrade_models.py) is the size
//      Sim/Lie says, its head end told by its bounds; it is an upgrade on sale, laid out in the shed (hidden
//      until bought) and shed equipment carried as everything else.
//   6. The key (Game/DIKeys.cpp: L, the pad's LB + right stick click) and the F1 topic.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "simtest.h"
#include "Avatar/AvatarBody.h"
#include "Avatar/AvatarPose.h"
#include "Lie/Lie.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronAvatar;
using namespace DeadIronLie;

namespace
{
char Buf[512];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}

std::string ReadFile(const char* Path)
{
	std::ifstream F(Path);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

double Stretch(const FBody& B, const FPose& P, bool& bFinite)
{
	double Worst = 0.0;
	bFinite = true;
	for (int i = 0; i < B.Num(); ++i)
	{
		const V3& X = P.Pos[i];
		if (!std::isfinite(X.x) || !std::isfinite(X.y) || !std::isfinite(X.z)) bFinite = false;
		const int Pa = B.Parent[i];
		if (Pa < 0 || B.Parent[Pa] < 0) continue;
		Worst = std::max(Worst, std::fabs((B.Rest[i] - B.Rest[Pa]).Length() - (P.Pos[i] - P.Pos[Pa]).Length()));
	}
	return Worst;
}

FPose Lay(FPoser& Poser, bool bCreeper, double Pitch, const V3& Vel, int Frames, FAvatarIn* InOut = nullptr)
{
	FAvatarIn In;
	if (InOut) In = *InOut;
	In.bLying = true;
	In.LieBack = BackHeight(bCreeper);
	In.EyeHeight = EyeHeight(bCreeper, Pitch);
	In.LookPitch = Pitch;
	In.Velocity = Vel;
	FPose P;
	for (int i = 0; i < Frames; ++i) Poser.Step(In, P);
	return P;
}
} // namespace

int main()
{
	SIMTEST_SECTION("The keys (Dead Iron's)");
	SIMTEST_CHECK(OnKeys(false, true, false, false, true, false) == EAct::LieDown, "Lie lies you down on the floor");
	SIMTEST_CHECK(OnKeys(false, true, false, false, true, true) == EAct::LieOnCreeper, "onto a creeper looked at or stood over");
	SIMTEST_CHECK(OnKeys(false, false, true, false, true, true) == EAct::None, "Jump standing is only a jump");
	SIMTEST_CHECK(OnKeys(false, false, false, true, true, false) == EAct::None, "Crouch standing is only a crouch");
	SIMTEST_CHECK(OnKeys(true, true, false, false, true, false) == EAct::GetUp, "Lie again gets you up");
	SIMTEST_CHECK(OnKeys(true, false, true, false, true, false) == EAct::GetUp, "Jump gets you up");
	SIMTEST_CHECK(OnKeys(true, false, false, true, true, false) == EAct::GetUpCrouched, "Crouch gets you up to a crouch");
	SIMTEST_CHECK(OnKeys(true, true, false, false, false, false) == EAct::NoRoom, "not under a truck");
	SIMTEST_CHECK(OnKeys(true, false, false, false, false, false) == EAct::None, "nothing pressed, nothing done");
	SIMTEST_CHECK(Pace(true) > 2.5 * Pace(false), "a creeper rolls well over twice as quick as shuffling on your back");
	SIMTEST_CHECK(Pace(false) < 100.0 && Pace(true) < 450.0, "both slower than walking");
	SIMTEST_CHECK(EyeHeight(false) < 30.0 && EyeHeight(true) > EyeHeight(false), "the eyes down by the floor, a pad's height up on a creeper");
	SIMTEST_CHECK(std::string(Prompt(false, false)).find("no room") != std::string::npos, "under her the prompt says there's no room");
	SIMTEST_CHECK(std::string(Prompt(true, true)).find("{Lie}") != std::string::npos, "the prompt names the Lie key as a token");
	SIMTEST_CHECK(ClickLiesOn(FCreeper::Deck) && ClickLiesOn(FCreeper::HeadPad), "a left click on its pad or head rest lies you on it");
	SIMTEST_CHECK(!ClickLiesOn(5.0) && !ClickLiesOn(1.0), "a left click on its frame or castors picks it up");

	SIMTEST_SECTION("The look lying");
	SIMTEST_NEAR(StandingPitch(90.0), 0.0, 1e-9, "looking straight up is his face's own way");
	SIMTEST_NEAR(StandingPitch(60.0), 30.0, 1e-9, "a third of the way down towards his head is his chin up");
	SIMTEST_NEAR(StandingPitch(0.0), 40.0, 1e-9, "along the floor past his forehead: his head back as far as it goes on the floor");

	SIMTEST_SECTION("The avatar on his back on the floor (Data/Avatar/avatar.json)");
	FBody Body;
	std::string Err;
	if (!SIMTEST_CHECK(ReadAvatarFile("Data/Avatar/avatar.json", Body, &Err), Say("the skeleton reads (%s)", Err.c_str()))) return SimTest::Finish("lie_test");
	FPoser Poser(Body);
	SIMTEST_CHECK(Poser.Ok(), "the poser takes it");
	const int Pelvis = Body.Find("pelvis"), Spine3 = Body.Find("spine_03"), Head = Body.Find("head");
	const int Foot[2] = {Body.Find("foot_l"), Body.Find("foot_r")}, Hand[2] = {Body.Find("hand_l"), Body.Find("hand_r")};
	const int Calf[2] = {Body.Find("calf_l"), Body.Find("calf_r")};
	{
		const FPose P = Lay(Poser, false, 60.0, V3(), 30);
		bool bFinite = true;
		const double S = Stretch(Body, P, bFinite);
		SIMTEST_CHECK(bFinite, "every number is a number");
		SIMTEST_CHECK(S < 0.5, Say("every bone keeps its length (worst %.2f cm)", S));
		SIMTEST_NEAR(P.Eye.x, 0.0, 6.0, Say("his eye over where he stands (%.1f cm forward)", P.Eye.x));
		for (bool bC : {false, true})
			for (double Pitch : {90.0, 80.0, 70.0, 60.0, 30.0, 0.0, -20.0})
			{
				FPoser Q(Body);
				const FPose E = Lay(Q, bC, Pitch, V3(), 20);
				SIMTEST_NEAR(E.Eye.z, EyeHeight(bC, Pitch), 1.5, Say("%s, looking %.0f degrees up: his eye at the camera's height (%.1f cm, the camera %.1f)",
					bC ? "on a creeper" : "on the floor", Pitch, E.Eye.z, EyeHeight(bC, Pitch)));
			}
		std::printf("    joints over the floor: pelvis %.1f, spine_03 %.1f, head %.1f, feet %.1f / %.1f cm\n", P.Pos[Pelvis].z, P.Pos[Spine3].z, P.Pos[Head].z, P.Pos[Foot[0]].z, P.Pos[Foot[1]].z);
		for (int B : {Pelvis, Spine3, Head})
			SIMTEST_CHECK(P.Pos[B].z > 5.0 && P.Pos[B].z < 20.0, Say("%s lies on the floor, a body's half thickness up (%.1f cm)", Body.Name[B].c_str(), P.Pos[B].z));
		SIMTEST_CHECK(P.Pos[Head].x > P.Pos[Pelvis].x + 40.0, Say("his head the way he faces, his hips behind (head %.0f, hips %.0f cm)", P.Pos[Head].x, P.Pos[Pelvis].x));
		for (int s = 0; s < 2; ++s)
		{
			SIMTEST_CHECK(P.Pos[Foot[s]].x < -120.0, Say("%s back along the floor behind him (%.0f cm)", Body.Name[Foot[s]].c_str(), P.Pos[Foot[s]].x));
			SIMTEST_CHECK(P.Pos[Foot[s]].z > 3.0 && P.Pos[Foot[s]].z < 14.0, Say("%s's heel on the floor (ankle %.1f cm up)", Body.Name[Foot[s]].c_str(), P.Pos[Foot[s]].z));
			SIMTEST_CHECK(P.Pos[Hand[s]].z > 1.0 && P.Pos[Hand[s]].z < 25.0, Say("%s down by his side (%.1f cm up)", Body.Name[Hand[s]].c_str(), P.Pos[Hand[s]].z));
		}
		double Lowest = 1e9;
		for (int i = 0; i < Body.Num(); ++i) Lowest = std::min(Lowest, P.Pos[i].z);
		SIMTEST_CHECK(Lowest > -1.0, Say("no joint through the floor (lowest %.1f cm)", Lowest));
		SIMTEST_CHECK(P.FootMiss[0] < 2.0 && P.FootMiss[1] < 2.0, Say("his heels where they are put (%.1f, %.1f cm)", P.FootMiss[0], P.FootMiss[1]));
		// Looking up and along: his face turns with it.
		const FPose Up = Lay(Poser, false, 88.0, V3(), 20), Along = Lay(Poser, false, 10.0, V3(), 20);
		const V3 FaceUp = Rotate(Up.W[Head], V3(1, 0, 0)), FaceAlong = Rotate(Along.W[Head], V3(1, 0, 0));
		SIMTEST_CHECK(FaceUp.z > 0.8, Say("looking straight up, his face is up (%.2f)", FaceUp.z));
		SIMTEST_CHECK(FaceAlong.x > FaceUp.x + 0.4, Say("looking along the floor past his head tips it back (%.2f to %.2f)", FaceUp.x, FaceAlong.x));
		for (const FPose* Q : {&Up, &Along})
		{
			SIMTEST_CHECK(Q->Pos[Head].z > 8.0, Say("the back of his head on the floor, not through it (head joint %.1f cm)", Q->Pos[Head].z));
		}
	}
	SIMTEST_SECTION("Shuffling along on his back");
	{
		FPoser Mover(Body);
		FAvatarIn In;
		double MinX[2] = {1e9, 1e9}, MaxX[2] = {-1e9, -1e9}, HighHeel = 0.0;
		bool bOk = true;
		for (int i = 0; i < 240; ++i)
		{
			const FPose P = Lay(Mover, false, 60.0, V3(FloorPace, 0.0, 0.0), 1, &In);
			bool bFinite = true;
			if (Stretch(Body, P, bFinite) > 0.5 || !bFinite) bOk = false;
			if (i < 60) continue;
			for (int s = 0; s < 2; ++s)
			{
				MinX[s] = std::min(MinX[s], P.Pos[Foot[s]].x);
				MaxX[s] = std::max(MaxX[s], P.Pos[Foot[s]].x);
				HighHeel = std::max(HighHeel, P.Pos[Foot[s]].z);
			}
		}
		SIMTEST_CHECK(bOk, "every bone keeps its length all the way");
		SIMTEST_CHECK(MaxX[0] - MinX[0] > 6.0 && MaxX[1] - MinX[1] > 6.0, Say("each heel pushes (%.1f, %.1f cm)", MaxX[0] - MinX[0], MaxX[1] - MinX[1]));
		SIMTEST_CHECK(HighHeel < 14.0, Say("and stays on the floor (highest ankle %.1f cm)", HighHeel));
	}
	SIMTEST_SECTION("A tool over his face, lying");
	{
		FPoser Holder(Body);
		FAvatarIn In;
		In.Hand[1].bOn = true;
		In.Hand[1].At = V3(-10.0, 12.0, 60.0);   // up over his chest, held up at her underside
		In.Hand[1].Fingers = V3(0.0, 0.0, 1.0);
		In.Hand[1].Palm = V3(0.0, -1.0, 0.0);
		const FPose P = Lay(Holder, false, 80.0, V3(), 60, &In);
		SIMTEST_CHECK(P.HandMiss[1] < 1.5, Say("his right hand gets to the grip (%.2f cm off)", P.HandMiss[1]));
		bool bFinite = true;
		SIMTEST_CHECK(Stretch(Body, P, bFinite) < 0.5 && bFinite, "nothing stretched reaching up");
	}

	SIMTEST_SECTION("On a creeper");
	{
		FPoser OnIt(Body);
		const FPose P = Lay(OnIt, true, 70.0, V3(), 30);
		bool bFinite = true;
		SIMTEST_CHECK(Stretch(Body, P, bFinite) < 0.5 && bFinite, "every bone keeps its length");
		std::printf("    joints over the floor: pelvis %.1f, spine_03 %.1f, head %.1f, feet %.1f / %.1f cm\n", P.Pos[Pelvis].z, P.Pos[Spine3].z, P.Pos[Head].z, P.Pos[Foot[0]].z, P.Pos[Foot[1]].z);
		for (int B : {Pelvis, Spine3, Head})
			SIMTEST_CHECK(P.Pos[B].z > FCreeper::Deck + 5.0 && P.Pos[B].z < FCreeper::Deck + 20.0, Say("%s on its pad (%.1f cm up, the pad %.1f)", Body.Name[B].c_str(), P.Pos[B].z, FCreeper::Deck));
		// The creeper reaches from HeadAhead in front of his eye to its foot end behind.
		const double FootEnd = FCreeper::HeadAhead - FCreeper::Length;
		SIMTEST_CHECK(P.Pos[Head].x < FCreeper::HeadAhead - 5.0, Say("his head on it, short of its head end (%.0f cm, the end %.0f)", P.Pos[Head].x, FCreeper::HeadAhead));
		SIMTEST_CHECK(P.Pos[Pelvis].x > FootEnd, Say("his hips on it (%.0f cm, its foot end %.0f)", P.Pos[Pelvis].x, FootEnd));
		for (int s = 0; s < 2; ++s)
		{
			SIMTEST_CHECK(P.Pos[Foot[s]].x < FootEnd, Say("%s past its foot end (%.0f cm)", Body.Name[Foot[s]].c_str(), P.Pos[Foot[s]].x));
			SIMTEST_CHECK(P.Pos[Foot[s]].z < 12.0, Say("%s's heel down on the floor to push with (ankle %.1f cm)", Body.Name[Foot[s]].c_str(), P.Pos[Foot[s]].z));
			SIMTEST_CHECK(P.Pos[Calf[s]].z > P.Pos[Foot[s]].z, Say("%s's knee above his heel", Body.Name[Calf[s]].c_str()));
		}
	}

	SIMTEST_SECTION("The creeper itself");
	{
		using DeadIronSim::Json;
		Json M;
		SIMTEST_CHECK(Json::ParseFile("Data/Shed/measured.json", M), "Data/Shed/measured.json reads");
		const Json* Props = M.Get("props");
		const Json* C = Props ? Props->Get("creeper") : nullptr;
		if (SIMTEST_CHECK(C, "the creeper is measured (make_layout.py --measure creeper)"))
		{
			// Its own frame: metres, y up, front (+z) its head end.
			const Json* Lo = C->Get("min");
			const Json* Hi = C->Get("max");
			const double Len = (Hi->At(2) - Lo->At(2)) * 100.0, Wid = (Hi->At(0) - Lo->At(0)) * 100.0, Top = Hi->At(1) * 100.0;
			const double Mid = (Hi->At(2) + Lo->At(2)) * 50.0;
			SIMTEST_NEAR(Len, FCreeper::Length, 1.0, Say("its length is Sim/Lie's (%.1f cm)", Len));
			SIMTEST_NEAR(Wid, FCreeper::Width, 1.0, Say("and its width (%.1f cm)", Wid));
			SIMTEST_NEAR(Top, FCreeper::HeadPad, 0.6, Say("its head rest's top (%.1f cm)", Top));
			SIMTEST_NEAR(Mid, FCreeper::HeadBias, 0.6, Say("its middle is towards its head end, which tells the game which end that is (%.1f cm)", Mid));
			SIMTEST_CHECK(Lo->At(1) > -0.001, "its wheels on the floor, not through it");
		}
		Json U;
		SIMTEST_CHECK(Json::ParseFile("Data/Upgrades/upgrades.json", U), "upgrades.json reads");
		bool bSold = false;
		if (const Json* L = U.Get("upgrades"))
			for (const Json& E : L->A)
				if (E.Str("id") == "creeper") bSold = E.Bool("built") && E.Num("price") > 0;
		SIMTEST_CHECK(bSold, "the creepers are an upgrade on sale (the shed starts empty)");
		const std::string Layout = ReadFile("Data/Upgrades/layout_upgrades.json");
		size_t N = 0;
		for (size_t At = Layout.find("\"upgrade\": \"creeper\""); At != std::string::npos; At = Layout.find("\"upgrade\": \"creeper\"", At + 1)) ++N;
		SIMTEST_CHECK(N == 2, Say("two of them laid out in the shed, hidden until bought (%zu)", N));
		Json G;
		SIMTEST_CHECK(Json::ParseFile("Data/Gear/gear.json", G), "gear.json reads");
		const Json* K = G.Get("kinds") ? G.Get("kinds")->Get("creeper") : nullptr;
		SIMTEST_CHECK(K && K->Str("move") == "carry", "shed equipment, carried with the one-click rule");
	}

	SIMTEST_SECTION("The key and the help");
	{
		const std::string Keys = ReadFile("Source/DeadIron/Game/DIKeys.cpp");
		SIMTEST_CHECK(Keys.find("{TEXT(\"Lie\")") != std::string::npos && Keys.find("{EKeys::Z, EKeys::L}, {LB_(Gamepad_RightThumbstick)") != std::string::npos,
					  "Lie is on Z (the person's choice, 1 Dec 2026), L too, and the pad's LB + right stick click, rebindable in Settings");
		// (Z was the spray gun's previous colour: that went to the comma, so Z on foot does one thing.)
		size_t Z = 0;
		for (size_t At = Keys.find("EKeys::Z"); At != std::string::npos; At = Keys.find("EKeys::Z", At + 1))
			if (Keys.compare(At, 9, "EKeys::Ze") != 0) ++Z;   // (not EKeys::Zero, the hot bar's 10)
		SIMTEST_CHECK(Z == 1, Say("Z is on nothing else (%zu bindings)", Z));
		const std::string Topic = ReadFile("Data/Help/Topics/lying-down.md");
		SIMTEST_CHECK(Topic.find("creeper") != std::string::npos && Topic.find("keys: Z, L,") != std::string::npos, "the F1 topic covers lying down and the creeper, and its key");
	}
	return SimTest::Finish("lie_test");
}
