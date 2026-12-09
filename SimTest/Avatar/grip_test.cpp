// Every hand tool in the player's hand (Docs/Avatar.md "Tool grips"; the person after 0.6.0: "the
// shaft/handle of a tool needs to be gripped with the fingers curled around and the thumb curled around in
// the opposite direction"). On the real skeleton (Data/Avatar/avatar.json) and each tool's real model
// (Data/Tools/<id>/<id>_LOD0.glb), held where Kit/DIKitItem puts it: before his eyes looking ahead and
// looking down at his work, and at his side as the others see him.
//
//   1. Every tool has a hold (Data/Tools/tools.json, Tools/tools/blender_hand_tools.py HOLDS), and its
//      handle is where the hold says: the model's surface lies on the hold's outline round the palm.
//   2. The palm gets to the handle (within 1.5 cm) with the wrist bent no more than a wrist can.
//   3. The fingers are curled round it: each finger's last joint and tip lie on the handle, within 1.5 cm
//      (its middle joint a centimetre more: round a thin handle it stands off where the first bone leaves
//      it; and as much more as the hold's outline is let stand off a lumpy model, the meter's case or the
//      rope's coil), each finger bent 60 degrees or more and going round the handle.
//   4. Nothing goes through it: no finger's or thumb's bone crosses the model's surface, and none sits
//      deep in it (flesh gives: each bone's middle line at least a quarter of its half thickness clear).
//   5. The thumb curls round the other way from the fingers.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Avatar/AvatarBody.h"
#include "Avatar/AvatarPose.h"
#include "Avatar/ToolGrip.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"

using namespace DeadIronAvatar;

namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double Deg = Pi / 180.0;
char Buf[640];
const char* Say(const char* Fmt, ...) __attribute__((format(printf, 1, 2)));
const char* Say(const char* Fmt, ...)
{
	va_list A;
	va_start(A, Fmt);
	std::vsnprintf(Buf, sizeof Buf, Fmt, A);
	va_end(A);
	return Buf;
}
bool Verbose() { return std::getenv("GRIP_DEBUG") != nullptr; }

struct FTri
{
	V3 A, B, C;
};

// The model in its Grip socket's frame (cm; X its working end, Y its right, Z its top).
bool LoadTool(const std::string& Id, std::vector<FTri>& Out)
{
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	if (!DeadIronWorkshop::ReadGlb("Data/Tools/" + Id + "/" + Id + "_LOD0.glb", Prims)) return false;
	auto S = [](const DeadIronSim::V3& G) { return V3(G.x * 100.0, G.z * 100.0, G.y * 100.0); };
	for (const auto& P : Prims)
	{
		const size_t N = P.Idx.empty() ? P.Pos.size() : P.Idx.size();
		auto At = [&](size_t i) { return S(P.Pos[P.Idx.empty() ? i : P.Idx[i]]); };
		for (size_t i = 0; i + 2 < N; i += 3) Out.push_back({At(i), At(i + 1), At(i + 2)});
	}
	return !Out.empty();
}

V3 Closest(const V3& P, const FTri& T)
{
	// Ericson, Real-Time Collision Detection 5.1.5.
	const V3 Ab = T.B - T.A, Ac = T.C - T.A, Ap = P - T.A;
	const double D1 = Ab.Dot(Ap), D2 = Ac.Dot(Ap);
	if (D1 <= 0 && D2 <= 0) return T.A;
	const V3 Bp = P - T.B;
	const double D3 = Ab.Dot(Bp), D4 = Ac.Dot(Bp);
	if (D3 >= 0 && D4 <= D3) return T.B;
	const double Vc = D1 * D4 - D3 * D2;
	if (Vc <= 0 && D1 >= 0 && D3 <= 0) return T.A + Ab * (D1 / (D1 - D3));
	const V3 Cp = P - T.C;
	const double D5 = Ab.Dot(Cp), D6 = Ac.Dot(Cp);
	if (D6 >= 0 && D5 <= D6) return T.C;
	const double Vb = D5 * D2 - D1 * D6;
	if (Vb <= 0 && D2 >= 0 && D6 <= 0) return T.A + Ac * (D2 / (D2 - D6));
	const double Va = D3 * D6 - D5 * D4;
	if (Va <= 0 && (D4 - D3) >= 0 && (D5 - D6) >= 0) return T.B + (T.C - T.B) * ((D4 - D3) / ((D4 - D3) + (D5 - D6)));
	const double Den = 1.0 / (Va + Vb + Vc);
	return T.A + Ab * (Vb * Den) + Ac * (Vc * Den);
}

