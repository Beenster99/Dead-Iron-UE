// Rides the bike sim with no Unreal (Docs/Bikes.md): Torque Shed's own Speed Twin as a check that the port is
// whole, then the Corvano MX from Data/Bikes/corvano_mx/ride.json on its own integrator and on an outside one
// that steps the body the way Chaos does (centre of mass fixed, gravity its own, 240 Hz), the way the game
// rides it (Bike/DIBikePhysics).
#include "simtest.h"

#include "Bike/BikeData.h"
#include "Bike/BikeSim.h"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace TorqueSim;

namespace
{
int GroundSurf = SURF_TARMAC;
double GroundGripScale = 1.0;

RayHit FlatRay(const V3& From, const V3& To)
{
	RayHit H;
	if (From.y < 0.0 || To.y > 0.0) return H;
	const double T = From.y / (From.y - To.y);
	H.Hit = true;
	H.Position = From + (To - From) * T;
	H.Normal = UP;
	H.Surface = GroundSurf;
	H.Grip = GroundGripScale;
	return H;
}

// A rigid body as Chaos steps one (semi-implicit Euler about its fixed centre of mass, gravity added by the
// body, the push given as a force and a torque about that centre), with the bike sim giving the push.
struct OutsideBody
{
	BikeSim& S;
	V3 Com, Vel, AngVel;
	M3 Rot;
	explicit OutsideBody(BikeSim& In) : S(In)
	{
		Rot = S.Basis;
		Com = S.Position + S.Basis * S.BodyCom();
	}
	void Step(double Dt)
	{
		S.SetBody(Com, Rot, Vel, AngVel);
		S.Step(Dt);
		const double M = S.Build.TotalMass;
		Vel += (S.BodyForce / M - UP * BikeSim::G) * Dt;
		const V3 L = Rot.Transposed() * S.BodyTorque;
		const V3 I = S.Build.Inertia;
		AngVel += Rot * V3(L.x / I.x, L.y / I.y, L.z / I.z) * Dt;
		AngVel = AngVel * (1.0 - 0.05 * Dt);
		Com += Vel * Dt;
		const double W = AngVel.Length();
		if (W > 1e-9) Rot = M3::AxisAngle(AngVel / W, W * Dt) * Rot;
		Rot.Orthonormalize();
	}
};

struct Rider
{
	std::function<void(double)> Step;
	BikeSim* S = nullptr;
};

// Settles, pulls away, holds a lean, straightens and stops: the checks every bike must pass.
void Ride(const char* Name, BikeSim& S, const std::function<void(double)>& Step, double Dt, double ZeroToKmh, double MaxSecs)
{
	SimTest::Section(Name);
	for (int I = 0; I < int(2.0 / Dt); ++I) Step(Dt);
	SIMTEST_CHECK(!S.IsCrashed && std::fabs(S.LeanAngle) < 0.05, "settles upright on its stand-less wheels");
	SIMTEST_CHECK(S.Wheels[0].Contact && S.Wheels[1].Contact, "both wheels down");
	const double Static = S.Wheels[0].Load + S.Wheels[1].Load;
	SIMTEST_NEAR(Static, S.Build.TotalMass * BikeSim::G, S.Build.TotalMass * BikeSim::G * 0.08, "the wheels carry the weight (N)");
	std::printf("       sag front %.0f of %.0f mm, rear %.0f of %.0f mm\n", S.Wheels[0].Compression * 1000.0, S.Wheels[0].Travel * 1000.0,
		S.Wheels[1].Compression * 1000.0, S.Wheels[1].Travel * 1000.0);

	S.Throttle = 1.0;
	double TUp = -1.0;
	double Peak = 0.0;
	for (int I = 0; I < int(12.0 / Dt); ++I)
	{
		Step(Dt);
		Peak = std::max(Peak, S.PitchAngle);
		if (TUp < 0.0 && S.Speed * 3.6 >= ZeroToKmh) TUp = I * Dt;
		if (S.IsCrashed) break;
	}
	std::printf("       0-%.0f km/h %.2f s; after 12 s %.1f km/h, gear %d, %.0f rpm, most pitch %.1f deg\n", ZeroToKmh, TUp, S.Speed * 3.6, S.Gear, S.Rpm,
		Peak * 180.0 / Pi);
	SIMTEST_CHECK(!S.IsCrashed, "full throttle: still on");
	SIMTEST_CHECK(TUp > 0.5 && TUp < MaxSecs, "pulls away briskly");

	S.Throttle = 0.0;
	for (int I = 0; I < int(20.0 / Dt) && S.Speed > 14.0; ++I) Step(Dt);
	S.Throttle = 0.3;
	S.LeanInput = 0.5;
	double MaxLean = 0.0;
	for (int I = 0; I < int(5.0 / Dt); ++I)
	{
		Step(Dt);
		MaxLean = std::max(MaxLean, S.LeanAngle);
		if (S.IsCrashed) break;
	}
	std::printf("       held lean %.1f deg (peak %.1f) at %.1f km/h\n", S.LeanAngle * 180.0 / Pi, MaxLean * 180.0 / Pi, S.Speed * 3.6);
	SIMTEST_CHECK(!S.IsCrashed, "held lean: still on");
	SIMTEST_CHECK(S.LeanAngle > 0.15 && S.LeanAngle < 0.9, "holds a right lean");

	S.LeanInput = 0.0;
	for (int I = 0; I < int(4.0 / Dt); ++I) Step(Dt);
	SIMTEST_CHECK(!S.IsCrashed && std::fabs(S.LeanAngle) < 0.1, "stands back up");

	S.Throttle = 0.0;
	S.FrontBrake = 0.7;
	S.RearBrake = 0.5;
	for (int I = 0; I < int(10.0 / Dt) && S.Speed > 0.3; ++I) Step(Dt);
	SIMTEST_CHECK(!S.IsCrashed, "brakes to a stop: still on");
	SIMTEST_CHECK(S.Speed < 0.5, "stops");
	S.FrontBrake = S.RearBrake = 0.0;
}
} // namespace

