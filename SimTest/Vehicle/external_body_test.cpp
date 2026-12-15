// A truck whose body is a physics engine's (Sim/Vehicle/Truck.h ExternalBody; Docs/TruckPhysics.md):
// the step sums what her wheels, tyres, driveline, water and pulls do to her and hands that over
// without moving her. These checks drive the same truck twice on Dead Iron's proving ground: once
// moved by the step itself, once moved by an outside integrator (gravity added, as Chaos adds it) from
// the forces handed out. Where her body touches nothing they must be the same truck. And a made thing
// under a wheel (IWheelProbe: a deck, another truck) carries it, hard and undug.
#include <cmath>
#include <string>

#include "simtest.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/Truck.h"

using namespace DeadIronSim;

namespace
{
constexpr double G = 9.81;

// The step's own way of moving her (Truck.cpp section 4), from the forces handed out.
void Integrate(const VehicleSpec& T, TruckState& t, const V3& Force, const V3& Torque, double dt)
{
	const double Own = T.Mass - t.MassOff;
	const double Laden = Own + t.Cargo;
	V3 F = Force;
	F.y -= Own * G;
	t.Vel.AddScaled(F, dt / Laden);
	const Quat QInv = t.Rot.Conjugate();
	const V3 Tq = Torque.Rotated(QInv) * (Own / Laden);
	V3 Wb = t.AngVel.Rotated(QInv);
	const double gx = (T.InertiaRoll - T.InertiaYaw) * Wb.y * Wb.z;
	const double gy = (T.InertiaPitch - T.InertiaRoll) * Wb.z * Wb.x;
	const double gz = (T.InertiaYaw - T.InertiaPitch) * Wb.x * Wb.y;
	Wb.x += ((Tq.x - gx) / T.InertiaPitch) * dt;
	Wb.y += ((Tq.y - gy) / T.InertiaYaw) * dt;
	Wb.z += ((Tq.z - gz) / T.InertiaRoll) * dt;
	t.AngVel = Wb.Rotated(t.Rot);
	t.Pos.AddScaled(t.Vel, dt);
	const double Turn = t.AngVel.Length();
	if (Turn > 1e-9) t.Rot = Quat::Mul(Quat::FromAxisAngle(t.AngVel * (1 / Turn), Turn * dt), t.Rot).Normalized();
	t.Speed = t.Vel.Dot(V3(0, 0, -1).Rotated(t.Rot));
}

// A flat deck `Top` m up, everywhere inside [X0, X1] x [Z0, Z1] (a lorry's bed, a ramp's top).
class FDeck : public IWheelProbe
{
public:
	double Top = 0, X0 = 0, X1 = 0, Z0 = 0, Z1 = 0;
	mutable int Hits = 0;
	bool Probe(int, const V3& From, const V3& Dir, double MaxLen, double Radius, double, WheelHit& Out) const override
	{
		if (Dir.y > -0.5) return false;
		// The wheel's centre comes to rest Radius above the deck.
		const double D = (From.y - (Top + Radius)) / -Dir.y;
		if (D < 0 || D > MaxLen) return false;
		V3 C = From;
		C.AddScaled(Dir, D);
		if (C.x < X0 || C.x > X1 || C.z < Z0 || C.z > Z1) return false;
		Out.Dist = D;
		Out.Point = V3(C.x, Top, C.z);
		Out.Normal = V3(0, 1, 0);
		Out.Ground = false;
		Hits++;
		return true;
	}
};

// Drives a truck through `Ticks` 60 Hz ticks of four small steps: start her, then off in `Gear`.
template <typename FStep> void Drive(TruckState& t, int Ticks, int Gear, double Throttle, double Steer, FStep&& Step)
{
	for (int k = 0; k < Ticks; k++)
	{
		if (k == 6) t.Master = t.Starter = true;
		if (k == 70) t.Starter = false;
		if (k == 150)
		{
			t.Handbrake = false;
			t.Gear = Gear;
			t.Throttle = Throttle;
			t.Steer = Steer;
		}
		for (int s = 0; s < 4; s++) Step(t);
	}
}
} // namespace

