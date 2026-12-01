// Her dipstick as drawn (Sim/Fix/Dipstick): drawn out it lifts straight up clear of its tube and goes straight
// back, it looks like a real one, and the oil on it is a wet film up to the sump's level against its marks.
#include "simtest.h"
#include "Fix/Dipstick.h"

#include <algorithm>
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

	SIMTEST_CHECK(OilOpacity(0.0) < 0.7 && OilOpacity(1.0) > 0.9 && OilOpacity(0.5) > OilOpacity(0.0), "fresh oil is see-through, old oil hides the steel");

	SIMTEST_SECTION("Drawn out it lifts straight up out of its tube, and goes straight back in");
	// (0.9.0, the person: "they seem to go diagonal once pulled out. Just have them lift vertically and then go
	// back in.")
	double Out = 0;
	for (int i = 0; i < 7; i++) Out = StepOut(Out, true, 0.1);
	SIMTEST_NEAR(Out, 1.0, 1e-9, "all the way out in 0.7 s");
	const V3 Top(100, 50, 150), Up(0, 0, 1), Viewer(100, -100, 170);
	const V3 ToLevel = V3(Viewer.x - Top.x, Viewer.y - Top.y, 0).Normalized();
	const DipPose Home = PoseAt(0, Top, Up, Viewer - Top);
	SIMTEST_NEAR((Home.Root - Top).Length(), 0.0, 1e-9, "home: its ring on the tube's mouth");
	bool bUpright = true, bOverTube = true, bRising = true, bFacing = true;
	double Was = -1;
	for (int i = 0; i <= 20; ++i)
	{
		const DipPose P = PoseAt(i / 20.0, Top, Up, Viewer - Top);
		bUpright = bUpright && P.Along.Dot(Up) > 1.0 - 1e-12;
		const V3 Off = P.Root - Top;
		bOverTube = bOverTube && std::hypot(Off.x, Off.y) < 1e-9;
		bRising = bRising && Off.z >= Was - 1e-12;
		Was = Off.z;
		bFacing = bFacing && P.Face.Dot(ToLevel) > 0.999 && std::fabs(P.Face.Dot(P.Along)) < 1e-9;
	}
	SIMTEST_CHECK(bUpright, "upright the whole way: never diagonal");
	SIMTEST_CHECK(bOverTube, "straight over its tube the whole way");
	SIMTEST_CHECK(bRising, "it only rises as it comes out");
	SIMTEST_CHECK(bFacing, "its flat side to the one looking");
	const DipPose Pulled = PoseAt(1, Top, Up, Viewer - Top);
	SIMTEST_NEAR((Pulled.Root - Pulled.Along * Dip::Length).z - Top.z, Dip::Clear, 1e-6, "out: its tip just clear of the tube, the wet end in sight");
	// Put back: the same way down, home in the time it took to come out.
	for (int i = 0; i < 7; i++) Out = StepOut(Out, false, 0.1);
	SIMTEST_NEAR(Out, 0.0, 1e-9, "put back, it's home in 0.7 s");
	SIMTEST_NEAR((PoseAt(Out, Top, Up, Viewer - Top).Root - Top).Length(), 0.0, 1e-9, "back in its tube, the ring on its mouth");
	// Put back by looking at it: drawn out, a look at its blade or its ring finds it, not only its tube.
	{
		double At = 0;
		const V3 Eye(100, -60, 190);
		auto Look = [&](const V3& P) { return (P - Eye).Normalized(); };
		const V3 RingNow = Top + Up * (OutHeight() + Dip::RingLift + Dip::RingBig);
		const V3 BladeNow = Top + Up * (OutHeight() - Dip::Length * 0.5);
		SIMTEST_CHECK(AimsAt(Eye, Look(RingNow), Top, Up, 1.0, 7.0, 2.0, At) && std::fabs(At - (RingNow - Eye).Length()) < 3.0, "out: a look at its ring is at it");
		SIMTEST_CHECK(AimsAt(Eye, Look(BladeNow), Top, Up, 1.0, 7.0, 2.0, At), "out: a look at its blade is at it");
		SIMTEST_CHECK(AimsAt(Eye, Look(Top), Top, Up, 1.0, 7.0, 2.0, At), "out: a look at its tube still is");
		SIMTEST_CHECK(!AimsAt(Eye, Look(Top + V3(60, 0, 0)), Top, Up, 1.0, 7.0, 2.0, At), "a look well away from it isn't");
		SIMTEST_CHECK(!AimsAt(Eye, Look(RingNow) * -1.0, Top, Up, 1.0, 7.0, 2.0, At), "nor one away behind");
		SIMTEST_CHECK(!AimsAt(Eye, Look(RingNow), Top, Up, 0.0, 7.0, 2.0, At), "home, its ring is down on its tube: a look where it was out isn't at it");
	}
	// Any way she stands.
	const V3 Tilted = V3(0.2, 0.1, 1).Normalized();
	const DipPose T = PoseAt(1, Top, Tilted, Viewer - Top);
	SIMTEST_NEAR(T.Along.Dot(Tilted), 1.0, 1e-9, "on a slope it comes out along her up");
	SIMTEST_NEAR(T.Face.Dot(T.Along), 0.0, 1e-9, "the face square to the blade");
	const DipPose Over = PoseAt(1, Top, Up, V3(0, 0, 1));
	SIMTEST_NEAR(Over.Face.Length(), 1.0, 1e-9, "looked at from straight above: still a sound pose");

	SIMTEST_SECTION("It looks like a real one: a thin steel blade, a yellow collar and ring");
	DeadIronFluid::Geo Steel, Marks, Handle;
	StickShape(Steel, Marks, Handle);
	auto Box = [](const DeadIronFluid::Geo& G, V3& Lo, V3& Hi) {
		Lo = V3(1e9, 1e9, 1e9);
		Hi = V3(-1e9, -1e9, -1e9);
		for (const auto& P : G.P)
		{
			Lo = V3(std::min(Lo.x, P.X), std::min(Lo.y, P.Y), std::min(Lo.z, P.Z));
			Hi = V3(std::max(Hi.x, P.X), std::max(Hi.y, P.Y), std::max(Hi.z, P.Z));
		}
	};
	V3 SLo, SHi, MLo, MHi, HLo, HHi;
	Box(Steel, SLo, SHi);
	Box(Marks, MLo, MHi);
	Box(Handle, HLo, HHi);
	SIMTEST_CHECK(!Steel.Empty() && !Marks.Empty() && !Handle.Empty(), "a blade, its marks and its handle");
	SIMTEST_NEAR(SLo.z, -Dip::Length, 1e-9, "the blade runs down to its tip");
	SIMTEST_CHECK(SHi.x - SLo.x < 0.6 && SHi.y - SLo.y < 0.15, "a thin strip, not a bar (0.9.0's was 1 cm wide)");
	SIMTEST_CHECK(SHi.z < HLo.z + 0.5, "the blade ends inside the collar");
	SIMTEST_CHECK(MLo.z > -Dip::Length + Dip::Low - 0.2 && MHi.z < -Dip::Length + Dip::Full + 0.2, "its marks are between LOW and FULL");
	SIMTEST_CHECK(MHi.x > SHi.x && MHi.x < SHi.x + 0.05, "its marks stand a hair proud of the blade (no faces lie together)");
	SIMTEST_CHECK(HHi.z > Dip::RingBig * 2 && HHi.z < Dip::RingBig * 2 + Dip::RingLift + Dip::RingSmall + 0.01, "the ring stands on the collar");
	SIMTEST_CHECK(HHi.x - HLo.x > 3.0 && HHi.y - HLo.y < 2.0, "the ring is in the blade's plane, to put a finger through");
	SIMTEST_CHECK(HLo.z < -2.0, "the collar's taper runs down onto the blade");
	// One head only (0.9.0: "The scout has two head to the dipstick!"): its own model's head is gone from every
	// kind (Tools/vehicles/baked_parts.py --check, in CI), and this is the only ring drawn.
	int Rings = 0;
	for (size_t i = 0; i < Handle.P.size(); ++i) Rings += Handle.P[i].Z > Dip::RingBig * 2 + Dip::RingSmall * 0.9 ? 1 : 0;
	SIMTEST_CHECK(Rings > 0, "its one ring");

	SIMTEST_SECTION("The oil on it is a wet film with a drop at the tip, up to the level");
	DeadIronFluid::Geo Oil, Dry;
	OilShape(WetLength(0.0), Dry);
	SIMTEST_CHECK(Dry.Empty(), "a dry stick has no oil on it");
	OilShape(WetLength(1.0), Oil);
	V3 OLo, OHi;
	Box(Oil, OLo, OHi);
	SIMTEST_CHECK(!Oil.Empty(), "full oil: a film");
	SIMTEST_NEAR(OHi.z, -Dip::Length + Dip::Full, 1e-6, "it reaches the FULL mark");
	SIMTEST_CHECK(OLo.z < -Dip::Length - 0.2, "a drop hangs under the tip");
	// Round the blade everywhere it covers: never inside the steel, never on it.
	bool bOver = true;
	for (size_t i = 0; i < Oil.P.size(); ++i)
	{
		const auto& P = Oil.P[i];
		if (P.Z < -Dip::Length + Dip::TipLength || std::hypot(P.X, P.Y) < 1e-9) continue; // (over the full blade: above its point)
		const double A = Dip::BladeWide * 0.5, B = Dip::BladeThick * 0.5;
		bOver = bOver && (P.X * P.X) / (A * A) + (P.Y * P.Y) / (B * B) > 1.0 + 1e-6;
	}
	SIMTEST_CHECK(bOver, "the film lies over the steel, never on it or in it");
	DeadIronFluid::Geo Half;
	OilShape(WetLength(0.5), Half);
	V3 HfLo, HfHi;
	Box(Half, HfLo, HfHi);
	SIMTEST_NEAR(HfHi.z, -Dip::Length + Dip::Full * 0.5, 1e-6, "half full: half way up");
	return SimTest::Finish("dipstick_test");
}
