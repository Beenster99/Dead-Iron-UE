// Pushing a vehicle by hand (Sim/Push, Docs/Push.md): a Scout pushed by one person over a shed's floor
// rolls off at a walk; with her handbrake on she doesn't; on soft grass she hardly goes; a Ranger wants
// two of them and goes with two; the Colossus goes with two; the Thane and a trailer never.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Push/Push.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

using namespace DeadIronSim;
using namespace DeadIronPush;

namespace
{
struct Flat : ITerrain
{
	double Soft = 0;
	int Kind = SurfaceHard;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return Kind; }
};

struct Kind
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
};

bool LoadKind(const char* Id, const SimWorld& W, Kind& K)
{
	std::string Err;
	if (!VehicleSpec::LoadFile(std::string("Data/Sim/Vehicles/") + Id + ".json", K.Spec, &Err))
	{
		std::printf("  %s: %s\n", Id, Err.c_str());
		return false;
	}
	K.Sim = std::make_unique<TruckSim>(K.Spec, W);
	return true;
}

double Flat2(const V3& V) { return std::sqrt(V.x * V.x + V.z * V.z); }

struct Run
{
	double Moved = 0, Top = 0;
	EWhy Why = EWhy::Ok;
};

// She stands a while to settle, her handbrake as asked and neutral, then N people push her from behind
// (her tail, at their hands' height) for Secs, as the host's 60 Hz loop of four small steps does.
Run Push(const Kind& K, const ITerrain& G, bool bHandbrake, int People, EPlace Place, double Secs, int Gear = 0)
{
	TruckState S = K.Sim->NewTruck("t", 0, 0, 0, G);
	const double Dt = 1.0 / 240.0;
	for (int i = 0; i < 240 * 2; i++) K.Sim->Step(S, Dt, G);
	S.Handbrake = bHandbrake;
	if (S.HandPull >= 0) S.HandPull = bHandbrake ? 1 : 0;
	S.Gear = Gear;
	const V3 Start = S.Pos;
	Run R;
	for (int i = 0; i < int(Secs * 240); i++)
	{
		const V3 Fwd = V3(0, 0, -1).Rotated(S.Rot);
		const V3 Right = V3(1, 0, 0).Rotated(S.Rot);
		std::vector<Pusher> Ps;
		for (int p = 0; p < People; p++)
		{
			const double Side = People > 1 ? (p ? 0.5 : -0.5) : 0.0;
			Ps.push_back({S.Pos - Fwd * 2.0 + Right * Side + V3(0, 0.2, 0), Fwd, 1.0});
		}
		S.Pulls.clear();
		R.Why = Forces(S, Ps, Place, S.Pulls);
		K.Sim->Step(S, Dt, G);
		R.Top = std::max(R.Top, Flat2(S.Vel));
	}
	R.Moved = Flat2(S.Pos - Start);
	return R;
}
} // namespace

