// The yard rig (Sim/Map/YardRig, map baker): the estate's starts, truck bay and title camera carried to a
// baked map's yard keep their places round the yard, turned with its way out and raised with it.
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/YardRig.h"
#include "simtest.h"

using namespace DeadIronSim;

int main()
{
	SIMTEST_SECTION("The estate's yard");
	FYardFrame Estate;
	std::string Err;
	const bool Ok = Estate.Read("Data/Maps/Estate/features.json", &Err);
	SIMTEST_CHECK(Ok, ("the estate's features.json has its yard and start " + Err).c_str());
	if (!Ok) return SimTest::Finish("yard_rig_test");
	std::printf("  yard (%.1f, %.1f) at %.2f m, out at %.1f deg\n", Estate.X, Estate.Z, Estate.Y, Estate.OutYawDeg());

	SIMTEST_SECTION("Carrying the rig");
	{
		const FRigPlace P{Estate.X * 100 + 700, Estate.Z * 100 - 300, Estate.Y * 100 + 97, 33};
		const FRigPlace Same = CarryRig(Estate, Estate, P);
		SIMTEST_CHECK(std::abs(Same.X - P.X) < 1e-6 && std::abs(Same.Y - P.Y) < 1e-6 && std::abs(Same.Z - P.Z) < 1e-6 && std::abs(Same.YawDeg - 33) < 1e-6,
			"to its own yard: where it was");

		FYardFrame To;
		To.X = -265, To.Z = 385, To.Y = 251.4, To.Yaw = Estate.Yaw + 3.14159265358979323846 / 2;
		const FRigPlace Q = CarryRig(Estate, To, P);
		const double D0 = std::hypot(P.X - Estate.X * 100, P.Y - Estate.Z * 100), D1 = std::hypot(Q.X - To.X * 100, Q.Y - To.Z * 100);
		SIMTEST_NEAR(D1, D0, 1e-6, "as far from the new yard's middle");
		SIMTEST_NEAR(Q.Z - To.Y * 100, P.Z - Estate.Y * 100, 1e-6, "as high above the new yard");
		const double Turn = std::remainder(Q.YawDeg - P.YawDeg, 360.0);
		SIMTEST_NEAR(std::abs(Turn), 90.0, 1e-6, "turned a quarter with the way out");
		// The same place in the yard's own frame (along the way out, to its right).
		auto Local = [](const FYardFrame& F, const FRigPlace& R, double& U, double& V)
		{
			const double A = F.OutYawDeg() * 3.14159265358979323846 / 180;
			const double Dx = R.X - F.X * 100, Dy = R.Y - F.Z * 100;
			U = Dx * std::cos(A) + Dy * std::sin(A), V = -Dx * std::sin(A) + Dy * std::cos(A);
		};
		double U0, V0, U1, V1;
		Local(Estate, P, U0, V0), Local(To, Q, U1, V1);
		SIMTEST_CHECK(std::abs(U0 - U1) < 1e-6 && std::abs(V0 - V1) < 1e-6, "the same place along and across the way out");
	}
	return SimTest::Finish("yard_rig_test");
}
