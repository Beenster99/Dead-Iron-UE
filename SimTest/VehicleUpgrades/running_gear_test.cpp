// Vehicle upgrades stage V1, wheels and running gear (Docs/VehicleUpgrades.md): each tyre type against
// her own tyres on tarmac, in mud and up a hill; twin rears in soft ground; a lifted truck over a rock
// the standard one grounds on; the front locker, crawler box, overdrive, brake servo, exhaust brake and
// heavy springs each doing what they say; one set of tyres (one of a slot) on her at a time; and one
// that would only set what she has already refused. Driven on flat made-up ground (Plain, below) so
// that only the upgrade differs between two runs.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSim;
using namespace DeadIronVehicleUpgrades;

static bool Verbose = false;

// Level ground of one softness and surface; optionally a slope rising ahead of her (she faces -z) from
// SlopeFrom, and a rock (a block RockH high) between her wheels.
class Plain : public ITerrain
{
public:
	double Soft = 0;
	int Surf = SurfaceHard;
	double Slope = 0, SlopeFrom = -1e9;
	double RockH = 0, RockX = 0.35, RockZ0 = 0, RockZ1 = 0;
	double Height(double X, double Z) const override
	{
		double H = Z < SlopeFrom ? (SlopeFrom - Z) * Slope : 0;
		if (RockH > 0 && std::fabs(X) < RockX && Z > RockZ0 && Z < RockZ1) H += RockH;
		return H;
	}
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return Surf; }
};

// A kind with some upgrades on her: her tuning with their edits, her spec and her own sim.
struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
};

static const Book* TheBook = nullptr;
static SimWorld World;

static std::unique_ptr<Rig> Make(const std::string& Kind, const std::vector<std::string>& On)
{
	Json J;
	std::string Err;
	Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", J, &Err);
	for (const std::string& Id : On)
	{
		const Upgrade* U = TheBook->Find(Id);
		if (!U || !ApplyEdits(J, *U, 1.0, &Err)) std::printf("  !! %s: %s\n", Id.c_str(), Err.c_str());
	}
	auto R = std::make_unique<Rig>();
	R->Spec.FromJson(J, &Err);
	R->Sim = std::make_unique<TruckSim>(R->Spec, World);
	return R;
}

// Her engine started (first 1.5 s), then `Control` each 60 Hz tick from then on, for `Seconds`.
template <typename F>
static TruckState Run(const Rig& R, const ITerrain& G, double Seconds, F Control, double Z = 0)
{
	TruckState t = R.Sim->NewTruck("t", 0, Z, 0, G);
	const int Ticks = int(Seconds * 60);
	for (int Tick = 0; Tick < Ticks + 90; Tick++)
	{
		t.Master = true;
		t.Starter = !t.Engine.Running && Tick < 90;
		if (Tick >= 90) Control(t, Tick - 90);
		for (int k = 0; k < 4; k++) R.Sim->Step(t, 1.0 / 240, G);
	}
	return t;
}

// Away in four-wheel drive, `Range`, gear `Gear`, full throttle, straight ahead: how far forward she got (m).
static double Away(const Rig& R, const ITerrain& G, double Seconds, int Gear, int Range, TruckState* Out = nullptr)
{
	TruckState t = Run(R, G, Seconds, [&](TruckState& s, int) {
		s.Handbrake = false;
		s.FourWD = true;
		s.Range = Range;
		s.Gear = Gear;
		s.Throttle = 1;
	});
	if (Out) *Out = t;
	return -t.Pos.z;
}

// From `Speed` m/s rolling, out of gear, her foot brake hard on: how far she goes before she stops (m).
static double Stopping(const Rig& R, const ITerrain& G, double Speed)
{
	TruckState t = R.Sim->NewTruck("b", 0, 0, 0, G);
	t.Handbrake = false;
	for (int k = 0; k < 240; k++) R.Sim->Step(t, 1.0 / 240, G);   // (settled on her springs)
	t.Vel = V3(0, 0, -Speed);
	for (WheelState& w : t.Wheels) w.Omega = Speed / R.Spec.Wheel.Radius;
	const double Z0 = t.Pos.z;
	for (int Tick = 0; Tick < 60 * 20 && (Tick < 10 || std::fabs(t.Speed) > 0.05); Tick++)
	{
		t.Brake = 1;
		for (int k = 0; k < 4; k++) R.Sim->Step(t, 1.0 / 240, G);
	}
	return Z0 - t.Pos.z;
}