int main()
{
	std::string Err;
	SimWorld W;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", W, &Err), "the world's numbers load");
	Kind Scout, Wayfarer, Ranger, Colossus, Box;
	SIMTEST_CHECK(LoadKind("scout", W, Scout) && LoadKind("wayfarer", W, Wayfarer) && LoadKind("ranger", W, Ranger) && LoadKind("colossus", W, Colossus) && LoadKind("boxtrailer", W, Box),
		"the kinds load");
	if (!Scout.Sim || !Ranger.Sim || !Colossus.Sim || !Wayfarer.Sim || !Box.Sim) return SimTest::Finish("push_test");

	SIMTEST_SECTION("Who pushes what");
	SIMTEST_CHECK(Needed(Scout.Spec, Scout.Spec.Mass) == 1, "one person pushes a Scout");
	SIMTEST_CHECK(Needed(Wayfarer.Spec, Wayfarer.Spec.Mass) == 1, "one person pushes a Wayfarer");
	SIMTEST_CHECK(Needed(Ranger.Spec, Ranger.Spec.Mass) == 2, "a Ranger wants two");
	SIMTEST_CHECK(Needed(Colossus.Spec, Colossus.Spec.Mass) == 2, "the Colossus wants two");
	SIMTEST_CHECK(Needed(Box.Spec, Box.Spec.Mass) == 0, "a trailer is walked by her drawbar, not pushed");
	{
		VehicleSpec Thane;
		const bool bThane = VehicleSpec::LoadFile("Data/Sim/Vehicles/thane.json", Thane, &Err);
		SIMTEST_CHECK(!bThane || Needed(Thane, Thane.Mass) == 0, "nobody pushes the Thane");
	}
	SIMTEST_CHECK(PlaceShare(EPlace::Shed) > PlaceShare(EPlace::Hard) && PlaceShare(EPlace::Hard) > PlaceShare(EPlace::Field), "the shed's floor is easiest, then hard standing, then the field");

	Flat Floor;
	Flat Grass;
	Grass.Soft = 0.45;
	Grass.Kind = SurfaceGrass;

	SIMTEST_SECTION("A Scout in the shed");
	const Run On = Push(Scout, Floor, true, 1, EPlace::Shed, 6);
	std::printf("  handbrake on: %.3f m (why %d)\n", On.Moved, int(On.Why));
	SIMTEST_CHECK(On.Why == EWhy::Handbrake && On.Moved < 0.05, "her handbrake on, she doesn't move");
	const Run Off = Push(Scout, Floor, false, 1, EPlace::Shed, 6);
	std::printf("  handbrake off: %.2f m in 6 s, top %.2f m/s\n", Off.Moved, Off.Top);
	SIMTEST_CHECK(Off.Why == EWhy::Ok && Off.Moved > 2.0, "her handbrake off, one person rolls her over 2 m in 6 s");
	SIMTEST_CHECK(Off.Top < Pace + 0.15, "never faster than a walk");
	const Run Long = Push(Scout, Floor, false, 1, EPlace::Shed, 20);
	std::printf("  20 s: %.2f m, top %.2f m/s\n", Long.Moved, Long.Top);
	SIMTEST_CHECK(Long.Top < Pace + 0.15, "pushed a long way, still at a walk");
	const Run InGear = Push(Scout, Floor, false, 1, EPlace::Shed, 6, 1);
	std::printf("  in first gear, engine stopped: %.2f m\n", InGear.Moved);
	SIMTEST_CHECK(InGear.Moved < Off.Moved, "in gear she goes harder than in neutral");
	const Run Way = Push(Wayfarer, Floor, false, 1, EPlace::Shed, 6);
	std::printf("  Wayfarer: %.2f m\n", Way.Moved);
	SIMTEST_CHECK(Way.Moved > 1.5, "one person rolls a Wayfarer too");

	SIMTEST_SECTION("Out in the field");
	const Run Hard = Push(Scout, Floor, false, 1, EPlace::Hard, 6);
	const Run Field = Push(Scout, Grass, false, 1, EPlace::Field, 6);
	std::printf("  hard standing outside: %.2f m; soft grass: %.2f m\n", Hard.Moved, Field.Moved);
	SIMTEST_CHECK(Hard.Moved < Off.Moved, "outside on hard standing she goes less far than in the shed");
	SIMTEST_CHECK(Field.Moved < 0.5 && Field.Moved < Off.Moved * 0.25, "on soft grass she hardly moves");

	SIMTEST_SECTION("A Ranger wants two");
	const Run One = Push(Ranger, Floor, false, 1, EPlace::Shed, 6);
	std::printf("  one: %.3f m (why %d)\n", One.Moved, int(One.Why));
	SIMTEST_CHECK(One.Why == EWhy::TooHeavy && One.Moved < 0.05, "one person alone doesn't move her");
	const Run Two = Push(Ranger, Floor, false, 2, EPlace::Shed, 8);
	std::printf("  two: %.2f m in 8 s, top %.2f m/s\n", Two.Moved, Two.Top);
	SIMTEST_CHECK(Two.Why == EWhy::Ok && Two.Moved > 1.5, "two people roll her over 1.5 m in 8 s");
	const Run TwoOn = Push(Ranger, Floor, true, 2, EPlace::Shed, 6);
	SIMTEST_CHECK(TwoOn.Why == EWhy::Handbrake && TwoOn.Moved < 0.05, "two of them, her handbrake on: she doesn't move");
	const Run Big = Push(Colossus, Floor, false, 2, EPlace::Shed, 10);
	std::printf("  Colossus, two: %.2f m in 10 s\n", Big.Moved);
	SIMTEST_CHECK(Big.Moved > 0.5, "two people move the Colossus on a shed's floor");
	return SimTest::Finish("push_test");
}