double Distance(const V3& P, const std::vector<FTri>& M)
{
	double Best = 1e18;
	for (const FTri& T : M) Best = std::min(Best, (Closest(P, T) - P).Length());
	return Best;
}

bool Crosses(const V3& O, const V3& E, const FTri& T)
{
	const V3 D = E - O;
	const V3 E1 = T.B - T.A, E2 = T.C - T.A, Pv = D.Cross(E2);
	const double Det = E1.Dot(Pv);
	if (std::fabs(Det) < 1e-12) return false;
	const double Inv = 1.0 / Det;
	const V3 S = O - T.A;
	const double U = S.Dot(Pv) * Inv;
	if (U < 0 || U > 1) return false;
	const V3 Q = S.Cross(E1);
	const double V = D.Dot(Q) * Inv;
	if (V < 0 || U + V > 1) return false;
	const double Tt = E2.Dot(Q) * Inv;
	return Tt > 1e-6 && Tt < 1.0 - 1e-6;
}

// How far outside a hold's outline a point is (cm; - inside), in the outline's plane.
double OutlineGap(const FToolHold& H, const V3& P)
{
	const V3 Ax = H.Along.Normalized();
	const V3 E1 = Across(H.PalmSide, Ax, V3(0, 0, 1)), E2 = Ax.Cross(E1);
	const V3 D = P - H.Mid;
	const double X = std::fabs(D.Dot(E1)), Y = std::fabs(D.Dot(E2));
	const double Rc = std::min(H.Round, std::min(H.Half, H.Wide));
	const double Qx = X - (H.Half - Rc), Qy = Y - (H.Wide - Rc);
	const double Out = std::hypot(std::max(Qx, 0.0), std::max(Qy, 0.0)) + std::min(std::max(Qx, Qy), 0.0);
	return Out - Rc;
}

struct FCase
{
	std::string Name;
	bool bFirstPerson;
	double Pitch;
	double NudgePitch = 0.0, NudgeRoll = 0.0;   // (degrees added to the tool's place)
};
} // namespace

