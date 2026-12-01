// Pushing a vehicle by hand (Sim/Push, Docs/Push.md): a Scout pushed by one person over a shed's floor
// rolls off at a walk; with her handbrake on she doesn't; on the flat yard outside she goes about as well;
// on soft grass she goes a little, slowly; a Ranger wants two of them and goes with two, a little on grass
// too; the Colossus goes with two; the Thane and a trailer never.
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
Run Push(const Kind& K, const ITerrain& G, bool bHandbrake, int People, double Secs, int Gear = 0)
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
		R.Why = Forces(S, Ps, SoftUnder(S), S.Pulls);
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
	SIMTEST_CHECK(PlaceAt(true, 0.5) == EPlace::Shed && PlaceAt(false, 0.0) == EPlace::Yard && PlaceAt(false, 0.1) == EPlace::Yard && PlaceAt(false, 0.45) == EPlace::Soft,
		"the shed's floor, firm ground outside (the yard), soft ground");
	SIMTEST_CHECK(DigIn(0.0) == 1.0 && DigIn(0.45) > DigIn(0.1) && DigIn(2.0) == DigIn(1.0), "they shove harder on softer ground");

	Flat Floor;
	Flat Grass;
	Grass.Soft = 0.45;
	Grass.Kind = SurfaceGrass;

	SIMTEST_SECTION("A Scout in the shed");
	const Run On = Push(Scout, Floor, true, 1, 6);
	std::printf("  handbrake on: %.3f m (why %d)\n", On.Moved, int(On.Why));
	SIMTEST_CHECK(On.Why == EWhy::Handbrake && On.Moved < 0.05, "her handbrake on, she doesn't move");
	const Run Off = Push(Scout, Floor, false, 1, 6);
	std::printf("  handbrake off: %.2f m in 6 s, top %.2f m/s\n", Off.Moved, Off.Top);
	SIMTEST_CHECK(Off.Why == EWhy::Ok && Off.Moved > 2.0, "her handbrake off, one person rolls her over 2 m in 6 s");
	SIMTEST_CHECK(Off.Top < Pace + 0.15, "never faster than a walk");
	const Run Long = Push(Scout, Floor, false, 1, 20);
	std::printf("  20 s: %.2f m, top %.2f m/s\n", Long.Moved, Long.Top);
	SIMTEST_CHECK(Long.Top < Pace + 0.15, "pushed a long way, still at a walk");
	const Run InGear = Push(Scout, Floor, false, 1, 6, 1);
	std::printf("  in first gear, engine stopped: %.2f m\n", InGear.Moved);
	SIMTEST_CHECK(InGear.Moved < Off.Moved, "in gear she goes harder than in neutral");
	const Run Way = Push(Wayfarer, Floor, false, 1, 6);
	std::printf("  Wayfarer: %.2f m\n", Way.Moved);
	SIMTEST_CHECK(Way.Moved > 1.5, "one person rolls a Wayfarer too");

	SIMTEST_SECTION("Out in the yard and on soft ground");
	Flat Yard;          // the flat yard outside the shed: firm, a little give in it
	Yard.Soft = 0.1;
	Yard.Kind = SurfaceGravel;
	Flat Bog;
	Bog.Soft = 0.7;
	const Run InYard = Push(Scout, Yard, false, 1, 6);
	const Run OnHard = Push(Scout, Floor, false, 1, 6);
	const Run Soft = Push(Scout, Grass, false, 1, 6);
	const Run Deep = Push(Scout, Bog, false, 1, 6);
	std::printf("  hard standing outside: %.2f m; the yard: %.2f m; soft grass: %.2f m, top %.2f m/s; a bog: %.2f m\n", OnHard.Moved, InYard.Moved, Soft.Moved, Soft.Top, Deep.Moved);
	SIMTEST_CHECK(OnHard.Moved > Off.Moved * 0.9, "on hard standing outside she goes as in the shed");
	SIMTEST_CHECK(InYard.Moved > 1.5 && InYard.Moved > Off.Moved * 0.5, "on the flat yard one person rolls her over 1.5 m in 6 s");
	SIMTEST_CHECK(Soft.Why == EWhy::Ok && Soft.Moved > 0.3, "on soft grass she still goes a little (over 0.3 m in 6 s)");
	SIMTEST_CHECK(Soft.Moved < InYard.Moved * 0.5 && Soft.Top < 0.5, "on soft grass far slower than on the yard");
	SIMTEST_CHECK(Deep.Moved < Soft.Moved, "in a bog less again");

	SIMTEST_SECTION("A Ranger wants two");
	const Run One = Push(Ranger, Floor, false, 1, 6);
	std::printf("  one: %.3f m (why %d)\n", One.Moved, int(One.Why));
	SIMTEST_CHECK(One.Why == EWhy::TooHeavy && One.Moved < 0.05, "one person alone doesn't move her");
	const Run Two = Push(Ranger, Floor, false, 2, 8);
	std::printf("  two: %.2f m in 8 s, top %.2f m/s\n", Two.Moved, Two.Top);
	SIMTEST_CHECK(Two.Why == EWhy::Ok && Two.Moved > 1.5, "two people roll her over 1.5 m in 8 s");
	const Run TwoOn = Push(Ranger, Floor, true, 2, 6);
	SIMTEST_CHECK(TwoOn.Why == EWhy::Handbrake && TwoOn.Moved < 0.05, "two of them, her handbrake on: she doesn't move");
	const Run TwoYard = Push(Ranger, Yard, false, 2, 8);
	const Run TwoSoft = Push(Ranger, Grass, false, 2, 8);
	std::printf("  two, the yard: %.2f m; soft grass: %.2f m\n", TwoYard.Moved, TwoSoft.Moved);
	SIMTEST_CHECK(TwoYard.Moved > 1.5, "two people roll her across the yard");
	SIMTEST_CHECK(TwoSoft.Moved > 0.15 && TwoSoft.Moved < TwoYard.Moved * 0.5, "on soft grass two of them move her a little");
	const Run OneSoft = Push(Ranger, Grass, false, 1, 6);
	SIMTEST_CHECK(OneSoft.Why == EWhy::TooHeavy && OneSoft.Moved < 0.05, "one alone on grass doesn't move her");
	const Run Big = Push(Colossus, Floor, false, 2, 10);
	std::printf("  Colossus, two: %.2f m in 10 s\n", Big.Moved);
	SIMTEST_CHECK(Big.Moved > 0.5, "two people move the Colossus on a shed's floor");
	return SimTest::Finish("push_test");
}
