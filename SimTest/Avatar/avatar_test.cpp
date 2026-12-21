// The player avatar's pose (Source/DeadIron/Sim/Avatar, Docs/Avatar.md), on the real skeleton
// (Data/Avatar/avatar.json, made by Tools/avatar/blender_avatar.py) and every kind's real seat and cab.
//
//   1. The skeleton has the mannequin's bones the pose needs, and a man's height.
//   2. Every pose keeps every bone its own length (nothing stretches or folds through itself).
//   3. Standing: his feet flat on the ground, his eye at the camera's height.
//   4. Walking and running: planted feet don't slide on the ground, lifted ones clear it, the step rate
//      and lift follow the speed, the arms swing against the legs.
//   5. Crouching: the knees bend until his eye is low; the feet stay down.
//   6. Looking down and up: the head turns, the eye stays over his shoulders.
//   7. Hands to targets all round him: the palm gets there within a centimetre while it is in reach, the
//      elbow stays down and out, the wrist bends no more than 75 degrees.
//   8. In every kind's seat: both hands on the wheel through a full turn each way (or on a tracked
//      vehicle's levers), each lever and switch reached when it changes, both feet on the pedals, and
//      his heels on her floor (a ray down from each finds her cab floor near them).
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Avatar/AvatarBody.h"
#include "Avatar/AvatarPose.h"
#include "Avatar/CabHands.h"
#include "Vehicle/Cab.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"

using namespace DeadIronAvatar;

namespace
{
constexpr double Dt = 1.0 / 60.0;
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

bool Finite(const V3& V) { return std::isfinite(V.x) && std::isfinite(V.y) && std::isfinite(V.z); }

// The worst change of any bone's length from rest (cm) and whether every number is finite.
double Stretch(const FBody& B, const FPose& P, bool& bFinite)
{
	double Worst = 0.0;
	bFinite = true;
	for (int i = 0; i < B.Num(); ++i)
	{
		if (!Finite(P.Pos[i])) bFinite = false;
		const int Pa = B.Parent[i];
		if (Pa < 0 || B.Parent[Pa] < 0) continue;   // (the pelvis moves freely over the root)
		const double Rest = (B.Rest[i] - B.Rest[Pa]).Length();
		const double Now = (P.Pos[i] - P.Pos[Pa]).Length();
		Worst = std::max(Worst, std::fabs(Rest - Now));
	}
	return Worst;
}

// Her cab, as cab_test loads it (Data/Vehicles/<kind>/vehicle.json parts placed at their pivots, the
// glTF frame turned into her design frame).
struct FTri
{
	DeadIronSim::V3 A, B, C;
};
// A kind's model: Data/Vehicles/<kind>/vehicle.json (a "<kind>@<look>" seat key reads its kind's model).
bool LoadKind(const std::string& Key, std::vector<FTri>& Out)
{
	using DeadIronSim::Json;
	const size_t At = Key.find('@');
	const std::string Kind = Key.substr(0, At);
	const std::string Dir = "Data/Vehicles/" + Kind + "/";
	Json V;
	if (!Json::ParseFile(Dir + "vehicle.json", V)) return false;
	const Json* Parts = V.Get("parts");
	if (!Parts || !Parts->IsArray()) return false;
	for (const Json& P : Parts->A)
	{
		if (P.Bool("leftOff") || P.Bool("addon")) continue;
		const Json* Pv = P.Get("pivot");
		const DeadIronSim::V3 Pivot = Pv && Pv->Size() >= 3 ? DeadIronSim::V3(Pv->At(0), Pv->At(1), Pv->At(2)) : DeadIronSim::V3();
		std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
		const std::string Own = Dir + P.Str("file");
		const bool bOwn = std::ifstream(Own).good();
		if (!DeadIronWorkshop::ReadGlb(bOwn ? Own : "Data/Vehicles/" + Kind + "/" + P.Str("file"), Prims)) return false;
		auto Design = [&](const DeadIronSim::V3& G) { return DeadIronSim::V3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z)); };
		for (const auto& Prim : Prims)
		{
			auto At = [&](size_t i) { return Design(Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]]); };
			const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
			for (size_t i = 0; i + 2 < N; i += 3) Out.push_back({At(i), At(i + 1), At(i + 2)});
		}
	}
	return !Out.empty();
}