int main()
{
	FBody Body;
	std::string Err;
	SIMTEST_SECTION("The skeleton and the tools");
	if (!SIMTEST_CHECK(ReadAvatarFile("Data/Avatar/avatar.json", Body, &Err), Say("the skeleton reads (%s)", Err.c_str())))
		return SimTest::Finish("grip_test");
	std::map<std::string, FToolHold> Holds;
	if (!SIMTEST_CHECK(ReadToolHolds("Data/Tools/tools.json", Holds, &Err), Say("Data/Tools/tools.json reads (%s)", Err.c_str())))
		return SimTest::Finish("grip_test");
	DeadIronSim::Json Index;
	DeadIronSim::Json::ParseFile("Data/Tools/tools.json", Index);
	std::vector<std::string> Ids;
	if (const DeadIronSim::Json* T = Index.Get("tools"))
		for (const auto& KV : T->O)
			// (The pieces fitted to her, not held: her battery locker and the meter's probes on her terminals.)
			if (!KV.second.Get("fitted")) Ids.push_back(KV.first);
	SIMTEST_CHECK(Ids.size() >= 10, Say("the tools are listed (%zu)", Ids.size()));
	const int HandR = Body.Find("hand_r"), LowerR = Body.Find("lowerarm_r"), MidR = Body.Find("middle_01_r");
	// Each view as placed and nudged a degree each way: the grip mustn't hang on a hair (0.6.0's first try
	// passed here and failed on GitHub's machines, its sums a hair different).
	std::vector<FCase> Cases;
	for (const FCase& C : {FCase{"before his eyes", true, 0.0}, FCase{"looking down at his work", true, -30.0}, FCase{"at his side (as the others see him)", false, 0.0}})
	{
		Cases.push_back(C);
		for (const double P : {-1.0, 1.0})
			for (const double R : {-1.0, 1.0})
			{
				FCase N = C;
				N.Name += Say(" (nudged %+.0f pitch, %+.0f roll)", P, R);
				N.NudgePitch = P, N.NudgeRoll = R;
				Cases.push_back(N);
			}
	}

	for (const std::string& Id : Ids)
	{
		SIMTEST_SECTION(Say("%s", Id.c_str()));
		const auto Hi = Holds.find(Id);
		if (!SIMTEST_CHECK(Hi != Holds.end(), Say("%s has a hold (Tools/tools/blender_hand_tools.py HOLDS)", Id.c_str()))) continue;
		const FToolHold& H = Hi->second;
		std::vector<FTri> Model;
		if (!SIMTEST_CHECK(LoadTool(Id, Model), Say("%s's model loads", Id.c_str()))) continue;

		// 1. The handle is where the hold says: round its outline, under the hand's width, the model's surface
		// lies on the outline (each ray out from its middle meets the surface within 4 mm of it).
		{
			const V3 Ax = H.Along.Normalized();
			const V3 E1 = Across(H.PalmSide, Ax, V3(0, 0, 1)), E2 = Ax.Cross(E1);
			int Rays = 0, On = 0;
			double Worst = 0.0;
			for (int a = 0; a < 3; ++a)
				for (int k = 0; k < 24; ++k)
				{
					const double Ang = 2.0 * Pi * k / 24.0;
					const V3 O = H.Mid + Ax * (-2.0 + 2.0 * a) + E1.Cross(Ax) * std::max(-H.Wide * 0.5, std::min(H.Wide * 0.5, H.Slide));
					const V3 D = E1 * std::cos(Ang) + E2 * std::sin(Ang);
					// Where the outline is that way, and where the model's surface is.
					double Lo = 0.0, Hi2 = 400.0;
					for (int i = 0; i < 40; ++i)
					{
						const double M = 0.5 * (Lo + Hi2);
						(OutlineGap(H, O + D * M) < 0.0 ? Lo : Hi2) = M;
					}
					// (Only where the hand reaches round it: a plank or the pump's pedal goes on far past the
					// fingers, and what is out there is not the hand's business.)
					if (Lo > 6.0) continue;
					// (The handle's skin: the outermost surface from 1.5 cm inside the outline to the outline's
					// looseness past it (a model's pieces overlap inside: the pump's tread is let into its pedal);
					// failing that the first one on to 3 cm past it (a gun's trigger stands in front of its handle,
					// the fingers round both).)
					double Skin = -1.0, Beyond = 1e9;
					for (const FTri& T : Model)
					{
						const V3 From = O + D * std::max(0.0, Lo - 1.5), Far = O + D * (Lo + 3.0);
						if (!Crosses(From, Far, T)) continue;
						const V3 N = (T.B - T.A).Cross(T.C - T.A);
						const double Den = N.Dot(D);
						if (std::fabs(Den) < 1e-12) continue;
						const double At = N.Dot(T.A - O) / Den;
						if (At <= Lo + H.Loose) Skin = std::max(Skin, At);
						else Beyond = std::min(Beyond, At);
					}
					double Hit = Skin >= 0.0 ? Skin : Beyond;
					if (Hit > 1e8) Hit = -1.0;
					if (Hit < 0.0) continue;
					++Rays;
					const double Gap = std::fabs(Hit - Lo);
					Worst = std::max(Worst, Gap);
					if (Gap <= H.Loose) ++On;
					else if (Verbose()) std::printf("    ray %d/%d: outline %.1f, surface %.1f\n", a, k, Lo, Hit);
				}
			SIMTEST_CHECK(Rays >= 24 && On >= Rays * 0.85, Say("%s's handle is the hold's outline: %d of %d rays meet its surface within %.0f mm of it (worst %.1f cm)", Id.c_str(), On, Rays, H.Loose * 10.0, Worst));
		}

		for (const FCase& C : Cases)
		{
			FPoser Poser(Body);
			FAvatarIn In;
			In.LookPitch = C.Pitch;
			FPose Out;
			Poser.Step(In, Out);
			FToolView View = ToolView(Id, C.bFirstPerson);
			if (const char* E = std::getenv(C.bFirstPerson ? "GRIP_VIEW_FP" : "GRIP_VIEW_TP"))   // (tuning: "p,y,r,x,y,z")
				std::sscanf(E, "%lf,%lf,%lf,%lf,%lf,%lf", &View.Pitch, &View.Yaw, &View.Roll, &View.At.x, &View.At.y, &View.At.z);
			View.Pitch += C.NudgePitch, View.Roll += C.NudgeRoll;
			if (const char* E = std::getenv("GRIP_JITTER"))   // (tuning: "pitch,roll,x,z" added to the view)
			{
				double P = 0, R = 0, X = 0, Z = 0;
				std::sscanf(E, "%lf,%lf,%lf,%lf", &P, &R, &X, &Z);
				View.Pitch += P, View.Roll += R, View.At.x += X, View.At.z += Z;
			}
			if (const char* E = std::getenv("GRIP_ONLY"))
				if (Id != E) continue;
			const Quat ViewTurn = RotatorTurn(View.Pitch, View.Yaw, View.Roll);
			Quat Turn;
			V3 At;
			if (C.bFirstPerson)
			{
				const Quat Cam = RotatorTurn(C.Pitch, 0.0, 0.0);
				Turn = Mul(Cam, ViewTurn);
				At = Out.Eye + Rotate(Cam, View.At);
			}
			else
			{
				Turn = ViewTurn;
				At = V3(0.0, 0.0, 90.0) + View.At;
			}
			In.Hand[1] = HoldTarget(H, Turn, At);
			for (int i = 0; i < 120; ++i) Poser.Step(In, Out);
			auto World = [&](const V3& P) { return At + Rotate(Turn, P); };
			std::vector<FTri> M = Model;
			for (FTri& T : M) T = {World(T.A), World(T.B), World(T.C)};

			// 1b. Seen from his eyes, looking ahead, it is in the frame (90 degrees across, 16:9, kept a fifth in
			// from its edges): the middle of its box and most of its sides, as the start check's OnScreen sees it
			// (0.7.0's jack hung below the frame there). Only the tools a game check looks for in hand: the big
			// things carried low (batteries, the booster) are meant to sit below the view.
			if (C.bFirstPerson && C.Pitch == 0.0 && C.NudgePitch == 0.0 && C.NudgeRoll == 0.0 && (Id == "jack" || Id == "multimeter" || Id == "blaster"))
			{
				const Quat Cam = RotatorTurn(C.Pitch, 0.0, 0.0), Back = Inverse(Cam);
				V3 Lo(1e9, 1e9, 1e9), Hi(-1e9, -1e9, -1e9);
				for (const FTri& T : M)
					for (const V3& P : {T.A, T.B, T.C})
					{
						const V3 Q = Rotate(Back, P - Out.Eye);
						Lo = V3(std::min(Lo.x, Q.x), std::min(Lo.y, Q.y), std::min(Lo.z, Q.z));
						Hi = V3(std::max(Hi.x, Q.x), std::max(Hi.y, Q.y), std::max(Hi.z, Q.z));
					}
				const V3 Mid = (Lo + Hi) * 0.5, Ext = (Hi - Lo) * 0.5;
				const double Across = 0.8 * std::tan(45.0 * Deg), Up = Across * 9.0 / 16.0;
				auto InFrame = [&](const V3& Q) { return Q.x > 5.0 && std::fabs(Q.y) <= Across * Q.x && std::fabs(Q.z) <= Up * Q.x; };
				int In = 0;
				for (const V3& O : {V3(0, 0, 0), V3(0, Ext.y * 0.7, 0), V3(0, -Ext.y * 0.7, 0), V3(Ext.x * 0.7, 0, 0), V3(-Ext.x * 0.7, 0, 0)})
					In += InFrame(Mid + O) ? 1 : 0;
				if (Verbose() || !InFrame(Mid))
					std::printf("    %s in view: middle (%.0f ahead, %.0f right, %.0f up), %d of 5 points in the frame\n", Id.c_str(), Mid.x, Mid.y, Mid.z, In);
				SIMTEST_CHECK(InFrame(Mid) && In >= 3, Say("%s %s: you can see it in your hand (its middle %.0f cm ahead, %.0f right, %.0f up; %d of 5 points in the frame)",
					Id.c_str(), C.Name.c_str(), Mid.x, Mid.y, Mid.z, In));
			}

			// 2. The palm on it, the wrist bent no more than it can.
			const V3 Fore = (Out.Pos[HandR] - Out.Pos[LowerR]).Normalized();
			const V3 Hand = (Out.Pos[MidR] - Out.Pos[HandR]).Normalized();
			const double Bend = AngleBetween(Fore, Hand) / Deg;
			SIMTEST_CHECK(Out.HandMiss[1] <= 1.5 && Bend <= 77.0, Say("%s %s: the palm on the handle (%.1f cm off), the wrist bent %.0f degrees", Id.c_str(), C.Name.c_str(), Out.HandMiss[1], Bend));
			if (!SIMTEST_CHECK(Poser.bWrapped[1], Say("%s %s: the hand closes round the handle", Id.c_str(), C.Name.c_str()))) continue;

			// 3. The fingers curled round it: their last two bones and tips on it.
			double FarOff = 0.0;
			std::string FarWhat;
			const char* Fn[5] = {"thumb", "index", "middle", "ring", "little"};
			for (int f = 1; f < 5; ++f)
				for (int j = 1; j < 4; ++j)
				{
					// (Round a thin handle the middle joint stands off it, where the first bone leaves it.)
					const double Off = Distance(Poser.Wrapped[1][f][j], M) - FPoser::FingerHalf[f] - (j == 1 ? 1.0 : 0.0);
					if (Off > FarOff) FarOff = Off, FarWhat = Say("%s %s", Fn[f], j == 3 ? "tip" : (j == 2 ? "last joint" : "middle joint"));
				}
			SIMTEST_CHECK(FarOff <= 1.5 + std::max(0.0, H.Loose - 0.4), Say("%s %s: the fingers curl round it (furthest off it: %s, %.1f cm)", Id.c_str(), C.Name.c_str(), FarWhat.empty() ? "none" : FarWhat.c_str(), FarOff));

			// 4. Nothing through it.
			int Through = 0;
			double Deepest = 1e9;
			std::string DeepWhat = "none";
			for (int f = 0; f < 5; ++f)
				for (int j = 0; j < 3; ++j)
				{
					const V3 A = Poser.Wrapped[1][f][j], B = Poser.Wrapped[1][f][j + 1];
					for (size_t t = 0; t < M.size(); ++t)
						if (Crosses(A, B, M[t]))
						{
							++Through;
							if (Verbose())
							{
								const V3 Cn = (Model[t].A + Model[t].B + Model[t].C) * (1.0 / 3.0);
								std::printf("    %s bone %d crosses the model at (%.1f, %.1f, %.1f) in its frame\n", Fn[f], j + 1, Cn.x, Cn.y, Cn.z);
							}
							break;
						}
					for (int k = 1; k <= 4; ++k)
					{
						const V3 P = A + (B - A) * (k / 4.0);
						const double Room = Distance(P, M) / FPoser::FingerHalf[f];
						if (Room < Deepest) Deepest = Room, DeepWhat = Say("%s bone %d", Fn[f], j + 1);
					}
				}
			SIMTEST_CHECK(Through == 0 && Deepest >= 0.25, Say("%s %s: no finger goes through it (%d bones cross its surface; the closest bone's middle %.0f%% of its half thickness from it: %s)", Id.c_str(), C.Name.c_str(), Through, Deepest * 100.0, DeepWhat.c_str()));

			// 5. The thumb round the other way: how far round the handle's middle each chain goes from its
			// first joint to its tip (+ the way round its length), and how far each finger bends.
			const V3 Ax = Rotate(Turn, H.Along).Normalized();
			const V3 Mw = World(H.Mid);
			double Round[5] = {0, 0, 0, 0, 0}, Curl[5] = {0, 0, 0, 0, 0};
			for (int f = 0; f < 5; ++f)
			{
				for (int j = f == 0 ? 1 : 0; j < 4; ++j)
				{
					if (j == 0) continue;
					const V3 A = Poser.Wrapped[1][f][j - 1] - Mw, B = Poser.Wrapped[1][f][j] - Mw;
					const V3 Af = A - Ax * A.Dot(Ax), Bf = B - Ax * B.Dot(Ax);
					Round[f] += std::atan2(Af.Cross(Bf).Dot(Ax), Af.Dot(Bf)) / Deg;
				}
				V3 Prev = Hand;
				for (int j = 0; j < 3; ++j)
				{
					const V3 D = (Poser.Wrapped[1][f][j + 1] - Poser.Wrapped[1][f][j]).Normalized();
					Curl[f] += AngleBetween(Prev, D) / Deg;
					Prev = D;
				}
			}
			if (const char* Dump = std::getenv("GRIP_DUMP"))
				if (std::string(Dump) == Id)
					if (FILE* F = std::fopen(Say("/tmp/claude-0/sc/grip_%s_%d.txt", Id.c_str(), static_cast<int>(&C - Cases.data())), "w"))
					{
						const V3 Aw = Rotate(Turn, H.Along).Normalized(), Sw = Rotate(Turn, H.PalmSide);
						std::fprintf(F, "mid %f %f %f\nalong %f %f %f\nside %f %f %f\nshape %f %f %f\n", Mw.x, Mw.y, Mw.z, Aw.x, Aw.y, Aw.z, Sw.x, Sw.y, Sw.z, H.Half, H.Wide, H.Round);
						std::fprintf(F, "hand %f %f %f\nlower %f %f %f\n", Out.Pos[HandR].x, Out.Pos[HandR].y, Out.Pos[HandR].z, Out.Pos[LowerR].x, Out.Pos[LowerR].y, Out.Pos[LowerR].z);
						for (int f = 0; f < 5; ++f)
							for (int j = 0; j < 4; ++j) std::fprintf(F, "f%d %f %f %f\n", f, Poser.Wrapped[1][f][j].x, Poser.Wrapped[1][f][j].y, Poser.Wrapped[1][f][j].z);
						for (size_t t = 0; t < M.size(); t += 1) std::fprintf(F, "t %f %f %f %f %f %f %f %f %f\n", M[t].A.x, M[t].A.y, M[t].A.z, M[t].B.x, M[t].B.y, M[t].B.z, M[t].C.x, M[t].C.y, M[t].C.z);
						std::fclose(F);
					}
			const double Fingers = (Round[1] + Round[2] + Round[3] + Round[4]) / 4.0;
			const double Bent = (Curl[1] + Curl[2] + Curl[3] + Curl[4]) / 4.0;
			if (Verbose())
				std::printf("  %s %s: round thumb %.0f index %.0f middle %.0f ring %.0f little %.0f; curled %.0f; miss %.1f, wrist %.0f\n", Id.c_str(), C.Name.c_str(), Round[0], Round[1], Round[2], Round[3], Round[4], Bent, Out.HandMiss[1], Bend);
			SIMTEST_CHECK(Bent >= 60.0 && std::fabs(Fingers) >= 8.0, Say("%s %s: the fingers curl round it (each bent %.0f degrees, %.0f degrees round it)", Id.c_str(), C.Name.c_str(), Bent, std::fabs(Fingers)));
			SIMTEST_CHECK(Round[0] * Fingers < 0.0 && std::fabs(Round[0]) >= 10.0, Say("%s %s: the thumb goes round it the other way (%.0f degrees round against the fingers' %.0f)", Id.c_str(), C.Name.c_str(), Round[0], Fingers));
		}
	}
	return SimTest::Finish("grip_test");
}
