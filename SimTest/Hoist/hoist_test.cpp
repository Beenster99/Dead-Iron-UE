// The shed's overhead hoist: the trolley runs between its end stops, the hook between its limits, the
// limiter refuses to lift over 10 t, the hook swings when the trolley stops and settles; a Ranger under
// it lifted by her front bumper (her front comes up, her back wheels stay down) and whole on a four-leg
// sling (all four wheels off the ground, level), let down again; a Drover too heavy to lift whole.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Hoist/Hoist.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"

using namespace DeadIronSim;
namespace H = DeadIronHoist;

namespace
{
struct FlatGround : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return SurfaceGravel; }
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

bool Finite(const TruckState& S) { return std::isfinite(S.Pos.x) && std::isfinite(S.Pos.y) && std::isfinite(S.Pos.z) && std::isfinite(S.Rot.w); }
std::string Num(double V, int Places = 2)
{
	char B[64];
	std::snprintf(B, sizeof(B), "%.*f", Places, V);
	return B;
}

// The shed: the runway along world x at RailY above the floor, crossing her at RailZ; the hoist's frame
// starts at RailX0. As the game does it: one 60 Hz tick moves the hoist, then four small truck steps,
// each with the rig's pulls worked out from where she is.
struct Shed
{
	FlatGround Ground;
	H::Spec Sp;
	H::State St;
	double RailX0 = -4.5, RailY = 5.85, RailZ = 0;   // (5.35 until the shed was raised, 2026-12-01)
	const Kind* K = nullptr;
	TruckState* S = nullptr;
	H::Rig Rig;
	double Tension = 0;

	// The chain's bottom limit as the game sets it from the runway's height (ADIOverheadHoist::HostSetup:
	// the hook's lowest a hand's breadth over the floor).
	Shed() { Sp.ChainMax = RailY - Sp.BodyDrop - Sp.HookBelow - 0.15; }

	V3 ToWorld(const V3& L) const { return V3(RailX0 + L.x, RailY + L.y, RailZ + L.z); }
	V3 Hook() const { return ToWorld(H::HookLocal(Sp, St)); }

	void Tick(const H::Input& In)
	{
		const double Dt = 1.0 / 60;
		St.LoadN = Tension;
		H::Step(Sp, St, In, Dt, Rig.Kind == H::ERig::None);
		if (!S) return;
		double Most = 0;
		for (int k = 0; k < 4; k++)
		{
			S->Pulls.clear();
			if (Rig.Kind != H::ERig::None) Most = std::fmax(Most, H::RigForces(Sp, *K->Sim, *S, Rig, Hook(), H::HookVelLocal(St), S->Pulls));
			K->Sim->Step(*S, Dt / 4, Ground);
		}
		Tension = Rig.Kind != H::ERig::None ? Most : 0;
	}
	void Run(const H::Input& In, double Seconds)
	{
		for (int i = 0; i < int(Seconds * 60); i++) Tick(In);
	}
	// The hook's bowl brought to a height (m) by the buttons, as a player would.
	void HookTo(double Y)
	{
		for (int i = 0; i < 60 * 60; i++)
		{
			const double Off = Hook().y - Y;
			if (std::fabs(Off) < 0.01) break;
			H::Input In;
			In.Lift = Off > 0 ? -1 : 1;
			if (std::fabs(Off) < 0.05) In.Lift = 0;   // coast the last bit
			Tick(In);
			if (In.Lift == 0) break;
		}
	}
	void TrolleyTo(double X)
	{
		for (int i = 0; i < 60 * 60; i++)
		{
			const double Off = (RailX0 + St.X) - X;
			if (std::fabs(Off) < 0.03 && std::fabs(St.Vx) < 0.02) break;
			H::Input In;
			In.Travel = std::fabs(Off) < 0.12 ? 0 : (Off > 0 ? -1 : 1);
			Tick(In);
		}
	}
	void BridgeTo(double Z)
	{
		for (int i = 0; i < 60 * 60; i++)
		{
			const double Off = (RailZ + St.Z) - Z;
			if (std::fabs(Off) < 0.03 && std::fabs(St.Vz) < 0.02) break;
			H::Input In;
			In.Bridge = std::fabs(Off) < 0.1 ? 0 : (Off > 0 ? -1 : 1);
			Tick(In);
		}
	}
	double WheelLoad(bool Front) const
	{
		double L = 0;
		const auto& M = K->Sim->Kit().Mounts;
		for (size_t i = 0; i < S->Wheels.size() && i < M.size(); i++)
			if (M[i].Front == Front) L += S->Wheels[i].Load;
		return L;
	}
	double Pitch() const
	{
		const V3 F = V3(0, 0, -1).Rotated(S->Rot);
		return std::asin(std::fmax(-1.0, std::fmin(1.0, F.y)));
	}
	double Roll() const
	{
		const V3 R = V3(1, 0, 0).Rotated(S->Rot);
		return std::asin(std::fmax(-1.0, std::fmin(1.0, R.y)));
	}
};
} // namespace