double RayHit(const DeadIronSim::V3& O, const DeadIronSim::V3& D, const FTri& T)
{
	const DeadIronSim::V3 e1 = T.B - T.A, e2 = T.C - T.A, p = D.Cross(e2);
	const double det = e1.Dot(p);
	if (std::fabs(det) < 1e-12) return -1;
	const double inv = 1.0 / det;
	const DeadIronSim::V3 s = O - T.A;
	const double u = s.Dot(p) * inv;
	if (u < 0 || u > 1) return -1;
	const DeadIronSim::V3 q = s.Cross(e1);
	const double v = D.Dot(q) * inv;
	if (v < 0 || u + v > 1) return -1;
	const double t = e2.Dot(q) * inv;
	return t > 1e-6 ? t : -1;
}

double FirstHit(const std::vector<FTri>& Tris, const DeadIronSim::V3& O, const DeadIronSim::V3& D)
{
	double Best = 1e9;
	for (const FTri& T : Tris)
	{
		const double t = RayHit(O, D, T);
		if (t > 0 && t < Best) Best = t;
	}
	return Best;
}
} // namespace

int main()
{
	FBody Body;
	std::string Err;
	SIMTEST_SECTION("The skeleton (Data/Avatar/avatar.json)");
	if (!SIMTEST_CHECK(ReadAvatarFile("Data/Avatar/avatar.json", Body, &Err), Say("reads, with every bone the pose needs (%s)", Err.c_str())))
		return SimTest::Finish("avatar_test");
	SIMTEST_CHECK(Body.Eye.z > 150.0 && Body.Eye.z < 175.0, Say("his eye is a man's height up (%.1f cm)", Body.Eye.z));
	FPoser Poser(Body);
	SIMTEST_CHECK(Poser.Ok(), "the poser takes it");
	SIMTEST_CHECK(Poser.UpperArm > 25 && Poser.ForeArm > 22 && Poser.Thigh > 38 && Poser.Shin > 36,
				  Say("limbs a man's length (arm %.1f + %.1f, leg %.1f + %.1f)", Poser.UpperArm, Poser.ForeArm, Poser.Thigh, Poser.Shin));
	const int FootL = Body.Find("foot_l"), FootR = Body.Find("foot_r");
	const int HandL = Body.Find("hand_l"), HandR = Body.Find("hand_r");
	const int Upper[2] = {Body.Find("upperarm_l"), Body.Find("upperarm_r")};
	const int Lower[2] = {Body.Find("lowerarm_l"), Body.Find("lowerarm_r")};
	const int Calf[2] = {Body.Find("calf_l"), Body.Find("calf_r")};
	const int Neck = Body.Find("neck_01");
	const double Ankle = Body.Rest[FootR].z;
	FPose P;
	bool bFin = true;
	double WorstStretch = 0.0;
	auto Track = [&](const FPose& Q) {
		bool b = true;
		WorstStretch = std::max(WorstStretch, Stretch(Body, Q, b));
		bFin = bFin && b;
	};

	SIMTEST_SECTION("Standing");
	{
		FPoser S(Body);
		FAvatarIn In;
		for (int i = 0; i < 60; ++i)
		{
			S.Step(In, P);
			Track(P);
		}
		SIMTEST_NEAR(P.Eye.z, In.EyeHeight, 1.0, "his eye at the camera's height (165 cm)");
		SIMTEST_NEAR(P.Pos[FootL].z, Ankle, 0.5, "left ankle its height over the ground");
		SIMTEST_NEAR(P.Pos[FootR].z, Ankle, 0.5, "right ankle its height over the ground");
		SIMTEST_CHECK(P.Pos[HandL].z < P.Pos[Upper[0]].z - 40 && P.Pos[HandR].z < P.Pos[Upper[1]].z - 40, "arms hang at his sides");
		SIMTEST_CHECK(std::fabs(P.Pos[HandR].y) < 35 && std::fabs(P.Pos[HandL].y) < 35,
					  Say("hands by his thighs, not out in the A pose (%.1f, %.1f cm out)", P.Pos[HandL].y, P.Pos[HandR].y));
	}

	SIMTEST_SECTION("Walking and running");
	for (const double Speed : {150.0, 450.0, 700.0})
	{
		FPoser S(Body);
		FAvatarIn In;
		In.Velocity = V3(Speed, 0, 0);
		double Travel = 0.0, Slip = 0.0, Lowest = 1e9, Highest = -1e9, Bob = 0.0;
		double Planted[2] = {0, 0};
		bool bWasDown[2] = {false, false};
		int Swaps = 0;
		double LastArm = 0.0;
		double ArmAgainst = 0.0;
		for (int i = 0; i < 360; ++i)
		{
			S.Step(In, P);
			Track(P);
			Travel += Speed * Dt;
			if (i < 60) continue;   // (the pace settles)
			for (int s = 0; s < 2; ++s)
			{
				const int F = s ? FootR : FootL;
				const double World = P.Pos[F].x + Travel;
				const bool bDown = P.Pos[F].z < Ankle + 0.3;
				if (bDown && bWasDown[s]) Slip = std::max(Slip, std::fabs(World - Planted[s]));
				if (bDown && !bWasDown[s]) Planted[s] = World;
				bWasDown[s] = bDown;
				Lowest = std::min(Lowest, P.Pos[F].z);
				Highest = std::max(Highest, P.Pos[F].z - Ankle);
			}
			Bob = std::max(Bob, std::fabs(P.Eye.z - In.EyeHeight));
			const double Arm = P.Pos[HandR].x - P.Pos[Upper[1]].x;
			const double Leg = P.Pos[FootR].x - P.Pos[Body.Find("thigh_r")].x;
			ArmAgainst += Arm * Leg;
			if ((Arm > 0) != (LastArm > 0)) ++Swaps;
			LastArm = Arm;
		}
		const double Seconds = 5.0;
		SIMTEST_CHECK(Slip < 2.0, Say("%.0f cm/s: a planted foot slides no more than 2 cm (%.2f)", Speed, Slip));
		SIMTEST_CHECK(Lowest > Ankle - 0.5, Say("%.0f cm/s: no foot goes into the ground (lowest ankle %.1f)", Speed, Lowest));
		SIMTEST_CHECK(Highest > 6.0 && Highest < 32.0, Say("%.0f cm/s: a stepping foot lifts 6..32 cm (%.1f)", Speed, Highest));
		SIMTEST_CHECK(Bob < 9.5, Say("%.0f cm/s: his eye bobs less than 9.5 cm (%.1f)", Speed, Bob));
		SIMTEST_CHECK(ArmAgainst < 0.0, Say("%.0f cm/s: the right arm swings against the right leg", Speed));
		const double Steps = Swaps / Seconds;
		SIMTEST_CHECK(Steps > 1.2 && Steps < 6.5, Say("%.0f cm/s: %.1f arm swings a second", Speed, Steps));
	}

	SIMTEST_SECTION("Crouching and in the air");
	{
		FPoser S(Body);
		FAvatarIn In;
		In.EyeHeight = 100.0;
		for (int i = 0; i < 90; ++i)
		{
			S.Step(In, P);
			Track(P);
		}
		std::printf("       crouched eye %.1f cm (asked 100)\n", P.Eye.z);
		SIMTEST_NEAR(P.Eye.z, 100.0, 2.0, "crouched, his eye comes down to the camera's (100 cm: Game/DICharacter's crouch)");
		SIMTEST_CHECK(P.Pos[FootL].z < Ankle + 1.5 && P.Pos[FootR].z < Ankle + 1.5, "crouched, both feet stay down");
		SIMTEST_CHECK(P.Pos[Calf[1]].x > P.Pos[FootR].x + 5.0, "crouched, the knees come forward over the feet");
		In.EyeHeight = 156.0;
		In.bInAir = true;
		for (int i = 0; i < 40; ++i)
		{
			S.Step(In, P);
			Track(P);
		}
		SIMTEST_CHECK(P.Pos[FootR].z > Ankle + 8.0, Say("in the air the legs tuck up (ankle %.1f)", P.Pos[FootR].z));
	}

	SIMTEST_SECTION("Leaning in (over an engine bay)");
	for (const double Fwd : {25.0, 55.0})
	{
		FPoser S(Body);
		FAvatarIn In;
		In.LookPitch = -35.0;
		for (int i = 0; i < 30; ++i) S.Step(In, P);
		const V3 Stood = P.Eye;
		In.EyeForward = Fwd;
		In.EyeHeight = Stood.z - Fwd * 0.6;   // (the eyes go along a look down)
		for (int i = 0; i < 90; ++i)
		{
			S.Step(In, P);
			Track(P);
		}
		std::printf("       leaning %.0f cm: eye forward %.1f, down to %.1f (asked %.1f), bend %.1f deg\n", Fwd, P.Eye.x - Stood.x, P.Eye.z, In.EyeHeight, S.ReachLean);
		// (55 cm along a look down is more than his back reaches with straight legs: he goes as far as it
		// does, and the copy under the camera is nudged the rest.)
		if (Fwd < 30.0)
			SIMTEST_NEAR(P.Eye.x - Stood.x, Fwd, 4.0, Say("leaning in %.0f cm, he bends from the hips until his eye is there", Fwd));
		else
			SIMTEST_CHECK(P.Eye.x - Stood.x > 30.0 && Fwd - (P.Eye.x - Stood.x) < 30.0, Say("leaning in %.0f cm, he bends as far as he reaches, within 30 cm of it", Fwd));
		SIMTEST_NEAR(P.Eye.z, In.EyeHeight, 4.0, Say("leaning in %.0f cm, his eye is at the camera's height", Fwd));
		SIMTEST_CHECK(P.Pos[FootL].z < Ankle + 1.5 && P.Pos[FootR].z < Ankle + 1.5, Say("leaning in %.0f cm, both feet stay down", Fwd));
		In.EyeForward = 0.0;
		In.EyeHeight = 156.0;
		for (int i = 0; i < 90; ++i) S.Step(In, P);
		SIMTEST_CHECK(S.ReachLean < 1.0, "back from leaning in, he stands up straight again");
	}

	SIMTEST_SECTION("Pushing a vehicle (Docs/Push.md)");
	{
		FPoser S(Body);
		FAvatarIn In;
		for (int i = 0; i < 30; ++i) S.Step(In, P);
		const int Pelvis = Body.Find("pelvis"), HeadB = Body.Find("head");
		const double Upright = P.Pos[HeadB].x - P.Pos[Pelvis].x;
		// Leant on her, his palms flat on her tail at chest height in front of him, walking into her slowly.
		In.PushLean = 1.0;
		In.Velocity = V3(60.0, 0, 0);
		for (int s = 0; s < 2; ++s)
		{
			const double Sg = s ? 1.0 : -1.0;
			In.Hand[s].bOn = true;
			In.Hand[s].At = V3(52.0, 22.0 * Sg, 118.0);
			In.Hand[s].Fingers = V3(0.1, 0.0, 1.0);
			In.Hand[s].Palm = V3(1.0, 0.0, 0.0);
			In.Hand[s].Grip = 0.1;
		}
		double Miss = 0.0, LowFoot = 1e9;
		for (int i = 0; i < 120; ++i)
		{
			S.Step(In, P);
			Track(P);
			if (i < 60) continue;
			Miss = std::max({Miss, P.HandMiss[0], P.HandMiss[1]});
			LowFoot = std::min({LowFoot, P.Pos[FootL].z, P.Pos[FootR].z});
		}
		const double Leant = P.Pos[HeadB].x - P.Pos[Pelvis].x;
		std::printf("       pushing: head %.1f cm ahead of his hips (upright %.1f), palms within %.2f cm\n", Leant, Upright, Miss);
		SIMTEST_CHECK(Leant > Upright + 15.0, "pushing, he leans into her from the hips");
		SIMTEST_CHECK(Miss < 4.0, Say("pushing, both palms are on her (worst %.2f cm)", Miss));
		SIMTEST_CHECK(LowFoot > Ankle - 0.5, "pushing, no foot goes into the ground");
		In.PushLean = 0.0;
		In.Velocity = V3();
		In.Hand[0].bOn = In.Hand[1].bOn = false;
		for (int i = 0; i < 90; ++i) S.Step(In, P);
		SIMTEST_CHECK(P.Pos[HeadB].x - P.Pos[Pelvis].x < Upright + 4.0, "let go, he stands up straight again");
	}

	SIMTEST_SECTION("Looking");
	for (const double Pitch : {-70.0, 0.0, 70.0})
	{
		FPoser S(Body);
		FAvatarIn In;
		In.LookPitch = Pitch;
		for (int i = 0; i < 30; ++i)
		{
			S.Step(In, P);
			Track(P);
		}
		const int H = Body.Find("head");
		const V3 Face = Rotate(P.W[H], V3(1, 0, 0));
		const double Got = std::atan2(Face.z, Face.x) * 180.0 / 3.14159265;
		SIMTEST_NEAR(Got, Pitch * 0.8, 8.0, Say("looking %+.0f: his face turns with it, his eyes the last fifth (%.1f)", Pitch, Got));
		SIMTEST_CHECK(P.Eye.z > P.Pos[Neck].z, Say("looking %+.0f: the eye stays over his neck", Pitch));
		SIMTEST_CHECK(std::fabs(P.Eye.x) < 30.0, Say("looking %+.0f: the eye stays over him (%.1f cm forward)", Pitch, P.Eye.x));
	}

	SIMTEST_SECTION("Hands to targets");
	{
		double Worst = 0.0, WorstWrist = 0.0;
		int ElbowUp = 0, Tried = 0;
		for (int s = 0; s < 2; ++s)
			for (double Fx = 15.0; Fx <= 55.0; Fx += 10.0)
				for (double Fy = -20.0; Fy <= 50.0; Fy += 10.0)
					for (double Fz = 90.0; Fz <= 150.0; Fz += 15.0)
					{
						FPoser S(Body);
						FAvatarIn In;
						const double Sg = s ? 1.0 : -1.0;
						In.Hand[s].bOn = true;
						In.Hand[s].At = V3(Fx, Fy * Sg, Fz);
						In.Hand[s].Fingers = V3(1, 0, -0.3);
						In.Hand[s].Palm = V3(0, -Sg, 0);
						S.Step(In, P);
						Track(P);
						const V3 Sh = P.Pos[Upper[s]];
						if ((In.Hand[s].At - Sh).Length() > (Poser.UpperArm + Poser.ForeArm) * 0.85) continue;
						++Tried;
						Worst = std::max(Worst, P.HandMiss[s]);
						const V3 E = P.Pos[Lower[s]], Wr = P.Pos[s ? HandR : HandL];
						const V3 Mid = (Sh + Wr) * 0.5;
						if (In.Hand[s].At.z < Sh.z && E.z > Mid.z + 3.0) ++ElbowUp;
						const V3 Fore = (Wr - E).Normalized();
						const int Mi = Body.Find(s ? "middle_01_r" : "middle_01_l");
						WorstWrist = std::max(WorstWrist, AngleBetween(Fore, P.Pos[Mi] - Wr) * 180.0 / 3.14159265);
					}
		SIMTEST_CHECK(Tried > 50, Say("%d targets in reach tried", Tried));
		SIMTEST_CHECK(Worst < 3.0, Say("every palm gets to its target (worst %.2f cm)", Worst));
		SIMTEST_CHECK(ElbowUp == 0, Say("no elbow cocked up over the arm (%d)", ElbowUp));
		SIMTEST_CHECK(WorstWrist < 80.0, Say("no wrist bent past 80 degrees (worst %.1f)", WorstWrist));
	}

	SIMTEST_SECTION("On a motorbike's bars (M3): elbows up and out");
	{
		// (The Corvano's grips from its sat rider's eye: Data/Bikes/corvano_mx/model.json, Bike/DIBike RiderPlaces.)
		double ElbowZ[2] = {0.0, 0.0}, ElbowOut[2] = {0.0, 0.0}, Miss[2] = {0.0, 0.0};
		for (int Up = 0; Up < 2; ++Up)
		{
			FPoser S(Body);
			FAvatarIn In;
			In.bSeated = true;
			In.ElbowsUp = Up ? 1.0 : 0.0;
			for (int h = 0; h < 2; ++h)
			{
				const double Sg = h ? 1.0 : -1.0;
				In.Hand[h].bOn = true;
				In.Hand[h].At = V3(24.0, 32.0 * Sg, -43.0);
				In.Hand[h].Palm = V3(0, 0, -1);
				In.Hand[h].Fingers = V3(1, 0, 0);
				In.Foot[h] = V3(-24.0, 22.0 * Sg, -126.0);
			}
			for (int i = 0; i < 90; ++i) S.Step(In, P);
			ElbowZ[Up] = P.Pos[Lower[1]].z - P.Pos[HandR].z;
			ElbowOut[Up] = P.Pos[Lower[1]].y;
			Miss[Up] = std::max(P.HandMiss[0], P.HandMiss[1]);
		}
		SIMTEST_CHECK(Miss[0] < 3.0 && Miss[1] < 3.0, Say("both hands on the grips either way (%.1f, %.1f cm off)", Miss[0], Miss[1]));
		SIMTEST_CHECK(ElbowZ[1] > ElbowZ[0] + 4.0, Say("elbows up: the elbow higher over the grip (%.1f cm, down and out %.1f)", ElbowZ[1], ElbowZ[0]));
		SIMTEST_CHECK(ElbowOut[1] >= ElbowOut[0] - 1.0, Say("and still out (%.1f cm, was %.1f)", ElbowOut[1], ElbowOut[0]));
	}

	SIMTEST_SECTION("In every kind's seat (Data/Vehicles/cabs.json, her models)");
	{
		std::map<std::string, DeadIronSim::CabSeat> Cabs;
		SIMTEST_CHECK(DeadIronSim::ReadCabsFile("Data/Vehicles/cabs.json", Cabs, &Err), "cabs.json reads");
		std::map<std::string, double> Floors, Cushions;
		SIMTEST_CHECK(ReadSeatFloors("Data/Avatar/seats.json", Floors, &Err), "Data/Avatar/seats.json reads");
		SIMTEST_CHECK(ReadSeatCushions("Data/Avatar/seats.json", Cushions, &Err), "seats.json's cushions read");
		std::map<std::string, double> Ups;
		SIMTEST_CHECK(ReadSeatEyeUps("Data/Avatar/seats.json", Ups, &Err), "seats.json's raised eyes read");
		AddLookSeats(Cabs, Ups);   // (as the game does: Vehicle/DITruck Cabs(); "scout@rebuild")
		RaiseSeatEyes(Cabs, Ups);
		std::map<std::string, double> Forwards;
		ReadSeatEyeForwards("Data/Avatar/seats.json", Forwards);   // (none is fine)
		MoveSeatEyesForward(Cabs, Forwards);
		for (const auto& [Kind, Seat] : Cabs)
		{
			FPoser S(Body);
			FCabHands Hands;
			Hands.FloorBelowEye = SeatFloor(Floors, Kind);
			Hands.CushionBelowEye = SeatCushion(Cushions, Kind);
			FCabControls C;
			FAvatarIn In;
			double WheelMiss = 0.0, FootMiss = 0.0, LockMiss = 0.0;
			int Off = 0, Frames = 0;
			for (int i = 0; i <= 480; ++i)
			{
				// Lock to lock and back, slowly, as a driver turns.
				C.Steer = std::sin(i / 480.0 * 2.0 * 3.14159265);
				Hands.Step(Seat, C, Dt, In);
				S.Step(In, P);
				Track(P);
				if (i > 30)
				{
					// (A hand taking a new hold travels to it for a few frames.)
					++Frames;
					if (std::max(P.HandMiss[0], P.HandMiss[1]) > 3.0)
					{
						++Off;
						if (std::getenv("AVATAR_DEBUG")) std::printf("       %s frame %d steer %+.2f misses %.1f %.1f\n", Kind.c_str(), i, C.Steer, P.HandMiss[0], P.HandMiss[1]);
					}
					if (std::fabs(C.Steer) > 0.995) LockMiss = std::max({LockMiss, P.HandMiss[0], P.HandMiss[1]});
					WheelMiss = std::max({WheelMiss, P.HandMiss[0], P.HandMiss[1]});
					FootMiss = std::max({FootMiss, P.FootMiss[0], P.FootMiss[1]});
				}
			}
			SIMTEST_CHECK(Off < Frames / 6 && LockMiss < 1.5, Say("%s: both hands on the %s through the turns (%d of %d frames a hand is between holds; at full lock %.1f cm off)", Kind.c_str(), Seat.Wheel.bHas ? "wheel" : "levers", Off, Frames, LockMiss));
			SIMTEST_CHECK(WheelMiss < 25.0, Say("%s: a new hold is never far (%.1f cm at most)", Kind.c_str(), WheelMiss));
			SIMTEST_CHECK(FootMiss < 2.0, Say("%s: both feet on the pedals (worst %.1f cm off)", Kind.c_str(), FootMiss));
			// Each lever and switch as it changes.
			struct FChange
			{
				const char* Id;
				void (*Do)(FCabControls&);
			};
			const FChange Changes[] = {
				{"gear", [](FCabControls& X) { X.Gear = X.Gear == 1 ? 2 : 1; }},
				{"range", [](FCabControls& X) { X.Range = X.Range ? 0 : 1; }},
				{"fourWD", [](FCabControls& X) { X.bFourWD = !X.bFourWD; }},
				{"diffLock", [](FCabControls& X) { X.bDiffLock = !X.bDiffLock; }},
				{"handbrake", [](FCabControls& X) { X.bHandbrake = !X.bHandbrake; }},
				{"handThrottle", [](FCabControls& X) { X.HandThrottle = X.HandThrottle > 0.5 ? 0.0 : 1.0; }},
				{"master", [](FCabControls& X) { X.bMaster = !X.bMaster; }},
				{"stop", [](FCabControls& X) { X.bStop = !X.bStop; }},
			};
			C.Steer = 0.0;
			for (const FChange& Ch : Changes)
			{
				if (!Seat.Find(Ch.Id)) continue;
				Ch.Do(C);
				double Miss = 1e9;
				bool bWent = false, bPoints = false;
				const V3 Ctl = FCabHands::FromDesign(Seat, Seat.Find(Ch.Id)->At);
				for (int i = 0; i < 40; ++i)
				{
					Hands.Step(Seat, C, Dt, In);
					S.Step(In, P);
					Track(P);
					for (int s = 0; s < 2; ++s)
						if (Hands.Reaching[s] == Ch.Id)
						{
							bWent = true;
							Miss = std::min(Miss, P.HandMiss[s]);
							// (Out of reach from his seat, the arm reaches straight at it.)
							const V3 Sh = P.Pos[Upper[s]], Hd = P.Pos[s ? HandR : HandL];
							if (AngleBetween(Hd - Sh, P.Eye + Ctl - Sh) < 12.0 * 3.14159265 / 180.0 && (Hd - Sh).Length() > 0.97 * (Poser.UpperArm + Poser.ForeArm)) bPoints = true;
						}
				}
				SIMTEST_CHECK(bWent && (Miss < 10.0 || bPoints), Say("%s: a hand goes to the %s (%.1f cm off%s)", Kind.c_str(), Ch.Id, Miss, Miss < 10.0 ? "" : ", reaching straight at it"));
				for (int i = 0; i < 90; ++i)
				{
					Hands.Step(Seat, C, Dt, In);
					S.Step(In, P);
				}
			}
			// His heels on her floor: a ray down from each heel meets her near it.
			std::vector<FTri> Tris;
			if (!LoadKind(Kind, Tris)) continue;
			// His seat on her cushion (0.4.0: upright, he sat through it): a ray down from his pelvis's joint
			// meets her seat about where his seat bones are.
			if (Hands.CushionBelowEye > 0.0)
			{
				const V3 Pv = P.Pos[Body.Find("pelvis")] - P.Eye;
				const DeadIronSim::V3 D = Seat.Eye + DeadIronSim::V3(Pv.y, Pv.z, -Pv.x) * 0.01;
				const double Under = FirstHit(Tris, D, DeadIronSim::V3(0, -1, 0)) * 100.0;
				const double Behind = FirstHit(Tris, D, DeadIronSim::V3(0, 0, 1)) * 100.0;   // (to her seat's back)
				std::printf("       %s seat: leaning %.0f deg, her seat %.1f cm under his pelvis (%.1f under the eye), its back %.1f cm behind it\n", Kind.c_str(), S.SeatLean, Under, -Pv.z + Under, Behind);
				// His head under her roof (0.6.0: it came through): a ray up from his head's joint, inside his
				// skull, meets her roof over the top of his hat.
				const int HeadB = Body.Find("head");
				const V3 CrownRest = V3(1.5, 0.0, 180.5) * BodyScale;   // (the hat's top: avatar.json's height)
				const V3 Crown = P.Pos[HeadB] + Rotate(P.W[HeadB], CrownRest - Body.Rest[HeadB]);
				const V3 Hj = P.Pos[HeadB] - P.Eye;
				const double Roof = FirstHit(Tris, Seat.Eye + DeadIronSim::V3(Hj.y, Hj.z, -Hj.x) * 0.01, DeadIronSim::V3(0, 1, 0)) * 100.0;
				const double Over = Roof - (Crown.z - P.Pos[HeadB].z);
				if (Roof < 1000.0) std::printf("       %s roof %.1f cm over his hat\n", Kind.c_str(), Over);
				// (The wayfarer's and scout's roofs are raised for him: Tools/vehicles/raise_cab.py.)
				SIMTEST_CHECK(Roof > 1000.0 || Over > 1.0, Say("%s: his head under her roof (%.1f cm clear)", Kind.c_str(), Over));
				SIMTEST_CHECK(Behind > 9.0, Say("%s: his back clear of her seat's back (%.1f cm behind his pelvis)", Kind.c_str(), Behind));
				SIMTEST_CHECK(Under > FPoser::PelvisOverSeat - 4.0 && Under < FPoser::PelvisOverSeat + 6.0, Say("%s: sat on her seat, not in it or over it (it is %.1f cm under his pelvis, his seat bones %.0f)", Kind.c_str(), Under, FPoser::PelvisOverSeat));
			}
			// His legs clear of her wheel (0.5.2: his thighs came up through the rim): the nearest the rim
			// comes to the line of each thigh and shin, from the bone's middle out (a thigh is about 9 cm thick
			// there, a shin 5, the rim 1).
			if (Seat.Wheel.bHas)
			{
				auto ToDesign = [&](const V3& B) { const V3 R = B - P.Eye; return Seat.Eye + DeadIronSim::V3(R.y, R.z, -R.x) * 0.01; };
				auto SegDist = [](const DeadIronSim::V3& A, const DeadIronSim::V3& B, const DeadIronSim::V3& X) {
					const DeadIronSim::V3 AB = B - A;
					const double T = std::max(0.0, std::min(1.0, (X - A).Dot(AB) / std::max(1e-9, AB.Dot(AB))));
					return (A + AB * T - X).Length();
				};
				double Clear = 1e9;
				for (int s = 0; s < 2; ++s)
				{
					const DeadIronSim::V3 Hip = ToDesign(P.Pos[Body.Find(s ? "thigh_r" : "thigh_l")]);
					const DeadIronSim::V3 Knee = ToDesign(P.Pos[Calf[s]]);
					const DeadIronSim::V3 Ank = ToDesign(P.Pos[s ? FootR : FootL]);
					for (int k = 0; k < 72; ++k)
					{
						const DeadIronSim::V3 R = Seat.Wheel.Rim(k / 72.0 * 2.0 * 3.14159265);
						const double C1 = SegDist(Hip, Knee, R) * 100.0 - 9.0, C2 = SegDist(Knee, Ank, R) * 100.0 - 6.0;
						if (std::getenv("AVATAR_DEBUG") && std::min(C1, C2) < Clear)
							std::printf("       %s %s %s at %d o'clock: %.1f\n", Kind.c_str(), s ? "right" : "left", C1 < C2 ? "thigh" : "shin", int(std::lround(k / 6.0)) % 12, std::min(C1, C2));
						Clear = std::min({Clear, C1, C2});
					}
				}
				std::printf("       %s legs: %.1f cm clear of her wheel's rim\n", Kind.c_str(), Clear);
				SIMTEST_CHECK(Clear > 0.0, Say("%s: his legs clear of her wheel (%.1f cm)", Kind.c_str(), Clear));
			}
			for (int s = 0; s < 2; ++s)
			{
				const V3 Heel = P.Pos[s ? FootR : FootL] - P.Eye;   // relative to the eye, body frame cm
				const DeadIronSim::V3 D = Seat.Eye + DeadIronSim::V3(Heel.y, Heel.z, -Heel.x) * 0.01;
				const double Down = FirstHit(Tris, D, DeadIronSim::V3(0, -1, 0));
				const double Floor = Down * 100.0;   // cm from the ankle down to her floor
				std::printf("       %s %s ankle: her floor %.1f cm under it (%.1f under the eye)\n", Kind.c_str(), s ? "right" : "left", Floor, -Heel.z + Floor);
				SIMTEST_CHECK(Floor > Ankle - 1.5 && Floor < Ankle + 9.0, Say("%s: %s heel on her floor, not in it (it is %.1f cm under the ankle, the heel %.1f: seats.json)", Kind.c_str(), s ? "right" : "left", Floor, Ankle));
			}
		}
	}

	SIMTEST_SECTION("Every pose");
	SIMTEST_CHECK(bFin, "every number finite");
	SIMTEST_CHECK(WorstStretch < 0.05, Say("no bone changes its length (worst %.4f cm)", WorstStretch));
	return SimTest::Finish("avatar_test");
}