int main()
{
	SimWorld World;
	VehicleSpec Ranger, Carrier;
	std::string Err;
	const bool Ok = SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Ranger, &Err) &&
					VehicleSpec::LoadFile("Data/Sim/Vehicles/carrier.json", Carrier, &Err);
	SIMTEST_CHECK(Ok, ("the kinds load " + Err).c_str());
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "the proving ground loads");
	const double Dt = 1.0 / 240;

	SIMTEST_SECTION("The forces handed out are the step's own");
	for (const VehicleSpec* Spec : {&Ranger, &Carrier})
	{
		const std::string Name = Spec == &Ranger ? "Ranger: " : "Carrier: ";
		TruckSim Sim(*Spec, World);
		struct Run
		{
			double X, Z, Throttle, Steer;
			int Gear;
			const char* What;
		};
		for (const Run& R : {Run{90, 150, 1.0, 0.0, 1, "flat out down lane D"}, Run{0, 75, 0.6, 0.5, 2, "circling on the grass"}})
		{
			TruckState A = Sim.NewTruck("own", R.X, R.Z, 0, Ground);
			TruckState B = A;
			Drive(A, 60 * 12, R.Gear, R.Throttle, R.Steer, [&](TruckState& t) { Sim.Step(t, Dt, Ground); });
			bool Touched = false;
			Drive(B, 60 * 12, R.Gear, R.Throttle, R.Steer, [&](TruckState& t) {
				ExternalBody Ext;
				Sim.Step(t, Dt, Ground, nullptr, nullptr, nullptr, nullptr, nullptr, &Ext);
				Integrate(*Spec, t, Ext.Force, Ext.Torque, Dt);
				Touched = Touched || !t.Scrape.empty();
			});
			const double Off = (A.Pos - B.Pos).Length();
			SIMTEST_CHECK(A.Engine.Running && std::fabs(A.Speed) > 2, (Name + R.What + ": she is under way").c_str());
			SIMTEST_CHECK(Off < 1e-9 && std::fabs(A.Engine.Rpm - B.Engine.Rpm) < 1e-6 && std::fabs(A.Wheels[0].Omega - B.Wheels[0].Omega) < 1e-6,
						  (Name + R.What + ": moved from the handed-out forces she is the same truck (" + std::to_string(Off) + " m apart)").c_str());
			SIMTEST_CHECK(!Touched, (Name + R.What + ": no body points kept for an engine's body").c_str());
		}
	}

	SIMTEST_SECTION("A made thing under her wheels carries her");
	{
		TruckSim Sim(Ranger, World);
		TruckState T = Sim.NewTruck("deck", 90, 150, 0, Ground);
		const double Floor = Ground.Height(90, 150);
		FDeck Deck;
		Deck.Top = Floor + 0.6;
		Deck.X0 = 80, Deck.X1 = 100, Deck.Z0 = 130, Deck.Z1 = 170;
		// Stood just above the deck, let to settle for 4 s.
		const double H0 = T.Pos.y - Floor;
		for (WheelState& W : T.Wheels) W.Sink = 0;
		T.Pos.y += 0.6;
		const double Sink0 = 0.0;
		for (int i = 0; i < 4 * 240; i++)
		{
			ExternalBody Ext;
			Ext.Probe = &Deck;
			Sim.Step(T, Dt, Ground, nullptr, nullptr, nullptr, nullptr, nullptr, &Ext);
			Integrate(Ranger, T, Ext.Force, Ext.Torque, Dt);
		}
		double Load = 0, Sink = 0, Soft = 0;
		for (const WheelState& W : T.Wheels) Load += W.Load, Sink += W.Sink, Soft += W.Soft;
		SIMTEST_CHECK(Deck.Hits > 0, "her wheels found the deck");
		SIMTEST_CHECK(std::fabs(Load - Ranger.Mass * G) < 0.02 * Ranger.Mass * G, "standing on it, her wheels carry her weight");
		SIMTEST_CHECK(T.Pos.y > Floor + 0.6 && std::fabs(T.Vel.y) < 0.01, "she rests on the deck, not the ground under it");
		SIMTEST_CHECK(Sink == Sink0 && Soft == 0, "a deck is hard: no wheel sinks or reads it soft");
		Deck.Z0 = 1e9; // (the deck taken away from under her)
		for (int i = 0; i < 3 * 240; i++)
		{
			ExternalBody Ext;
			Ext.Probe = &Deck;
			Sim.Step(T, Dt, Ground, nullptr, nullptr, nullptr, nullptr, nullptr, &Ext);
			Integrate(Ranger, T, Ext.Force, Ext.Torque, Dt);
		}
		SIMTEST_CHECK(T.Pos.y < Floor + H0 + 0.1 && std::fabs(T.Vel.y) < 0.05, "with the deck gone she settles on the ground again");
	}

	SIMTEST_SECTION("A tyre on the ground can't jump onto a made thing's top well above it");
	// (14 Dec: a Gunner driven into a parked Ranger's flank had her springs throw her nose up onto it,
	// 26 degrees and 63 cm up. A made thing higher than a kerb (a third of a wheel, 20 cm at most) above the ground she rolls on is a
	// side for her wheel's hull to push against, not a top to stand on; a low kerb is still climbed.
	// The probe only finds tops below her springs' tops, so 30 cm is about the most a Ranger's wheel sees.)
	for (const double Rise : {0.3, 0.1})
	{
		const bool Tall = Rise > 0.2;
		TruckSim Sim(Ranger, World);
		TruckState T = Sim.NewTruck("kerb", 90, 150, 0, Ground);
		const double Floor = Ground.Height(90, 145);
		FDeck Block;
		Block.Top = Floor + Rise;
		// Across her path just ahead of her nose (she faces -z), 7 m deep.
		Block.X0 = 85, Block.X1 = 95, Block.Z0 = 138, Block.Z1 = 145;
		const double Y0 = T.Pos.y;
		double YMost = Y0;
		int Stood = 0;
		Drive(T, 60 * 8, 1, 0.5, 0.0, [&](TruckState& t) {
			ExternalBody Ext;
			Ext.Probe = &Block;
			Sim.Step(t, Dt, Ground, nullptr, nullptr, nullptr, nullptr, nullptr, &Ext);
			Integrate(Ranger, t, Ext.Force, Ext.Torque, Dt);
			YMost = std::fmax(YMost, t.Pos.y);
			for (const WheelState& W : t.Wheels) Stood += W.OnMade ? 1 : 0;
		});
		SIMTEST_CHECK(T.Pos.z < 143, ((Tall ? std::string("her front wheels came to where the tall block stands") : std::string("her front wheels came onto the kerb")) + " (z " + std::to_string(T.Pos.z) + ")").c_str());
		if (Tall)
			SIMTEST_CHECK(Stood == 0 && YMost - Y0 < 0.1,
						  ("a block 30 cm up: no wheel stood on it and she never rose (" + std::to_string(YMost - Y0) + " m)").c_str());
		else
			SIMTEST_CHECK(Stood > 0 && YMost - Y0 > 0.05, ("a 10 cm kerb: her wheels rode up onto it (" + std::to_string(YMost - Y0) + " m)").c_str());
	}
	return SimTest::Finish("external_body_test");
}