int main(int argc, char** argv)
{
	Verbose = argc > 1 && std::string(argv[1]) == "-v";
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	TheBook = &B;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");

	SIMTEST_SECTION("Stage V1's upgrades are in the book");
	const char* V1[] = {"helperSprings", "roadTyres", "allTerrainTyres", "mudTyres", "tyreChains", "twinRears", "frontLocker", "crawlerBox", "overdrive",
		"liftBlocks", "heavySprings", "brakeServo", "exhaustBrake"};
	for (const char* Id : V1)
	{
		const Upgrade* U = B.Find(Id);
		SIMTEST_CHECK(U && U->Family == "running", (std::string(Id) + ": in the wheels and running gear family").c_str());
		if (!U) continue;
		Points P;
		P.LoadFile("Data/Vehicles/ranger/points.json");
		Json Sim;
		Json::ParseFile("Data/Sim/Vehicles/ranger.json", Sim);
		SIMTEST_CHECK(bool(Fits(*U, "ranger", P, true, &Sim)), (std::string(Id) + ": a Ranger takes it").c_str());
	}
	{
		const char* Tyres[] = {"roadTyres", "allTerrainTyres", "mudTyres"};
		for (const char* Id : Tyres) SIMTEST_CHECK(B.Find(Id)->Slot == "tyres", (std::string(Id) + ": one set of tyres at a time").c_str());
		SIMTEST_CHECK(B.Find("tyreChains")->Slot == "chains", "chains go over any tyres");
		SIMTEST_CHECK(B.Find("helperSprings")->Slot == "springs" && B.Find("heavySprings")->Slot == "springs", "helper springs or heavy springs, not both");
	}

	SIMTEST_SECTION("Riding her wheels: a tread on each, the place's own on the first");
	{
		Json V;
		Json::ParseFile("Data/Vehicles/ranger/vehicle.json", V);
		int Riders = 0, Wheels = 0;
		if (const Json* Ps = V.Get("parts"))
			for (const Json& P : Ps->A)
			{
				if (P.Str("upgrade") != "mudTyres") continue;
				const Json* On = P.Get("onWheels");
				Riders = On ? int(On->Size()) : 0;
				SIMTEST_CHECK(On && On->A[0].Str("mesh") == "upg_mudTyres", "the place's own mesh rides her first wheel");
				SIMTEST_CHECK(P.Get("on") && P.Get("on")->Size() == 0, "not hung on her wheels: a wheel comes off with its tread");
			}
		if (const Json* Ps = V.Get("parts"))
			for (const Json& P : Ps->A) Wheels += P.Get("wheel") && P.Get("wheel")->IsNumber() ? 1 : 0;
		SIMTEST_CHECK(Riders == Wheels && Wheels == 4, "mud tyres ride all four of a Ranger's wheels");
	}

	SIMTEST_SECTION("One of a slot at a time (the workshop's rules)");
	{
		using namespace DeadIronWorkshop;
		Register R;
		R.LoadFile("Data/Vehicles/ranger/vehicle.json");
		Teardown T;
		T.Start(R, 0.5);
		SIMTEST_CHECK(T.Fit("ranger", "upg_mudTyres") == ERefusal::None, "mud tyres go on");
		SIMTEST_CHECK(T.CanFit("ranger", "upg_roadTyres") == ERefusal::SlotTaken, "road tyres refused while the mud tyres are on");
		SIMTEST_CHECK(T.CanFit("ranger", "upg_tyreChains") == ERefusal::None, "chains go over them");
		SIMTEST_CHECK(T.Fit("ranger", "upg_helperSprings") == ERefusal::None && T.CanFit("ranger", "upg_heavySprings") == ERefusal::SlotTaken,
			"heavy springs refused over helper springs");
		SIMTEST_CHECK(T.CanTakeOff("wheel0") != ERefusal::MountsGone, "her wheel isn't held on by her tyres' tread");
	}

	SIMTEST_SECTION("Refused where it would do nothing, or is too much for her");
	{
		Points Scout, Wayfarer;
		Scout.LoadFile("Data/Vehicles/scout/points.json");
		Wayfarer.LoadFile("Data/Vehicles/wayfarer/points.json");
		Json S, W;
		Json::ParseFile("Data/Sim/Vehicles/scout.json", S);
		Json::ParseFile("Data/Sim/Vehicles/wayfarer.json", W);
		const FitResult F = Fits(*B.Find("frontLocker"), "scout", Scout, true, &S);
		SIMTEST_CHECK(!F && F.Why == "she has that already", ("a Scout's lock is both ends already: \"" + F.Why + "\"").c_str());
		SIMTEST_CHECK(bool(Fits(*B.Find("frontLocker"), "wayfarer", Wayfarer, true, &W)), "a Wayfarer's isn't: she takes the locker");
		const FitResult T = Fits(*B.Find("twinRears"), "scout", Scout, true, &S);
		SIMTEST_CHECK(!T && T.Why.find("too heavy for her rear wheels") == 0, ("twin rears are too heavy for a Scout: \"" + T.Why + "\"").c_str());
	}

	const auto Plainest = Make("ranger", {});
	const auto Road = Make("ranger", {"roadTyres"}), AllT = Make("ranger", {"allTerrainTyres"}), Mud = Make("ranger", {"mudTyres"}), Chains = Make("ranger", {"tyreChains"});

	SIMTEST_SECTION("Tyres in mud (a bog of bare earth, rising 15 in 100): four-wheel drive, low third, full throttle, 15 s");
	{
		Plain G;
		G.Soft = 0.9;
		G.Surf = SurfaceEarth;
		G.Slope = 0.15;
		G.SlopeFrom = -4;
		const double D0 = Away(*Plainest, G, 15, 3, 0), DR = Away(*Road, G, 15, 3, 0), DA = Away(*AllT, G, 15, 3, 0), DM = Away(*Mud, G, 15, 3, 0), DC = Away(*Chains, G, 15, 3, 0);
		if (Verbose) std::printf("  her own %.2f m, road %.2f, all-terrain %.2f, mud %.2f, chains %.2f\n", D0, DR, DA, DM, DC);
		SIMTEST_CHECK(DM > D0 * 2, "mud tyres get much further than her own");
		SIMTEST_CHECK(DA > D0 * 1.2 && DA < DM, "all-terrain tyres between her own and mud tyres");
		SIMTEST_CHECK(DR < D0 * 0.5, "road tyres bog down");
		SIMTEST_CHECK(DC > D0 * 2, "chains get much further than her own");
	}

	SIMTEST_SECTION("Tyres on a tarmac hill (7 in 10): four-wheel drive, low first, full throttle, 25 s");
	{
		Plain G;
		G.Slope = 0.7;
		G.SlopeFrom = -6;
		auto Up = [&](const Rig& R) { return Away(R, G, 25, 1, 0) - 6; };
		const double U0 = Up(*Plainest), UR = Up(*Road), UA = Up(*AllT), UM = Up(*Mud), UC = Up(*Chains);
		if (Verbose) std::printf("  up the hill: her own %.2f m, road %.2f, all-terrain %.2f, mud %.2f, chains %.2f\n", U0, UR, UA, UM, UC);
		SIMTEST_CHECK(U0 > 10, "her own tyres climb it");
		SIMTEST_CHECK(UR > 10, "road tyres climb it");
		SIMTEST_CHECK(UM < 3, "mud tyres spin on it");
		SIMTEST_CHECK(UC < 3, "chains skate on it");
	}

	SIMTEST_SECTION("Tyres on flat tarmac: stopping from 12 m/s, with a brake servo so the tyres are what stops her");
	{
		Plain G;
		const auto Servo = Make("ranger", {"brakeServo"}), ServoRoad = Make("ranger", {"brakeServo", "roadTyres"}), ServoMud = Make("ranger", {"brakeServo", "mudTyres"}),
				   ServoChains = Make("ranger", {"brakeServo", "tyreChains"});
		const double S0 = Stopping(*Plainest, G, 12), SS = Stopping(*Servo, G, 12), SR = Stopping(*ServoRoad, G, 12), SM = Stopping(*ServoMud, G, 12), SC = Stopping(*ServoChains, G, 12);
		if (Verbose) std::printf("  stopping: her own %.2f m; with a servo %.2f, and road tyres %.2f, mud tyres %.2f, chains %.2f\n", S0, SS, SR, SM, SC);
		SIMTEST_CHECK(SS < S0 * 0.92, "a brake servo stops her shorter");
		SIMTEST_CHECK(SR < SS, "road tyres stop her shorter still on tarmac");
		SIMTEST_CHECK(SM > SS, "mud tyres stop her longer on tarmac");
		SIMTEST_CHECK(SC > SM, "chains longest");
		// (Rolling, chains take more pushing: on tarmac, coasting out of gear from 12 m/s for 10 s.)
		auto Coast = [&](const Rig& R) {
			TruckState t = R.Sim->NewTruck("c", 0, 0, 0, G);
			t.Handbrake = false;
			for (int k = 0; k < 240; k++) R.Sim->Step(t, 1.0 / 240, G);
			t.Vel = V3(0, 0, -12);
			for (WheelState& w : t.Wheels) w.Omega = 12 / R.Spec.Wheel.Radius;
			for (int k = 0; k < 2400; k++) R.Sim->Step(t, 1.0 / 240, G);
			return t.Speed;
		};
		const double C0 = Coast(*Plainest), CR = Coast(*Road), CC = Coast(*Chains);
		if (Verbose) std::printf("  coasting 10 s from 12 m/s: her own %.2f m/s, road tyres %.2f, chains %.2f\n", C0, CR, CC);
		SIMTEST_CHECK(CR > C0 && CC < C0, "road tyres roll freer, chains drag");
	}

	SIMTEST_SECTION("Twin rear wheels in soft ground (a bog): four-wheel drive, low second, 15 s");
	{
		Plain G;
		G.Soft = 0.85;
		G.Surf = SurfaceEarth;
		const auto Twins = Make("ranger", {"twinRears"});
		TruckState A, Bt;
		const double D0 = Away(*Plainest, G, 15, 2, 0, &A), DT = Away(*Twins, G, 15, 2, 0, &Bt);
		const double Sink0 = (A.Wheels[2].Sink + A.Wheels[3].Sink) / 2, SinkT = (Bt.Wheels[2].Sink + Bt.Wheels[3].Sink) / 2;
		if (Verbose) std::printf("  her own %.2f m, rears sunk %.3f m; twins %.2f m, sunk %.3f m\n", D0, Sink0, DT, SinkT);
		SIMTEST_CHECK(SinkT < Sink0, "her rear wheels sink less");
		SIMTEST_CHECK(DT > D0, "and she gets further");
	}

	SIMTEST_SECTION("Lift blocks: over a rock 42 cm high between her wheels, low first, 25 s");
	{
		Plain G;
		G.RockH = 0.42;
		G.RockZ0 = -9;
		G.RockZ1 = -7;
		const auto Lifted = Make("ranger", {"liftBlocks"});
		auto Over = [&](const Rig& R, bool& Grounded) {
			Grounded = false;
			const size_t Nb = R.Sim->Kit().BodyPoints.size();
			TruckState t = Run(R, G, 25, [&](TruckState& s, int) {
				s.Handbrake = false;
				s.FourWD = true;
				s.Range = 0;
				s.Gear = 1;
				s.Throttle = 0.6;
				for (size_t i = 0; i < Nb && i < s.Scrape.size(); i++) Grounded = Grounded || s.Scrape[i].Set;
			});
			return -t.Pos.z;
		};
		bool G0 = false, GL = false;
		const double D0 = Over(*Plainest, G0), DL = Over(*Lifted, GL);
		TruckState Still0 = Run(*Plainest, Plain(), 3, [](TruckState&, int) {}), StillL = Run(*Lifted, Plain(), 3, [](TruckState&, int) {});
		if (Verbose) std::printf("  her own: %s, %.2f m; lifted: %s, %.2f m; standing %.3f m -> %.3f m\n", G0 ? "grounded" : "clear", D0, GL ? "grounded" : "clear", DL, Still0.Pos.y, StillL.Pos.y);
		SIMTEST_NEAR(StillL.Pos.y - Still0.Pos.y, 0.08, 0.01, "standing, she is 8 cm higher");
		SIMTEST_CHECK(G0, "her own: her underside grounds on the rock");
		SIMTEST_CHECK(!GL && DL > 10, "lifted, she clears it and drives on over");
	}

	SIMTEST_SECTION("Front locker: her diff lock locks her front axle too");
	{
		Plain G;
		const auto Locker = Make("ranger", {"frontLocker"});
		SIMTEST_CHECK(!Plainest->Spec.DiffLockFront && Locker->Spec.DiffLockFront, "her lock is both ends with it");
		auto Turning = [&](const Rig& R) {
			TruckState t = Run(R, G, 6, [](TruckState& s, int) {
				s.Handbrake = false;
				s.FourWD = true;
				s.DiffLock = true;
				s.Range = 0;
				s.Gear = 1;
				s.Throttle = 0.5;
				s.Steer = 1;
			});
			return std::fabs(t.Wheels[0].Omega - t.Wheels[1].Omega);
		};
		const double W0 = Turning(*Plainest), WL = Turning(*Locker);
		if (Verbose) std::printf("  turning locked: front wheels differ by %.3f rad/s, with the locker %.5f\n", W0, WL);
		SIMTEST_CHECK(W0 > 0.05, "her own: the front wheels turn at their own speeds in a bend");
		SIMTEST_CHECK(WL < W0 * 0.1, "with the locker, they turn together (and fight her round)");
	}

	SIMTEST_SECTION("Crawler box and overdrive: her gearing");
	{
		const auto Crawler = Make("ranger", {"crawlerBox"}), Over = Make("ranger", {"overdrive"});
		const int Top = int(Plainest->Spec.Gearbox.Gears.size()) - 2;
		SIMTEST_NEAR(Crawler->Sim->OverallRatio(1, 0) / Plainest->Sim->OverallRatio(1, 0), 1.6, 1e-9, "the crawler box: low range 60 % lower");
		SIMTEST_NEAR(Crawler->Sim->OverallRatio(1, 1), Plainest->Sim->OverallRatio(1, 1), 1e-9, "high range as it was");
		SIMTEST_NEAR(Over->Sim->OverallRatio(Top, 1) / Plainest->Sim->OverallRatio(Top, 1), 0.78, 1e-9, "the overdrive: top gear 22 % taller");
		SIMTEST_NEAR(Over->Sim->OverallRatio(Top - 1, 1), Plainest->Sim->OverallRatio(Top - 1, 1), 1e-9, "the gear below as it was");
		Plain G;
		const double D0 = Away(*Plainest, G, 30, Top, 0), DC = Away(*Crawler, G, 30, Top, 0);
		if (Verbose) std::printf("  30 s in low range top: her own %.1f m, with the crawler box %.1f m\n", D0, DC);
		SIMTEST_CHECK(DC < D0 * 0.75, "with the crawler box, low range is slower");
	}

	SIMTEST_SECTION("Exhaust brake: foot off at speed in third, 5 s");
	{
		Plain G;
		const auto Exhaust = Make("ranger", {"exhaustBrake"});
		auto Slowed = [&](const Rig& R) {
			double At = 0;
			TruckState t = Run(R, G, 20, [&](TruckState& s, int Tick) {
				s.Handbrake = false;
				s.Gear = Tick < 300 ? 2 : 3;
				s.Throttle = Tick < 900 ? 1 : 0;
				if (Tick == 900) At = s.Speed;
				if (Tick >= 1200) s.Throttle = 0;
			});
			(void)t;
			return At;
		};
		auto After = [&](const Rig& R) {
			TruckState t = Run(R, G, 20, [&](TruckState& s, int Tick) {
				s.Handbrake = false;
				s.Gear = Tick < 300 ? 2 : 3;
				s.Throttle = Tick < 900 ? 1 : 0;
			});
			return t.Speed;
		};
		const double V0 = Slowed(*Plainest), VE = Slowed(*Exhaust);
		const double A0 = After(*Plainest), AE = After(*Exhaust);
		if (Verbose) std::printf("  at lift-off %.2f / %.2f m/s; 5 s on, her own %.2f m/s, with the exhaust brake %.2f\n", V0, VE, A0, AE);
		SIMTEST_NEAR(V0, VE, 0.05, "the same until her foot comes off");
		SIMTEST_CHECK(AE < A0 - 0.3, "then the exhaust brake slows her more");
		// (At idle it does nothing: standing in neutral, her revs as they were.)
		TruckState I0 = Run(*Plainest, G, 5, [](TruckState&, int) {}), IE = Run(*Exhaust, G, 5, [](TruckState&, int) {});
		SIMTEST_NEAR(IE.Engine.Rpm, I0.Engine.Rpm, 15, "idling, it does nothing");
	}

	SIMTEST_SECTION("Heavy-duty springs");
	{
		const auto Heavy = Make("ranger", {"heavySprings"});
		SIMTEST_NEAR(Heavy->Spec.Suspension.Front.Stiffness / Plainest->Spec.Suspension.Front.Stiffness, 1.45, 1e-9, "front springs 45 % stiffer");
		SIMTEST_NEAR(Heavy->Spec.Suspension.Rear.Stiffness / Plainest->Spec.Suspension.Rear.Stiffness, 1.45, 1e-9, "rear springs 45 % stiffer");
		// Three tonnes on her bed: she settles less. (Empty, both stand at her own height: her springs'
		// mounts are set for it.)
		Plain G;
		auto Sag = [&](const Rig& R) {
			TruckState Empty = Run(R, G, 4, [](TruckState&, int) {});
			TruckState Laden = Run(R, G, 4, [](TruckState& s, int) {
				s.Cargo = 3000;
				s.CargoAt = V3(0, 1.5, 1.6);
			});
			// (Her springs' own closing under it, the rear pair's: her tyres give the same on either.)
			return (Empty.Wheels[2].Length + Empty.Wheels[3].Length - Laden.Wheels[2].Length - Laden.Wheels[3].Length) / 2;
		};
		const double S0 = Sag(*Plainest), SH = Sag(*Heavy);
		if (Verbose) std::printf("  three tonnes on her bed: her rear springs close %.3f m, on heavy springs %.3f m\n", S0, SH);
		// (A centimetre and more: their leaf packs' second stages carry much of a load on either since the 0.17.0 playtest.)
		SIMTEST_CHECK(S0 > 0.02 && SH < S0 - 0.01, "on heavy springs she settles less under a load");
	}

	SIMTEST_SECTION("Her own tyres are as Dead Iron's (the new numbers change nothing)");
	{
		SIMTEST_CHECK(Plainest->Spec.Tyre.SoftLoss == 1 && Plainest->Spec.Tyre.HardGrip == 1 && Plainest->Spec.Tyre.RearSpread == 1, "tread numbers 1, 1, 1");
		SIMTEST_CHECK(Plainest->Spec.Suspension.Lift == 0 && Plainest->Spec.Engine.ExhaustBrake == 0, "no lift, no exhaust brake");
	}
	return SimTest::Finish("running_gear_test");
}