int main()
{
	const double Dt120 = 1.0 / 120.0, Dt240 = 1.0 / 240.0;
	{
		BikeSim S;
		S.Setup(BikeSpec::SpeedTwin1200());
		S.Ray = FlatRay;
		S.Place(V3(0, 0, 0), 0.0);
		Ride("Torque Shed's Speed Twin, its own integrator, 120 Hz (the port is whole)", S, [&](double Dt) { S.Step(Dt); }, Dt120, 96.0, 6.0);
	}

	BikeSpec Mx;
	std::string Error;
	SimTest::Section("Corvano MX data");
	SIMTEST_CHECK(LoadBikeSpec("Data/Bikes/corvano_mx/ride.json", Mx, &Error), "Data/Bikes/corvano_mx/ride.json loads");
	if (!Error.empty()) std::printf("       %s\n", Error.c_str());
	SIMTEST_NEAR(Mx.Trail, 0.118, 0.004, "trail as the model is drawn (m)");
	SIMTEST_NEAR(Mx.TotalMass, 183.0, 0.5, "bike and rider (kg)");
	SIMTEST_CHECK(Mx.GearCount() == 5, "five speeds");

	{
		BikeSim S;
		S.Setup(Mx);
		S.Ray = FlatRay;
		S.Place(V3(0, 0, 0), 0.0);
		Ride("Corvano MX on hard ground, its own integrator, 120 Hz", S, [&](double Dt) { S.Step(Dt); }, Dt120, 60.0, 4.0);
	}
	{
		BikeSim S;
		S.Setup(Mx);
		S.Ray = FlatRay;
		S.ExternalBody = true;
		S.Place(V3(0, 0, 0), 0.0);
		OutsideBody B(S);
		Ride("Corvano MX on an outside body (as Chaos), 240 Hz", S, [&](double Dt) { B.Step(Dt); }, Dt240, 60.0, 4.0);
	}
	{
		// The outside body against the sim's own, side by side from rest on full throttle: the same ride.
		SimTest::Section("Outside body matches the sim's own (5 s, full throttle, 240 Hz)");
		BikeSim A, Bs;
		A.Setup(Mx);
		Bs.Setup(Mx);
		A.Ray = Bs.Ray = FlatRay;
		Bs.ExternalBody = true;
		A.Place(V3(0, 0, 0), 0.0);
		Bs.Place(V3(0, 0, 0), 0.0);
		OutsideBody B(Bs);
		for (int I = 0; I < 480; ++I)
		{
			A.Step(Dt240);
			B.Step(Dt240);
		}
		A.Throttle = Bs.Throttle = 1.0;
		for (int I = 0; I < 1200; ++I)
		{
			A.Step(Dt240);
			B.Step(Dt240);
		}
		Bs.SetBody(B.Com, B.Rot, B.Vel, B.AngVel);
		std::printf("       own %.2f m/s at z %.2f; outside %.2f m/s at z %.2f\n", A.Speed, A.Position.z, Bs.Speed, Bs.Position.z);
		SIMTEST_NEAR(Bs.Speed, A.Speed, std::max(0.5, A.Speed * 0.03), "same speed");
		SIMTEST_NEAR(Bs.Position.z, A.Position.z, std::max(1.0, std::fabs(A.Position.z) * 0.03), "same distance");
	}
	{
		// Grass and gravel: knobblies still pull and stop there; the ground's own grip (wet pasture) is felt.
		BikeSim S;
		S.Setup(Mx);
		S.Ray = FlatRay;
		S.ExternalBody = true;
		GroundSurf = SURF_GRASS;
		GroundGripScale = 0.8;
		S.Place(V3(0, 0, 0), 0.0);
		OutsideBody B(S);
		Ride("Corvano MX on wet grass (grip 0.8), outside body", S, [&](double Dt) { B.Step(Dt); }, Dt240, 50.0, 5.0);
		GroundSurf = SURF_TARMAC;
		GroundGripScale = 1.0;
	}
	// (M4) The person's bought bikes (Tools/bikes/bought/make_rides.py; their models stay on the PC): each rides
	// as every bike must, on an outside body as Chaos runs it.
	{
		struct Bought { const char* Id; double ZeroTo; double Secs; };
		const Bought All[] = {{"kawasaki_kle500", 80.0, 8.0}, {"kawasaki_klr650", 80.0, 8.0}, {"ducati_multistrada_v4", 100.0, 5.0}, {"ktm_1390sa", 100.0, 5.0}};
		for (const Bought& Bt : All)
		{
			BikeSpec Sp;
			std::string Err;
			const std::string Path = std::string("Tools/bikes/bought/") + Bt.Id + "/ride.json";
			const bool bLoaded = LoadBikeSpec(Path, Sp, &Err);
			SIMTEST_CHECK(bLoaded, (Path + " loads " + Err).c_str());
			if (!bLoaded) continue;
			BikeSim S;
			S.Setup(Sp);
			S.Ray = FlatRay;
			S.ExternalBody = true;
			S.Place(V3(0, 0, 0), 0.0);
			OutsideBody B(S);
			Ride((std::string(Bt.Id) + " on hard ground, outside body, 240 Hz").c_str(), S, [&](double Dt) { B.Step(Dt); }, Dt240, Bt.ZeroTo, Bt.Secs);
		}
	}
	{
		// (M8) The starter turns it at a 450's electric-start speed (the voice then plays its healthy crank, not the
		// weak battery's, as it did at 0.3 of idle); a struggling start turns it slower; it fires and idles.
		SimTest::Section("Corvano MX starter");
		BikeSim S;
		S.Setup(Mx);
		S.Ray = FlatRay;
		S.Place(V3(0, 0, 0), 0.0);
		for (int I = 0; I < 240; ++I) S.Step(Dt120);
		S.StopEngine();
		for (int I = 0; I < 600; ++I) S.Step(Dt120);
		SIMTEST_CHECK(S.StartEngine().empty(), "starts");
		for (int I = 0; I < 24; ++I) S.Step(Dt120);
		const double Crank = S.Rpm;
		SIMTEST_CHECK(S.IsStarting(), "still on the starter 0.2 s in");
		SIMTEST_NEAR(Crank, 760.0, 60.0, "cranks at about 760 rpm");
		for (int I = 0; I < 120; ++I) S.Step(Dt120);
		SIMTEST_CHECK(S.EngineOn && !S.IsStarting(), "fired within a second");
		S.StopEngine();
		for (int I = 0; I < 600; ++I) S.Step(Dt120);
		SIMTEST_CHECK(S.StartEngine(1.0).empty(), "a hard start starts too");
		for (int I = 0; I < 24; ++I) S.Step(Dt120);
		const double Slow = S.Rpm;
		SIMTEST_CHECK(Slow < Crank - 80.0 && Slow > 500.0, ("a hard start turns slower (" + std::to_string(int(Slow)) + " rpm)").c_str());
	}
	return SimTest::Finish("bike_ride_test");
}
