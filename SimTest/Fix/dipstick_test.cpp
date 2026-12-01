// Her dipstick as drawn (Sim/Fix/Dipstick): drawn out it lifts clear of its tube and is held up side on to
// whoever is looking, and the oil on it is the sump's level against its LOW and FULL notches.
#include "simtest.h"
#include "Fix/Dipstick.h"

#include <cmath>
#include <string>

using namespace DeadIronFix;
using DeadIronSim::V3;

int main()
{
	SIMTEST_SECTION("The oil on the stick is the sump's level");
	SIMTEST_NEAR(WetLength(1.0), Dip::Full, 1e-9, "full oil wets it to the FULL notch");
	SIMTEST_NEAR(WetLength(0.0), 0.0, 1e-9, "no oil, a dry stick");
	SIMTEST_NEAR(WetLength(0.5), Dip::Full * 0.5, 1e-9, "half way up to FULL");
	SIMTEST_CHECK(WetLength(0.2) < Dip::Low, "low oil is under the LOW notch");
	SIMTEST_CHECK(WetLength(0.6) > Dip::Low && WetLength(0.6) < Dip::Full, "between the notches");
	SIMTEST_CHECK(WetLength(0.3) < WetLength(0.6) && WetLength(0.6) < WetLength(0.9), "more oil, wetter stick");
	SIMTEST_CHECK(std::string(MarkWords(0.2)) == "Under the low mark" && std::string(MarkWords(1.0)) == "At the full mark" &&
					  std::string(MarkWords(0.0)) == "Dry: no oil on the stick" && std::string(MarkWords(0.6)) == "Between the marks",
		"the words read off the notches");
	double R0, G0, B0, R1, G1, B1;
	OilColour(0.0, R0, G0, B0);
	OilColour(1.0, R1, G1, B1);
	SIMTEST_CHECK(R0 > 0.5 && R0 > B0 * 3, "fresh oil is amber");
	SIMTEST_CHECK(R1 < 0.1 && G1 < 0.1, "old oil is black");

	SIMTEST_SECTION("Drawn out it lifts out of its tube and is held up to be read");
	double Out = 0;
	for (int i = 0; i < 9; i++) Out = StepOut(Out, true, 0.1);
	SIMTEST_NEAR(Out, 1.0, 1e-9, "all the way out in 0.9 s");
	Out = StepOut(Out, false, 0.45);
	SIMTEST_NEAR(Out, 0.5, 1e-9, "put back, it goes the same way back");
	const V3 Top(100, 50, 150), Up(0, 0, 1), Viewer(100, -100, 170);
	const DipPose Home = PoseAt(0, Top, Up, Viewer - Top);
	SIMTEST_NEAR((Home.Root - Top).Length(), 0.0, 1e-9, "home: its ring on the tube's mouth");
	SIMTEST_NEAR(Home.Along.Dot(Up), 1.0, 1e-9, "home: straight down its tube");
	const DipPose Pulled = PoseAt(Dip::PullShare, Top, Up, Viewer - Top);
	const V3 FootPulled = Pulled.Root - Pulled.Along * Dip::Length;
	SIMTEST_NEAR(FootPulled.z - Top.z, Dip::Clear, 1e-6, "pulled straight up until its foot clears the tube");
	SIMTEST_NEAR(Pulled.Along.Dot(Up), 1.0, 1e-9, "still upright while it comes out");
	const DipPose Held = PoseAt(1, Top, Up, Viewer - Top);
	const V3 Foot = Held.Root - Held.Along * Dip::Length;
	const V3 ToV = (Viewer - Top);
	const V3 ToLevel = V3(ToV.x, ToV.y, 0).Normalized();
	SIMTEST_CHECK(Foot.z > Top.z, "held up, its foot is still above the tube");
	SIMTEST_CHECK(Foot.z < Held.Root.z, "its foot lower than the ring (oil runs down it)");
	SIMTEST_CHECK(std::fabs(Held.Along.Dot(ToLevel)) < 0.05, "side on to the one looking: the whole blade shows");
	SIMTEST_CHECK(Held.Face.Dot(ToLevel) > 0.95, "its flat side faces them");
	SIMTEST_CHECK((Held.Root - Top).Dot(ToLevel) > Dip::Toward * 0.9, "brought toward them");
	SIMTEST_NEAR(Held.Along.Length(), 1.0, 1e-9, "a unit way");
	SIMTEST_NEAR(Held.Face.Dot(Held.Along), 0.0, 1e-9, "the face square to the blade");
	// Any way she stands.
	const V3 Tilted = V3(0.2, 0.1, 1).Normalized();
	const DipPose T = PoseAt(1, Top, Tilted, Viewer - Top);
	SIMTEST_NEAR(T.Face.Dot(T.Along), 0.0, 1e-9, "on a slope too");
	SIMTEST_CHECK((T.Root - T.Along * Dip::Length - Top).Dot(Tilted) > 0.0, "on a slope its foot is out of the tube");
	// A viewer straight over the tube (no level way to them): still a sound pose.
	const DipPose Over = PoseAt(1, Top, Up, V3(0, 0, 1));
	SIMTEST_NEAR(Over.Along.Length(), 1.0, 1e-9, "looked at from straight above");
	return SimTest::Finish("dipstick_test");
}
