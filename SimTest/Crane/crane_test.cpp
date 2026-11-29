// The engine crane (Source/DeadIron/Sim/Workshop/CraneRig): the linkage, pumping it up a stroke at a
// time, letting it down slowly with the release button, and that its hook reaches every truck's
// engine and gearbox. Data/Crane/crane.json (the Blender model's numbers) must match the rig's.
#include "simtest.h"

#include "Vehicle/SimJson.h"
#include "Workshop/CraneRig.h"
#include "Workshop/PartsRegister.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace DeadIronWorkshop;
using DeadIronSim::Json;

namespace
{
void ModelAgrees()
{
	SIMTEST_SECTION("The model's numbers (Data/Crane/crane.json) are the rig's");
	Json J;
	std::string Err;
	if (!SIMTEST_CHECK(Json::ParseFile("Data/Crane/crane.json", J, &Err), "crane.json reads")) return;
	const CraneGeometry G;
	auto Pt = [&](const char* Key, const CraneV2& Want, const char* What) {
		const Json* A = J.Get(Key);
		const bool bOk = A && A->IsArray() && A->A.size() == 3;
		SIMTEST_CHECK(bOk, What);
		if (!bOk) return;
		SIMTEST_NEAR(A->At(0), Want.X, 1e-4, What);
		SIMTEST_NEAR(A->At(1), 0.0, 1e-4, What);
		SIMTEST_NEAR(A->At(2), Want.Z, 1e-4, What);
	};
	Pt("boomPivot", G.BoomPivot, "boom pin");
	Pt("ramBase", G.RamBase, "ram foot pin");
	Pt("ramTopOnBoom", G.RamTopOnBoom, "ram top pin on the boom");
	Pt("tipOnBoom", G.TipOnBoom, "tackle pin on the boom");
	const Json* R = J.Get("boomRangeDeg");
	SIMTEST_CHECK(R && R->A.size() == 2 && R->At(0) == G.MinDeg && R->At(1) == G.MaxDeg, "boom travel");
	SIMTEST_NEAR(J.Num("hookBelowTip"), G.HookBelowTip, 1e-6, "hook under the tip");
	SIMTEST_NEAR(J.Num("pumpRestDeg"), G.PumpRestDeg, 1e-6, "pump handle at rest");
	SIMTEST_NEAR(J.Num("pumpStrokeDeg"), G.PumpStrokeDeg, 1e-6, "pump stroke");
	SIMTEST_NEAR(J.Num("bodyLength"), G.BodyLength, 1e-6, "ram body");
	SIMTEST_NEAR(J.Num("rodLength"), G.RodLength, 1e-6, "ram rod");
	SIMTEST_NEAR(J.Num("massKg"), G.MassKg, 1e-6, "mass");
	if (const Json* PP = J.Get("pumpPivot"))
		for (int I = 0; I < 3; ++I) SIMTEST_NEAR(PP->At(I), G.PumpPivot[I], 2e-4, "pump handle pivot");
	if (const Json* PG = J.Get("pushGrip"))
		for (int I = 0; I < 3; ++I) SIMTEST_NEAR(PG->At(I), G.PushGrip[I], 1e-4, "push handle");
	const Json* C = J.Get("castors");
	SIMTEST_CHECK(C && C->A.size() == 4, "four castors");
	if (C && C->A.size() == 4)
		for (int I = 0; I < 4; ++I)
		{
			SIMTEST_NEAR(C->A[I].At(0), G.Castors[I][0], 1e-4, "castor x");
			SIMTEST_NEAR(C->A[I].At(1), G.Castors[I][1], 1e-4, "castor y");
			SIMTEST_NEAR(C->A[I].At(2), G.CastorTop, 1e-4, "castor top");
		}
	SIMTEST_NEAR(J.Num("castorTrail"), G.CastorTrail, 1e-6, "castor trail");
	SIMTEST_NEAR(J.Num("wheelRadius"), G.WheelRadius, 1e-6, "castor wheel");
	const CraneRig Rig;
	SIMTEST_NEAR(J.Num("ramRestLength"), Rig.RamAt(0.0), 1e-3, "ram length at rest");
	// Every part made, with three LODs and a texture.
	const Json* P = J.Get("parts");
	for (const char* Id : {"frame", "boom", "ramBody", "ramRod", "pump", "tackle", "castor", "wheel"})
	{
		const Json* E = P ? P->Get(Id) : nullptr;
		char What[96];
		std::snprintf(What, sizeof What, "part %s exported with LODs", Id);
		SIMTEST_CHECK(E && E->Get("lod0") && E->Get("lod2") && E->Num("texture") >= 512, What);
	}
}

void Linkage()
{
	SIMTEST_SECTION("Linkage");
	const CraneRig Rig;
	const CraneGeometry& G = Rig.Geometry();
	bool bRises = true;
	double Last = -1;
	for (double D = G.MinDeg; D <= G.MaxDeg + 1e-9; D += 0.5)
	{
		const double L = Rig.RamAt(D);
		if (L <= Last) bRises = false;
		Last = L;
	}
	SIMTEST_CHECK(bRises, "the ram lengthens all the way as the boom rises (one ram length, one boom angle)");
	for (double D : {-15.0, -3.0, 0.0, 17.5, 44.0, 60.0}) SIMTEST_NEAR(Rig.BoomAt(Rig.RamAt(D)), D, 1e-6, "boom from ram length");
	// The rod stays in its cylinder and always shows.
	SIMTEST_CHECK(Rig.RamMin() > G.BodyLength + 0.02, "rod shows above the gland with the boom right down");
	SIMTEST_CHECK(Rig.RamMax() - G.BodyLength < G.RodLength - 0.05, "rod keeps 5 cm in the cylinder with the boom right up");
	SIMTEST_CHECK(Rig.RamMax() - Rig.RamMin() < G.BodyLength - 0.1, "the stroke fits in the cylinder");
	// The tip stays ahead of the mast and the hook off the floor... and reaches it.
	SIMTEST_CHECK(Rig.TipAt(G.MaxDeg).X > 0.6, "boom right up: tip still well ahead of the mast");
	SIMTEST_CHECK(Rig.HookAt(G.MinDeg).Z < 0.32, "boom right down: hook down to 32 cm (an engine on the floor)");
	SIMTEST_CHECK(Rig.HookAt(G.MinDeg).Z > 0.05, "boom right down: hook still off the floor");
	SIMTEST_CHECK(Rig.HookAt(G.MaxDeg).Z > 2.15, "boom right up: hook above 2.15 m");
	// The ram turns with the boom, not as far.
	CraneRig R2;
	R2.SetBoom(G.MaxDeg);
	SIMTEST_CHECK(R2.RamTurnDeg() > 0 && R2.RamTurnDeg() < G.MaxDeg, "ram turns the boom's way, less than the boom");
}

void Pumping()
{
	SIMTEST_SECTION("Pumping it up");
	CraneRig Rig;
	Rig.SetBoom(Rig.Geometry().MinDeg);
	const double Dt = 1.0 / 60.0;
	double T = 0, Last = Rig.Boom(), MostPump = 0;
	bool bNeverDown = true;
	int Sounds = 0;
	while (!Rig.AtTop() && T < 120)
	{
		if (Rig.Step(Dt, true, false, 560.0)) ++Sounds;
		if (Rig.Boom() < Last - 1e-9) bNeverDown = false;
		Last = Rig.Boom();
		MostPump = std::max(MostPump, Rig.PumpDeg());
		T += Dt;
	}
	std::printf("       %d strokes, %.1f s from the bottom to the top with a 560 kg engine on\n", Rig.Strokes(), T);
	SIMTEST_CHECK(Rig.AtTop(), "pumped to the top");
	SIMTEST_CHECK(bNeverDown, "never sinks while pumped");
	SIMTEST_CHECK(Rig.Strokes() >= 15 && Rig.Strokes() <= 40, "15 to 40 strokes for the whole travel");
	SIMTEST_CHECK(T >= 10 && T <= 40, "10 to 40 s for the whole travel");
	SIMTEST_CHECK(Sounds == Rig.Strokes(), "a stroke sound for every stroke");
	SIMTEST_NEAR(MostPump, Rig.Geometry().PumpStrokeDeg, 0.5, "the handle goes the whole stroke");
	// One push lifts the hook a few centimetres, not a lurch.
	CraneRig One;
	const double H0 = One.Hook().Z;
	for (int I = 0; I < 48; ++I) One.Step(Dt, true, false, 0.0);
	One.Step(Dt, false, false, 0.0);
	const double Rise = One.Hook().Z - H0;
	std::printf("       one stroke lifts the hook %.1f cm\n", Rise * 100.0);
	SIMTEST_CHECK(Rise > 0.03 && Rise < 0.12, "one stroke lifts the hook 3 to 12 cm");
	// Let go part way down: the handle springs back up and no more oil goes in.
	CraneRig Part;
	for (int I = 0; I < 12; ++I) Part.Step(Dt, true, false, 0.0);
	const double Mid = Part.Ram();
	for (int I = 0; I < 120; ++I) Part.Step(Dt, false, false, 0.0);
	SIMTEST_NEAR(Part.Ram(), Mid, 1e-9, "let go mid-stroke: the ram stays");
	SIMTEST_NEAR(Part.PumpDeg(), 0.0, 1e-9, "and the handle is back up");
	// Overloaded: the relief valve: pumping does nothing.
	CraneRig Over;
	const double R0 = Over.Ram();
	for (int I = 0; I < 600; ++I) Over.Step(Dt, true, false, 1400.0);
	SIMTEST_NEAR(Over.Ram(), R0, 1e-9, "1400 kg on the hook: the pump won't lift it");
	SIMTEST_CHECK(Over.Strokes() > 0, "though the handle still goes");
}

void Releasing()
{
	SIMTEST_SECTION("Letting it down with the release button");
	const double Dt = 1.0 / 60.0;
	for (double Kg : {0.0, 230.0, 560.0})
	{
		CraneRig Rig;
		Rig.SetBoom(Rig.Geometry().MaxDeg);
		double T = 0, Fastest = 0, Last = Rig.Hook().Z;
		while (!Rig.AtBottom() && T < 200)
		{
			Rig.Step(Dt, false, true, Kg);
			Fastest = std::max(Fastest, (Last - Rig.Hook().Z) / Dt);
			Last = Rig.Hook().Z;
			T += Dt;
		}
		char What[128];
		std::printf("       %.0f kg: %.1f s from the top to the bottom, hook at most %.0f cm/s\n", Kg, T, Fastest * 100.0);
		std::snprintf(What, sizeof What, "%.0f kg: let right down", Kg);
		SIMTEST_CHECK(Rig.AtBottom(), What);
		std::snprintf(What, sizeof What, "%.0f kg: slowly (12 s or more for the whole travel)", Kg);
		SIMTEST_CHECK(T >= 12, What);
		std::snprintf(What, sizeof What, "%.0f kg: hook never drops faster than 15 cm/s", Kg);
		SIMTEST_CHECK(Fastest < 0.15, What);
	}
	CraneRig A, B;
	A.SetBoom(30);
	B.SetBoom(30);
	for (int I = 0; I < 120; ++I)
	{
		A.Step(Dt, false, true, 0.0);
		B.Step(Dt, false, true, 560.0);
	}
	SIMTEST_CHECK(B.Boom() < A.Boom(), "a little quicker down with an engine on");
	CraneRig Both;
	Both.SetBoom(30);
	for (int I = 0; I < 120; ++I) Both.Step(Dt, true, true, 0.0);
	SIMTEST_CHECK(Both.Boom() < 30, "button held while pumping: it goes down (the button wins)");
}

void ReachesEveryTruck()
{
	SIMTEST_SECTION("The hook reaches every truck's engine and gearbox");
	const CraneRig Rig;
	const double Lo = Rig.HookAt(Rig.Geometry().MinDeg).Z, Hi = Rig.HookAt(Rig.Geometry().MaxDeg).Z;
	Json Index;
	if (!SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index), "vehicles index reads")) return;
	std::vector<std::string> Kinds;
	if (const Json* V = Index.Get("kinds"))
		for (const auto& E : V->O) Kinds.push_back(E.first);
	int Eyes = 0;
	for (const std::string& K : Kinds)
	{
		Register R;
		if (!R.LoadFile("Data/Vehicles/" + K + "/vehicle.json")) continue;
		for (const Place& P : R.Places)
		{
			if (!P.bEye) continue;
			++Eyes;
			// The vehicle's frame has y up and its origin on the ground.
			const double H = P.Pivot.y + P.Eye.y;
			char What[128];
			std::snprintf(What, sizeof What, "%s %s: eye %.2f m up, hook goes %.2f .. %.2f m", K.c_str(), P.Id.c_str(), H, Lo, Hi);
			SIMTEST_CHECK(H > Lo + 0.05 && H < Hi - 0.05, What);
		}
	}
	SIMTEST_CHECK(Eyes >= 10, "found the trucks' engines and gearboxes");
}
} // namespace

int main()
{
	ModelAgrees();
	Linkage();
	Pumping();
	Releasing();
	ReachesEveryTruck();
	return SimTest::Finish("crane_test");
}