int main()
{
	SIMTEST_SECTION("The trolley and the chain");
	{
		Shed Y;
		Y.St.X = 4.0;
		Y.St.Chain = 2.0;
		H::Input Right;
		Right.Travel = 1;
		Y.Tick(Right);
		SIMTEST_CHECK(Y.St.Vx > 0 && Y.St.Vx < Y.Sp.TravelSpeed * 0.1, "the trolley soft-starts");
		Y.Run(Right, 2.0);
		SIMTEST_NEAR(Y.St.Vx, Y.Sp.TravelSpeed, 1e-6, "and runs at its travel speed");
		Y.Run(Right, 40.0);
		SIMTEST_NEAR(Y.St.X, Y.Sp.RailMax, 1e-9, "it stops at the east end stop");
		SIMTEST_CHECK(Y.St.AtEnd && Y.St.Vx == 0, "and says so");
		H::Input Left;
		Left.Travel = -1;
		Y.Run(Left, 60.0);
		SIMTEST_NEAR(Y.St.X, Y.Sp.RailMin, 1e-9, "and at the west end stop");

		H::Input Up;
		Up.Lift = 1;
		const double Was = Y.St.Chain;
		Y.Run(Up, 1.0);
		SIMTEST_CHECK(Y.St.Chain < Was, "the up button winds chain in");
		Y.Run(Up, 60.0);
		SIMTEST_NEAR(Y.St.Chain, Y.Sp.ChainMin, 1e-9, "the hook stops at its top limit");
		SIMTEST_CHECK(Y.St.AtTop, "and says so");
		H::Input Down;
		Down.Lift = -1;
		Y.Run(Down, 60.0);
		SIMTEST_NEAR(Y.St.Chain, Y.Sp.ChainMax, 1e-9, "and at its bottom limit");
		const double Bowl = Y.Hook().y;
		SIMTEST_CHECK(Bowl > 0.05 && Bowl < 0.4, ("at the bottom the hook is near the floor (" + Num(Bowl) + " m)").c_str());
		Y.St.Chain = Y.Sp.ChainMin;
		Y.St.Swing = 0;
		SIMTEST_CHECK(Y.Hook().y > 4.5, ("at the top the hook clears 4.5 m (" + Num(Y.Hook().y) + " m)").c_str());

		SIMTEST_SECTION("The limiter");
		Y.St.Chain = 2.0;
		Y.St.Vc = 0;
		Y.St.LoadN = 9.0 * 1000 * 9.81;
		H::Step(Y.Sp, Y.St, Up, 0.5);
		SIMTEST_CHECK(!Y.St.Overloaded && Y.St.Vc < 0, "9 t: it lifts");
		Y.St.LoadN = 12.0 * 1000 * 9.81;
		H::Step(Y.Sp, Y.St, Up, 1.0);
		SIMTEST_CHECK(Y.St.Overloaded && Y.St.Vc == 0, "12 t: it won't lift");
		H::Step(Y.Sp, Y.St, Down, 0.5);
		SIMTEST_CHECK(!Y.St.Overloaded && Y.St.Vc > 0, "but it will let down");
		SIMTEST_CHECK(!H::TearsOff(Y.Sp, 20.0 * 1000 * 9.81) && H::TearsOff(Y.Sp, 30.0 * 1000 * 9.81), "a rig comes away only pulled past 25 t");

		SIMTEST_SECTION("The bridge runs along the shed (2026-12-01: \"move on 3 axes\")");
		{
			Shed B;
			B.Sp.BridgeMin = -4.0;
			B.Sp.BridgeMax = 6.5;
			B.St.X = 3.0;
			H::Input Away;
			Away.Bridge = 1;
			B.Tick(Away);
			SIMTEST_CHECK(B.St.Vz > 0 && B.St.Vz < B.Sp.BridgeSpeed * 0.1, "the bridge soft-starts");
			B.Run(Away, 3.0);
			SIMTEST_NEAR(B.St.Vz, B.Sp.BridgeSpeed, 1e-6, "and runs at its travel speed");
			SIMTEST_NEAR(B.Hook().z, B.RailZ + B.St.Z, 0.05, "the hook goes with it (swinging a little behind)");
			B.Run(Away, 60.0);
			SIMTEST_NEAR(B.St.Z, B.Sp.BridgeMax, 1e-9, "it stops at its far end stop");
			SIMTEST_CHECK(B.St.AtEnd && B.St.Vz == 0, "and says so");
			H::Input Back;
			Back.Bridge = -1;
			B.Run(Back, 60.0);
			SIMTEST_NEAR(B.St.Z, B.Sp.BridgeMin, 1e-9, "and at its near one");
			SIMTEST_NEAR(B.St.X, 3.0, 1e-9, "the trolley stays where it was on the beam");
			SIMTEST_CHECK(H::HookVelLocal(B.St).z == B.St.Vz, "the hook's speed has the bridge's in it");
			Shed F;   // (a fixed runway: no bridge travel)
			F.Run(Away, 5.0);
			SIMTEST_CHECK(F.St.Z == 0.0 && F.St.Vz == 0.0, "a runway with no bridge stays put");
		}

		SIMTEST_SECTION("The hook swings when the trolley stops, and settles");
		Shed Z;
		Z.St.X = 1.0;
		Z.St.Chain = 3.0;
		Z.Run(Right, 4.0);
		Z.Run(H::Input(), 0.6);
		const double Kick = std::fabs(Z.St.Swing);
		SIMTEST_CHECK(Kick > 0.01, ("it swings on (" + Num(Kick * 57.3, 1) + " deg)").c_str());
		SIMTEST_CHECK(Z.St.Swing > 0, "the way it was going");
		Z.Run(H::Input(), 20.0);
		SIMTEST_CHECK(std::fabs(Z.St.Swing) < 0.002, "and hangs still again");

		SIMTEST_SECTION("It swings across the beam too when the bridge stops (both axes)");
		Shed X;
		X.Sp.BridgeMin = -4.0;
		X.Sp.BridgeMax = 6.5;
		X.St.Chain = 3.0;
		H::Input Along;
		Along.Bridge = 1;
		X.Run(Along, 4.0);
		X.Run(H::Input(), 0.6);
		const double KickZ = std::fabs(X.St.SwingZ);
		SIMTEST_CHECK(KickZ > 0.01, ("it swings on across (" + Num(KickZ * 57.3, 1) + " deg)").c_str());
		SIMTEST_CHECK(X.St.SwingZ > 0, "the way the bridge was going");
		SIMTEST_CHECK(std::fabs(X.St.Swing) < 1e-9, "not along the beam");
		const H::V3 Hk = H::HookLocal(X.Sp, X.St);
		SIMTEST_CHECK(Hk.z > X.St.Z, "the hook hangs out past the trolley");
		X.Run(H::Input(), 20.0);
		SIMTEST_CHECK(std::fabs(X.St.SwingZ) < 0.002, "and hangs still again");
	}

	std::string Err;
	SimWorld W;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", W, &Err), "the world's numbers load");
	Kind Ranger, Drover;
	SIMTEST_CHECK(LoadKind("ranger", W, Ranger) && LoadKind("drover", W, Drover), "the Ranger and the Drover load");
	if (!Ranger.Sim || !Drover.Sim) return SimTest::Finish("hoist_test");

	SIMTEST_SECTION("A Ranger lifted by her front bumper");
	{
		Shed Y;
		Y.K = &Ranger;
		TruckState S = Ranger.Sim->NewTruck("ranger", 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		const V3 Bumper = Ranger.Sim->DesignToWorld(S, V3(0, Ranger.Spec.Body.RubY, std::fmin(Ranger.Spec.Body.RubEnds0, Ranger.Spec.Body.RubEnds1)));
		Y.RailZ = Bumper.z;
		Y.St.Chain = 1.0;
		Y.TrolleyTo(Bumper.x);
		Y.HookTo(Bumper.y + 0.15);
		const double Weight = Ranger.Spec.Mass * 9.81;
		const double FrontWas = Y.WheelLoad(true);
		SIMTEST_CHECK(FrontWas > 0.3 * Weight, "she stands on her front wheels");
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, Y.Hook()) == H::ERig::Front, "the hook at her front bumper takes the bridle there");
		Y.Rig = H::MakeRig(*Ranger.Sim, S, H::ERig::Front, Y.Hook());
		SIMTEST_CHECK(Y.Rig.Points.size() == 2 && Y.Rig.Legs.size() == 2 && Y.Rig.Legs[0] > 0.1 && Y.Rig.Legs[0] < 0.9, ("two legs, " + Num(Y.Rig.Legs[0]) + " m each").c_str());
		H::Input Up;
		Up.Lift = 1;
		Y.Run(Up, 1.0);
		SIMTEST_CHECK(Y.Tension < 0.05 * Weight || Y.WheelLoad(true) > 0.2 * Weight, "the slack comes out first");
		double PeakSpeed = 0;
		for (int i = 0; i < 60 * 9; i++)
		{
			Y.Tick(Up);
			PeakSpeed = std::fmax(PeakSpeed, S.Vel.Length());
		}
		Y.Run(H::Input(), 3.0);
		const V3 Now = Ranger.Sim->DesignToWorld(S, V3(0, Ranger.Spec.Body.RubY, std::fmin(Ranger.Spec.Body.RubEnds0, Ranger.Spec.Body.RubEnds1)));
		SIMTEST_CHECK(Finite(S), "she stays in one piece");
		SIMTEST_CHECK(Now.y - Bumper.y > 0.5, ("her front comes up (" + Num(Now.y - Bumper.y) + " m)").c_str());
		SIMTEST_CHECK(Y.WheelLoad(true) < 0.01 * Weight, ("her front wheels are off the ground (" + Num(Y.WheelLoad(true)) + " N)").c_str());
		SIMTEST_CHECK(Y.WheelLoad(false) > 0.3 * Weight, "her back wheels carry the rest");
		SIMTEST_CHECK(Y.Tension > 0.25 * Weight && Y.Tension < 0.8 * Weight, ("the hook carries part of her (" + Num(Y.Tension / Weight) + " of her weight)").c_str());
		SIMTEST_CHECK(S.Vel.Length() < 0.03, ("held, she hangs still (" + Num(S.Vel.Length(), 3) + " m/s)").c_str());
		SIMTEST_CHECK(PeakSpeed < 0.6, ("lifted steadily, no jerk (" + Num(PeakSpeed) + " m/s at most)").c_str());
		SIMTEST_CHECK(std::fabs(Y.Pitch()) > 0.08, ("she tips nose up (" + Num(Y.Pitch() * 57.3, 1) + " deg)").c_str());
		SIMTEST_CHECK(std::fabs(Y.Roll()) < 0.03, "and doesn't roll");

		H::Input Down;
		Down.Lift = -1;
		Y.Run(Down, 12.0);
		Y.Run(H::Input(), 2.0);
		SIMTEST_CHECK(Y.WheelLoad(true) > 0.3 * Weight, "let down, she stands on her front wheels again");
		SIMTEST_CHECK(Y.Tension < 1.0, "and the legs hang slack");
	}

	SIMTEST_SECTION("A Ranger lifted whole on a four-leg sling");
	{
		Shed Y;
		Y.K = &Ranger;
		TruckState S = Ranger.Sim->NewTruck("ranger", 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		Y.RailZ = S.Pos.z;
		Y.St.Chain = 0.6;
		Y.TrolleyTo(S.Pos.x);
		Y.HookTo(Ranger.Spec.Body.Points.empty() ? 3.0 : 2.95);
		const double Weight = Ranger.Spec.Mass * 9.81;
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, Y.Hook()) == H::ERig::Whole, ("the hook over her middle, above her roof, takes the sling (" + Num(Y.Hook().y) + " m up)").c_str());
		Y.Rig = H::MakeRig(*Ranger.Sim, S, H::ERig::Whole, Y.Hook());
		SIMTEST_CHECK(Y.Rig.Points.size() == 4, "four legs");
		const double Was = S.Pos.y;
		H::Input Up;
		Up.Lift = 1;
		Y.Run(Up, 30.0);
		Y.Run(H::Input(), 8.0);
		SIMTEST_CHECK(Finite(S), "she stays in one piece");
		SIMTEST_CHECK(Y.St.AtTop || Y.St.Chain <= Y.Sp.ChainMin + 1e-6, "the hook goes to its top limit");
		SIMTEST_CHECK(Y.WheelLoad(true) + Y.WheelLoad(false) < 0.01 * Weight, ("all four wheels are off the ground (" + Num(Y.WheelLoad(true) + Y.WheelLoad(false)) + " N)").c_str());
		SIMTEST_CHECK(S.Pos.y - Was > 0.15, ("she's up (" + Num(S.Pos.y - Was) + " m)").c_str());
		SIMTEST_NEAR(Y.Tension / Weight, 1.0, 0.1, "the hook carries all of her");
		SIMTEST_CHECK(!Y.St.Overloaded, "inside the hoist's 10 t");
		SIMTEST_CHECK(std::fabs(Y.Pitch()) < 0.12 && std::fabs(Y.Roll()) < 0.03, ("she hangs near level (" + Num(Y.Pitch() * 57.3, 1) + " deg pitch)").c_str());
		SIMTEST_CHECK(S.Vel.Length() < 0.03, ("and still (" + Num(S.Vel.Length(), 3) + " m/s, " + Num(S.AngVel.Length(), 3) + " rad/s)").c_str());
		H::Input Down;
		Down.Lift = -1;
		Y.Run(Down, 40.0);
		Y.Run(H::Input(), 2.0);
		SIMTEST_CHECK(Y.WheelLoad(true) + Y.WheelLoad(false) > 0.9 * Weight, "let down, she stands on her wheels");
	}

	SIMTEST_SECTION("A Drover is too heavy to lift whole");
	{
		Shed Y;
		Y.K = &Drover;
		TruckState S = Drover.Sim->NewTruck("drover", 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		Y.RailZ = S.Pos.z;
		Y.St.Chain = 0.6;
		Y.TrolleyTo(S.Pos.x);
		Y.HookTo(3.45);
		SIMTEST_CHECK(H::RigNear(*Drover.Sim, S, Y.Hook()) == H::ERig::Whole, "the sling goes on");
		Y.Rig = H::MakeRig(*Drover.Sim, S, H::ERig::Whole, Y.Hook());
		const double Weight = Drover.Spec.Mass * 9.81;
		H::Input Up;
		Up.Lift = 1;
		bool Tripped = false;
		for (int i = 0; i < 60 * 20; i++)
		{
			Y.Tick(Up);
			Tripped = Tripped || Y.St.Overloaded;
		}
		SIMTEST_CHECK(Tripped, "the limiter trips");
		SIMTEST_CHECK(Y.WheelLoad(true) + Y.WheelLoad(false) > 0.1 * Weight, "she stays on her wheels");
		// (Since the 0.17.0 playtest her springs are softer and hang on rebound straps, so the chain coasting to a
		// stop after the trip still adds a little: 1.16 of the limit, not 1.1.)
		SIMTEST_CHECK(Y.Tension < Y.Sp.Overload * Y.Sp.RatingKg * 9.81 * 1.2, ("the hook never carries much over its limit (" + Num(Y.Tension / (Y.Sp.Overload * Y.Sp.RatingKg * 9.81), 2) + " of it)").c_str());
		SIMTEST_CHECK(Finite(S), "she stays in one piece");
	}
	SIMTEST_SECTION("The hook takes hold without being dead on (0.5.2: couldn't get it to meet a bumper or an eye)");
	{
		const H::Reach E = H::EyeReach();
		const V3 Eye(1, 1.2, 2);
		SIMTEST_CHECK(H::InReach(Eye, V3(1, 1.2, 2), E), "the hook at the eye takes it");
		SIMTEST_CHECK(H::InReach(Eye, V3(1.4, 2.2, 2.3), E), "a hand's breadth to one side and a metre over it, it still does (a sling)");
		SIMTEST_CHECK(!H::InReach(Eye, V3(1, 2.6, 2), E), "not from well over it");
		SIMTEST_CHECK(!H::InReach(Eye, V3(1, 0.8, 2), E), "nor from under it");
		SIMTEST_CHECK(!H::InReach(Eye, V3(1.8, 1.4, 2), E), "nor from 0.8 m off it");
		SIMTEST_CHECK(H::ReachMiss(Eye, V3(1, 1.5, 2), E) == 0.0 && H::ReachMiss(Eye, V3(2.6, 1.5, 2), E) > 0.9, "how far off it is");
		// The runway along x: the trolley fixes x, the hook y; z is the truck's to move.
		const H::Miss M = H::MissFor(Eye, V3(-0.5, 3.5, 2.9), E, V3(1, 0, 0));
		SIMTEST_NEAR(M.Along, 1.5, 1e-9, "run the trolley 1.5 m along");
		SIMTEST_CHECK(M.Up < -1.1 && M.Up > -1.3, ("take the hook down about 1.2 m (" + Num(M.Up) + ")").c_str());
		SIMTEST_NEAR(M.Across, 0.3, 1e-9, "she's 0.3 m too far off the runway for it");
		SIMTEST_NEAR(M.Side, -0.9, 1e-9, "run the bridge 0.9 m back to be over it");
		const H::Miss Mo = H::MissFor(Eye, V3(1, 1.9, 2.2), E, V3(1, 0, 0));
		SIMTEST_CHECK(Mo.Up == 0.0 && Mo.Across == 0.0 && std::fabs(Mo.Along) < 1e-9, "nothing to do when it's in reach");
	}

	SIMTEST_SECTION("Over her engine bay the hook is for her engine, not her bumper (0.7.1: a Wayfarer's front bumper offered with the hook over her engine's eye)");
	{
		// A Wayfarer as she's drawn (glTF, facing +z): her engine's eye 1.05 m up at z 1.62, her front bumper's
		// middle at z 2.2, 0.56 m up; her back bumper at z -2.7.
		const V3 Eye(0, 1.05, 1.62), Front(0, 0.56, 2.2), Back(0, 0.56, -2.7);
		SIMTEST_CHECK(H::EyeBeforeBumper(Eye, Front, V3(0.1, 2.0, 1.75)), "the hook a metre over her engine's eye (out of its reach): the eye");
		SIMTEST_CHECK(H::EyeBeforeBumper(Eye, Front, V3(0, 1.9, 1.85)), "over the front of her engine, nearer its eye than her bumper: the eye");
		SIMTEST_CHECK(!H::EyeBeforeBumper(Eye, Front, V3(0, 1.3, 2.05)), "just behind her front panel, nearer her bumper: the bumper");
		SIMTEST_CHECK(!H::EyeBeforeBumper(Eye, Front, V3(0, 1.2, 2.2)), "the hook over her front bumper: the bumper");
		SIMTEST_CHECK(!H::EyeBeforeBumper(Eye, Front, V3(0.2, 1.0, 2.6)), "in front of her: the bumper");
		SIMTEST_CHECK(!H::EyeBeforeBumper(Eye, Back, V3(0, 1.2, -2.5)), "over her back bumper, her engine far off: the bumper");
		// A Ranger: her long nose, her engine's eye 1.73 m up at z 2.15, her front bumper's middle at z 3.5.
		// The hoist test hooks her front bumper with the hook 40 cm back from it, a metre up.
		SIMTEST_CHECK(!H::EyeBeforeBumper(V3(0, 1.73, 2.15), V3(0, 0.6, 3.5), V3(0, 1.6, 3.1)), "a Ranger, the hook 40 cm back from her front bumper: the bumper");
	}

	SIMTEST_SECTION("Every truck within the hoist's rating lifts whole, clear of the floor, in the raised shed");
	// (The person, 2026-12-01: "lift the roof and walls a little ... to allow for the big trucks to be lifted".
	// The tallest she can sling whole is the Surveyor (3.7 m to her roof, 9.8 t): about 0.5 m up at the top limit; heavier ones, the Drover and the Colossus,
	// are over its 10 t and stop at the limiter, so only an end of them lifts by a bumper.)
	for (const char* Id : {"ranger", "drover", "carrier", "colossus", "scout", "surveyor", "wayfarer"})
	{
		Kind K;
		if (!LoadKind(Id, W, K)) continue;
		if (K.Spec.Mass > 0.98 * Shed().Sp.RatingKg) continue;
		Shed Y;
		Y.K = &K;
		TruckState S = K.Sim->NewTruck(Id, 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		double Top = K.Spec.Body.RubY;
		for (const V3& P : K.Spec.Body.Points) Top = std::fmax(Top, P.y);
		const double Roof = K.Sim->DesignToWorld(S, V3(0, Top, 0)).y;
		Y.RailZ = S.Pos.z;
		Y.St.Chain = 0.6;
		Y.TrolleyTo(S.Pos.x);
		Y.HookTo(Roof + 0.3);
		const std::string Who = std::string(Id) + " (roof " + Num(Roof) + " m, hook " + Num(Y.Hook().y) + " m)";
		SIMTEST_CHECK(H::RigNear(*K.Sim, S, Y.Hook()) == H::ERig::Whole, (Who + ": the sling goes on over her roof").c_str());
		Y.Rig = H::MakeRig(*K.Sim, S, H::ERig::Whole, Y.Hook());
		const double Was = S.Pos.y, Weight = K.Spec.Mass * 9.81;
		H::Input Up;
		Up.Lift = 1;
		Y.Run(Up, 40.0);
		Y.Run(H::Input(), 6.0);
		SIMTEST_CHECK(Finite(S), (Who + ": she stays in one piece").c_str());
		SIMTEST_CHECK(Y.WheelLoad(true) + Y.WheelLoad(false) < 0.01 * Weight, (Who + ": all her wheels leave the floor").c_str());
		SIMTEST_CHECK(S.Pos.y - Was > 0.3, (Who + ": she comes up 30 cm or more (" + Num(S.Pos.y - Was) + " m)").c_str());
	}

	SIMTEST_SECTION("Every truck's bumpers within the hook's reach, parked roughly under the runway");
	for (const char* Id : {"ranger", "drover", "carrier", "colossus", "scout", "surveyor", "wayfarer"})
	{
		Kind K;
		if (!LoadKind(Id, W, K)) continue;
		for (bool bFront : {true, false})
		{
			Shed Y;
			Y.K = &K;
			TruckState S = K.Sim->NewTruck(Id, 0, 0, 0, Y.Ground);
			Y.S = &S;
			Y.Run(H::Input(), 1.5);
			const V3 B = K.Sim->DesignToWorld(S, H::BumperMiddle(K.Spec, bFront));
			// Parked 0.7 m off: the runway's line misses her bumper by that much.
			Y.RailZ = B.z + (bFront ? -0.7 : 0.7);
			Y.St.Chain = 1.0;
			Y.TrolleyTo(B.x + 0.2);
			Y.HookTo(B.y + 0.9);
			const H::ERig Want = bFront ? H::ERig::Front : H::ERig::Rear;
			const std::string What = std::string(Id) + (bFront ? ": her front bumper" : ": her back bumper") + " (hook " + Num(Y.Hook().y - B.y) + " m over it)";
			SIMTEST_CHECK(H::RigNear(*K.Sim, S, Y.Hook()) == Want, What.c_str());
			// The hook can come down to it from its top and bottom limits.
			H::State Lo = Y.St, Hi = Y.St;
			Lo.Chain = Y.Sp.ChainMax;
			Hi.Chain = Y.Sp.ChainMin;
			const double Low = Y.ToWorld(H::HookLocal(Y.Sp, Lo)).y, High = Y.ToWorld(H::HookLocal(Y.Sp, Hi)).y;
			SIMTEST_CHECK(Low <= B.y + 0.2 && High >= B.y + 1.5, (std::string(Id) + ": the hook's range takes in her bumper's height").c_str());
		}
	}
	{
		// Her front bumper off (taken off in the workshop): no bridle there.
		Shed Y;
		Y.K = &Ranger;
		TruckState S = Ranger.Sim->NewTruck("ranger", 0, 0, 0, Y.Ground);
		Y.S = &S;
		const V3 B = Ranger.Sim->DesignToWorld(S, H::BumperMiddle(Ranger.Spec, true));
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, B + V3(0, 0.5, 0)) == H::ERig::Front, "her front bumper takes the bridle");
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, B + V3(0, 0.5, 0), 2.6, true) == H::ERig::None, "not once it's off her");
	}

	SIMTEST_SECTION("A Ranger that can't be moved, 3 m off the beam: the bridge brings the hook over her");
	{
		Shed Y;
		Y.K = &Ranger;
		Y.Sp.BridgeMin = -5.0;
		Y.Sp.BridgeMax = 5.0;
		TruckState S = Ranger.Sim->NewTruck("ranger", 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		const V3 Bumper = Ranger.Sim->DesignToWorld(S, H::BumperMiddle(Ranger.Spec, true));
		Y.RailZ = Bumper.z - 3.0;   // (the beam where it was left, 3 m off her front bumper)
		Y.St.Chain = 1.0;
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, Y.Hook()) == H::ERig::None, "from 3 m off, the hook can't take her");
		const H::Miss M = H::MissFor(Bumper, Y.Hook(), H::BumperReach(), V3(1, 0, 0));
		SIMTEST_NEAR(M.Side, 3.0, 1e-9, "it says to run the bridge 3 m");
		Y.BridgeTo(Bumper.z);
		Y.TrolleyTo(Bumper.x);
		Y.HookTo(Bumper.y + 0.6);
		SIMTEST_CHECK(std::fabs(Y.Hook().z - Bumper.z) < 0.1, ("the bridge brought the hook over her bumper (" + Num(Y.Hook().z - Bumper.z) + " m off)").c_str());
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, Y.Hook()) == H::ERig::Front, "and it takes her front bumper where she stands");
		Y.Rig = H::MakeRig(*Ranger.Sim, S, H::ERig::Front, Y.Hook());
		H::Input Up;
		Up.Lift = 1;
		const double Weight = Ranger.Spec.Mass * 9.81;
		for (int i = 0; i < 60 * 12 && Y.WheelLoad(true) > 0.01 * Weight; i++) Y.Tick(Up);
		Y.Run(Up, 1.5);
		SIMTEST_CHECK(Y.WheelLoad(true) < 0.01 * Weight && Y.WheelLoad(false) > 0.4 * Weight, "her front comes up, her back wheels stay down");
	}

	SIMTEST_SECTION("A Ranger lifted by her front bumper with the hook 0.7 m off it and a metre over");
	{
		Shed Y;
		Y.K = &Ranger;
		TruckState S = Ranger.Sim->NewTruck("ranger", 0, 0, 0, Y.Ground);
		Y.S = &S;
		Y.Run(H::Input(), 2.0);
		const V3 B = Ranger.Sim->DesignToWorld(S, H::BumperMiddle(Ranger.Spec, true));
		Y.RailZ = B.z - 0.7;
		Y.St.Chain = 1.0;
		Y.TrolleyTo(B.x);
		Y.HookTo(B.y + 1.0);
		SIMTEST_CHECK(H::RigNear(*Ranger.Sim, S, Y.Hook()) == H::ERig::Front, "the bridle goes on");
		Y.Rig = H::MakeRig(*Ranger.Sim, S, H::ERig::Front, Y.Hook());
		const double Weight = Ranger.Spec.Mass * 9.81;
		H::Input Up;
		Up.Lift = 1;
		Y.Run(Up, 14.0);
		Y.Run(H::Input(), 6.0);
		const V3 Now = Ranger.Sim->DesignToWorld(S, H::BumperMiddle(Ranger.Spec, true));
		SIMTEST_CHECK(Finite(S), "she stays in one piece");
		SIMTEST_CHECK(Y.WheelLoad(true) < 0.01 * Weight, ("her front wheels come off the floor (" + Num(Now.y - B.y) + " m up)").c_str());
		SIMTEST_CHECK(Y.WheelLoad(false) > 0.3 * Weight, "her back wheels stay down");
		SIMTEST_CHECK(S.Vel.Length() < 0.05, ("she hangs still (" + Num(S.Vel.Length(), 3) + " m/s)").c_str());
	}
	return SimTest::Finish("hoist_test");
}
