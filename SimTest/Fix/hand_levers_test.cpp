// Her hand levers outside the cab (Source/DeadIron/Sim/Fix/HandLevers): the primer, the stop lever and the
// winch box's lever each visibly turn when they are worked, and lie still when they are not (0.5.0, the
// person: "the levers that I click on should move ... the levers were also those found on the side of an
// engine ... and the front of the winch"). Run from the repository root (ctest does). Docs/Fix.md.
#include <cmath>
#include <string>

#include "Fix/HandLevers.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronFix;
using DeadIronSim::V3;

namespace
{
// The angle between two unit arms (rad).
double Between(const V3& A, const V3& B)
{
	const double D = A.x * B.x + A.y * B.y + A.z * B.z;
	return std::acos(D > 1 ? 1 : (D < -1 ? -1 : D));
}
} // namespace

int main()
{
	SIMTEST_SECTION("The primer strokes when it is pumped");
	{
		const HandLeverShape P = PrimerShape();
		const double Beat = 0.75;
		SIMTEST_NEAR(PrimerSwing(-1, Beat), 0.0, 1e-9, "at rest it lies up");
		double Most = 0;
		for (double t = 0; t < Beat; t += 0.01) Most = std::fmax(Most, PrimerSwing(t, Beat));
		SIMTEST_CHECK(Most > 0.95, "a stroke takes it right down");
		SIMTEST_NEAR(PrimerSwing(Beat, Beat), 0.0, 1e-9, "and lets it back up by the next beat");
		const double Turn = Between(ArmDir(P, 0), ArmDir(P, Most));
		SIMTEST_CHECK(Turn > 0.5, "the arm visibly turns about its pivot (more than half a radian)");
		SIMTEST_CHECK(ArmDir(P, 1).y < ArmDir(P, 0).y, "down is down");
	}

	SIMTEST_SECTION("The stop lever lies where she has it, and rocks as a seized one is worked");
	{
		const HandLeverShape S = StopShape();
		SIMTEST_NEAR(StopSwing(0, false, 0, -1), 0.0, 1e-9, "run: up");
		SIMTEST_NEAR(StopSwing(1, false, 0, -1), 1.0, 1e-9, "stop: swung down");
		SIMTEST_CHECK(Between(ArmDir(S, 0), ArmDir(S, 1)) > 0.8, "run to stop is a plain swing of the arm");
		SIMTEST_CHECK(ArmDir(S, 0).y > 0.5, "at run the arm stands up from its pivot");
		SIMTEST_NEAR(StopSwing(1, true, 0, -1), 1.0, 1e-9, "seized and left alone, it sits at stop");
		double Least = 1;
		for (double t = 0; t < 1; t += 0.01) Least = std::fmin(Least, StopSwing(1, true, 0, t));
		SIMTEST_CHECK(Least < 0.95, "worked, it gives a little even dry");
		double LeastFree = 1;
		for (double t = 0; t < 1; t += 0.01) LeastFree = std::fmin(LeastFree, StopSwing(1, true, 1, t));
		SIMTEST_CHECK(LeastFree < Least, "and more as it frees");
		SIMTEST_CHECK(Between(ArmDir(S, 1), ArmDir(S, Least)) > 0.07, "seized, the knob still moves (over 4 degrees)");
		double Most = 0;
		for (double t = 0; t < 1; t += 0.01) Most = std::fmax(Most, StopSwing(0, false, 0, t));
		SIMTEST_CHECK(Most > 0.3, "free, worked at run, it swings well over toward stop");
		SIMTEST_NEAR(StopSwing(0, false, 0, -1), 0.0, 1e-9, "and lies back at run when let go");
	}

	SIMTEST_SECTION("The winch box's lever goes back for in, forward for out");
	{
		SIMTEST_NEAR(WinchBoxTilt(0), 0.0, 1e-9, "upright at rest");
		SIMTEST_CHECK(WinchBoxTilt(1) > 0.3 && WinchBoxTilt(-1) < -0.3, "each way a plain throw");
		double A = 0;
		for (int i = 0; i < 20; i++) A = EaseTo(A, WinchBoxTilt(1), 18, 1.0 / 60);
		SIMTEST_CHECK(A > 0.95 * WinchBoxThrow, "it gets there in a third of a second");
		for (int i = 0; i < 20; i++) A = EaseTo(A, WinchBoxTilt(0), 18, 1.0 / 60);
		SIMTEST_CHECK(std::fabs(A) < 0.05 * WinchBoxThrow, "and springs back upright when let go");
	}

	SIMTEST_SECTION("Every kind with a winch box has one in Data/Fix/works.json, facing a way");
	{
		DeadIronSim::Json W;
		std::string Err;
		if (SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Fix/works.json", W, &Err), "works.json reads"))
		{
			const char* WithBox[] = {"ranger", "scout", "wayfarer", "carrier", "sixty", "colossus", "surveyor"};
			for (const char* K : WithBox)
			{
				const DeadIronSim::Json* Kind = W.Get(K);
				const DeadIronSim::Json* B = Kind ? Kind->Get("winchBox") : nullptr;
				const bool bHas = B && B->IsObject() && B->Get("at") && BoxFaceOf(B->Str("face").c_str()) != EBoxFace::None;
				SIMTEST_CHECK(bHas, (std::string(K) + " has her winch box").c_str());
			}
			const V3 Out = BoxOutward(EBoxFace::Fore);
			SIMTEST_CHECK(Out.z < 0, "fore looks forward (-z)");
			// Wound in, each box's lever leans toward her cab along her length; never in and out across her
			// (0.8.0, the Carrier's box on her side: "when pulling the cable in the handle should move to the
			// driver's cab. when putting slack on the cable it should move to the back of the vehicle").
			DeadIronSim::Json Cabs;
			if (SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Vehicles/cabs.json", Cabs, &Err), "cabs.json reads"))
				for (const char* K : WithBox)
				{
					const DeadIronSim::Json* B = W.Get(K) ? W.Get(K)->Get("winchBox") : nullptr;
					const DeadIronSim::Json* C = Cabs.Get(K);
					const DeadIronSim::Json* Eye = C ? C->Get("eye") : nullptr;
					if (!B || !B->Get("at")) continue;
					const double BoxZ = B->Get("at")->At(2, 0.0);
					const double CabZ = Eye ? Eye->At(2, 0.0) : -1000.0;   // (a trailer: her tow truck, ahead)
					const V3 In = WinchBoxWindIn(BoxFaceOf(B->Str("face").c_str()), BoxZ, CabZ);
					std::printf("  %s: box %s at z %.2f, cab z %.2f, wind in leans [%.0f, %.0f, %.0f]\n", K, B->Str("face").c_str(), BoxZ, CabZ, In.x, In.y, In.z);
					SIMTEST_CHECK(std::fabs(In.x) < 1e-9 && std::fabs(In.y) < 1e-9, (std::string(K) + ": her winch box's lever swings along her, not across").c_str());
					SIMTEST_CHECK(In.z * (CabZ - BoxZ) > 0, (std::string(K) + ": wound in, it leans toward her cab").c_str());
				}
		}
	}
	return SimTest::Finish("hand_levers_test");
}
