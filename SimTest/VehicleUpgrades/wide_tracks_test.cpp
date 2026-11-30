// Vehicle upgrades stage V5: wide tracks (Docs/VehicleUpgrades.md "Wide tracks"). The row goes on the
// Thane only, at her tracks; it widens her tracks and spreads her weight (Data/Sim/Vehicles/thane.json
// `track`) and comes off again; and on soft ground, driven the same way, she sinks less and presses
// shallower ruts with them than without.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Ground/DigMap.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/VehicleUpgrades.h"

using namespace DeadIronSim;
using namespace DeadIronVehicleUpgrades;

namespace
{
const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};

// Level ground, all of one softness.
class Plain : public ITerrain
{
public:
	double Soft = 0;
	int Surf = SurfaceEarth;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return Surf; }
};

SimWorld World;
const Book* TheBook = nullptr;

struct Rig
{
	Json Tuning;
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
};

std::unique_ptr<Rig> Make(bool bWide, double Scale = 1.0)
{
	auto R = std::make_unique<Rig>();
	std::string Err;
	Json::ParseFile("Data/Sim/Vehicles/thane.json", R->Tuning, &Err);
	if (bWide && !ApplyEdits(R->Tuning, *TheBook->Find("wideTracks"), Scale, &Err)) std::printf("  !! wideTracks: %s\n", Err.c_str());
	R->Spec.FromJson(R->Tuning, &Err);
	R->Sim = std::make_unique<TruckSim>(R->Spec, World);
	return R;
}

struct Run
{
	double Sink = 0, Rut = 0, Went = 0;
};

// Her engine started, then second gear and full throttle for Seconds on soft ground, the dig map on.
Run Drive(Rig& R, double Soft, double Seconds)
{
	Plain G;
	G.Soft = Soft;
	FDigMap Dig;
	TruckState t = R.Sim->NewTruck("t", 0, 0, 0, G);
	const double Z0 = t.Pos.z;
	const int Ticks = int(Seconds * 60);
	Run Out;
	int N = 0;
	for (int Tick = 0; Tick < Ticks + 90; Tick++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && Tick < 90;
		if (Tick >= 90)
		{
			t.Handbrake = false;
			t.Gear = 2;
			t.Throttle = 1;
		}
		for (int k = 0; k < 4; k++) R.Sim->Step(t, 1.0 / 240, G, &Dig);
		if (Tick >= Ticks / 2 + 90)
			for (const WheelState& w : t.Wheels)
			{
				Out.Sink += w.Sink;
				N++;
			}
	}
	Out.Sink /= std::max(1, N);
	Out.Went = std::fabs(t.Pos.z - Z0);
	// (Her ruts: the deepest pressed under each track along the stretch she drove.)
	const double HalfTrack = R.Spec.Track.HalfTrack;
	for (double Z = -Out.Went * 0.8; Z <= -Out.Went * 0.2; Z += 0.1)
		for (double X : {-HalfTrack, HalfTrack}) Out.Rut = std::max(Out.Rut, Dig.DepthAt(X, Z0 + Z));
	return Out;
}
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	TheBook = &B;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	const Upgrade* U = B.Find("wideTracks");
	SIMTEST_CHECK(U != nullptr, "wide tracks are in the book");
	if (!U) return SimTest::Finish("wide_tracks_test");

	SIMTEST_SECTION("On the Thane only, at her tracks");
	for (const char* K : Kinds)
	{
		Points P;
		if (!P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json")) continue;
		Json Sim;
		const bool bSim = Json::ParseFile(std::string("Data/Sim/Vehicles/") + K + ".json", Sim);
		const FitResult F = Fits(*U, K, P, true, bSim ? &Sim : nullptr);
		if (std::string(K) == "thane")
			SIMTEST_CHECK(F && F.At->Type == "tracks", "the Thane takes them, at her tracks");
		else SIMTEST_CHECK(!F && !F.Why.empty(), (std::string(K) + " is told why not: " + F.Why).c_str());
	}

	SIMTEST_SECTION("Her tracks wider and her weight spread, and back");
	{
		auto Bare = Make(false);
		auto Wide = Make(true);
		auto Half = Make(true, 0.5);
		SIMTEST_NEAR(Wide->Spec.Track.Width, Bare->Spec.Track.Width * 1.4, 1e-9, "her tracks 40 % wider");
		SIMTEST_NEAR(Wide->Spec.Track.Spread, Bare->Spec.Track.Spread * 1.25, 1e-9, "her weight spread a quarter more");
		SIMTEST_CHECK(Wide->Spec.Track.SideMu > Bare->Spec.Track.SideMu, "they grip a little harder sideways");
		SIMTEST_CHECK(Half->Spec.Track.Width > Bare->Spec.Track.Width && Half->Spec.Track.Width < Wide->Spec.Track.Width, "worn half way: half the help");
		SIMTEST_CHECK(Wide->Spec.Track.HalfTrack == Bare->Spec.Track.HalfTrack && Wide->Spec.Track.Stations == Bare->Spec.Track.Stations,
			"her running gear stays where it is");
		Upgrade Bad = *U;
		Bad.Edits = {{"track.stations.0", Edit::EOp::Mul, 2}};
		Json X = Bare->Tuning;
		SIMTEST_CHECK(!ApplyEdits(X, Bad, 1.0, &Err), "her road wheels' places are still not for an upgrade to change");
	}

	SIMTEST_SECTION("On soft ground she sinks less with them");
	{
		auto Bare = Make(false);
		auto Wide = Make(true);
		const Run A = Drive(*Bare, 0.85, 20), W = Drive(*Wide, 0.85, 20);
		std::printf("       bare: sunk %.3f m, ruts %.3f m, %.1f m driven; wide: sunk %.3f m, ruts %.3f m, %.1f m driven\n", A.Sink, A.Rut, A.Went, W.Sink,
			W.Rut, W.Went);
		SIMTEST_CHECK(A.Went > 5 && W.Went > 5, "she drives on both");
		SIMTEST_CHECK(W.Sink < A.Sink * 0.9, "she sinks at least a tenth less");
		SIMTEST_CHECK(W.Rut <= A.Rut + 1e-6, "her ruts are no deeper");
		SIMTEST_CHECK(W.Went > A.Went * 0.95, "and she is not slowed by them");
	}
	return SimTest::Finish("wide_tracks_test");
}
