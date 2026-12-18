// Off-road (motorbikes M1, Docs/Bikes.md "Off-road"): the Corvano MX on an outside body as Chaos steps it (240 Hz),
// its tyres in soft ground through BikeSoil (the trucks' own wheel in the mud, Data/Sim/Vehicles/_world.json, with
// the knobblies' bite on each ground type, Data/Bikes/dirt.json), in water, and stood up on the pegs.
#include "simtest.h"

#include "Bike/BikeData.h"
#include "Bike/BikeSim.h"
#include "Bike/BikeSoil.h"
#include "Ground/DigMap.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

using namespace TorqueSim;

namespace
{
// Flat ground of one softness and one ground type (Docs/GroundTypes.md ids), with an optional wash of bumps.
struct Field : DeadIronSim::ITerrain
{
	double Soft = 0.1;
	int Type = 1;
	double Bumps = 0.0, Pitch = 1.2;   // bump height (m) and spacing along z
	double Height(double X, double Z) const override
	{
		(void)X;
		return Bumps > 0.0 ? Bumps * 0.5 * (1.0 - std::cos(2.0 * Pi * Z / Pitch)) : 0.0;
	}
	double Softness(double X, double Z) const override { (void)X, (void)Z; return Soft; }
	int Surface(double X, double Z) const override { (void)X, (void)Z; return DeadIronSim::SurfaceGrass; }
	int GroundType(double X, double Z) const override { (void)X, (void)Z; return Type; }
};

RayHit FieldRay(const Field& F, const V3& From, const V3& To)
{
	RayHit H;
	const V3 D = To - From;
	double Prev = 0.0;
	for (int I = 0; I <= 200; ++I)
	{
		const double T = I / 200.0;
		const V3 P = From + D * T;
		if (P.y <= F.Height(P.x, P.z))
		{
			double A = Prev, B = T;
			for (int K = 0; K < 20; ++K)
			{
				const double M = 0.5 * (A + B);
				const V3 Q = From + D * M;
				(Q.y <= F.Height(Q.x, Q.z) ? B : A) = M;
			}
			const V3 Q = From + D * B;
			H.Hit = true;
			H.Position = V3(Q.x, F.Height(Q.x, Q.z), Q.z);
			const double E = 0.05;
			H.Normal = V3(0.0, 1.0, -(F.Height(Q.x, Q.z + E) - F.Height(Q.x, Q.z - E)) / (2 * E)).Normalized();
			H.Surface = SURF_GRASS;
			return H;
		}
		Prev = T;
	}
	return H;
}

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

const double Dt = 1.0 / 240.0;
DeadIronSim::SimWorld World;
DirtTable Dirt;
BikeSpec Mx;

// One ride: the bike on a field, optionally its own soil, water and stance, stepped on the outside body.
struct Ride
{
	BikeSim S;
	OutsideBody* B = nullptr;
	BikeSoil Soil;
	Field F;
	DeadIronSim::FDigMap Dig;
	DirtTable Table = Dirt;
	bool bSoil = true;
	SoilOut Last;
	std::function<bool(double, double, WaterHit&)> Water;
	explicit Ride(const Field& InF, bool bInSoil = true) : F(InF), bSoil(bInSoil)
	{
		S.Setup(Mx);
		S.ExternalBody = true;
		S.Ray = [this](const V3& From, const V3& To) { return FieldRay(F, From, To); };
		if (bSoil) S.Soil = [this](const SoilIn& In, SoilOut& Out) {
			Soil.Step(World, F, &Dig, Table, In, Out);
			if (In.Wheel == 1) Last = Out;
		};
		S.Water = [this](double X, double Z, WaterHit& Out) { return Water ? Water(X, Z, Out) : false; };
		S.Place(V3(0, F.Height(0, 0), 0), 0.0);
		B = new OutsideBody(S);
	}
	~Ride() { delete B; }
	void Run(double Secs, const std::function<void()>& Each = {})
	{
		for (int I = 0; I < int(Secs / Dt); ++I)
		{
			B->Step(Dt);
			if (Each) Each();
		}
	}
};

// Full throttle from rest for Secs: the speed it reaches (m/s), and whether it stayed on.
double PullAway(Ride& R, double Secs)
{
	R.Run(2.0);
	R.S.Throttle = 1.0;
	R.Run(Secs);
	const double V = R.S.Speed;
	R.S.Throttle = 0.0;
	return V;
}
} // namespace

int main()
{
	std::string Err;
	SimTest::Section("data");
	SIMTEST_CHECK(LoadBikeSpec("Data/Bikes/corvano_mx/ride.json", Mx, &Err), "Data/Bikes/corvano_mx/ride.json loads");
	SIMTEST_CHECK(DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the trucks' mud numbers load");
	{
		DeadIronSim::Json J;
		SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Bikes/dirt.json", J, &Err), "Data/Bikes/dirt.json reads");
		Dirt = DirtTable::FromJson(J);
		SIMTEST_CHECK(Dirt.Types.size() >= 17, "every ground type (0 made .. 16 rocky path) has its row");
		SIMTEST_CHECK(Dirt.For(4).SoftLoss < 1.0 && Dirt.For(-1).Bite == Dirt.Default.Bite, "bog's row; no type takes the default");
	}

	SimTest::Section("firm ground: as M0 (the soil changes nothing there)");
	{
		Field Firm;
		Firm.Soft = 0.08;
		Ride A(Firm, false), Bk(Firm, true);
		const double Va = PullAway(A, 5.0), Vb = PullAway(Bk, 5.0);
		std::printf("       5 s full throttle: %.1f m/s without the soil, %.1f with\n", Va, Vb);
		SIMTEST_CHECK(!A.S.IsCrashed && !Bk.S.IsCrashed, "still on");
		SIMTEST_NEAR(Vb, Va, std::max(0.6, Va * 0.06), "firm pasture rides as before");
		SIMTEST_CHECK(Bk.S.Wheels[1].Sink < 0.03, "and barely marks it");
	}

	if (std::getenv("DI_BIKE_SWEEP"))
		for (double Sf : {0.3, 0.54, 0.7, 0.78, 0.86, 0.97})
		{
			Field Fd;
			Fd.Soft = Sf;
			Fd.Type = 4;
			Ride K(Fd), Pl(Fd);
			if (const char* E = std::getenv("DI_BIKE_TYRE")) std::sscanf(E, "%lf,%lf,%lf", &K.Table.Drag, &K.Table.Churn, &K.Table.Bearing);
			Pl.Table.Drag = K.Table.Drag, Pl.Table.Churn = K.Table.Churn, Pl.Table.Bearing = K.Table.Bearing;
			Pl.Table.Default = DirtFeel{1.0, 1.0, 1.0};
			Pl.Table.Types.clear();
			const double Vk = PullAway(K, 6.0), Vp = PullAway(Pl, 6.0);
			std::printf("       soft %.2f: knobbly %.1f m/s (sink %.0f mm, rear grip %.2f peak %.2f drag %.0f churn %.0f, slip %.2f) plain %.1f\n", Sf, Vk, K.S.Wheels[1].Sink * 1000,
				K.Last.Grip, K.Last.PeakSlip, K.Last.Drag, K.Last.Churn, K.S.Wheels[1].Kappa, Vp);
		}
	SimTest::Section("bog: knobblies dig in and pull where a plain tread spins");
	{
		Field Bog;
		Bog.Soft = 0.86;
		Bog.Type = 4;
		Ride K(Bog);
		Ride Plain(Bog);
		Plain.Table.Default = DirtFeel{1.0, 1.0, 1.0};
		Plain.Table.Types.clear();
		double MaxSinkK = 0.0;
		K.Run(2.0);
		K.S.Throttle = 1.0;
		K.Run(6.0, [&] { MaxSinkK = std::max(MaxSinkK, K.S.Wheels[1].Sink); });
		const double Vk = K.S.Speed;
		const double Vp = PullAway(Plain, 6.0);
		Field Firm;
		Firm.Soft = 0.08;
		Ride F(Firm);
		const double Vf = PullAway(F, 6.0);
		std::printf("       6 s full throttle: knobbly %.1f m/s (rear sunk %.0f mm at most), plain tread %.1f, firm %.1f\n", Vk, MaxSinkK * 1000.0, Vp,
			Vf);
		SIMTEST_CHECK(!K.S.IsCrashed, "knobbly: still on");
		SIMTEST_CHECK(Vk > 4.0, "knobbly: gets going across the bog");
		SIMTEST_CHECK(Vk > Vp + 0.3, "faster than a plain tread there");
		SIMTEST_CHECK(Vk < Vf * 0.9, "but the bog holds it back against firm ground");
		SIMTEST_CHECK(MaxSinkK > 0.02, "the back wheel sinks in");
		int Pressed = 0;
		for (double Z = -1.0; Z > K.S.Position.z + 1.0; Z -= 0.5)
			if (K.Dig.DepthAt(0.0, Z) > 0.005) ++Pressed;
		std::printf("       rut: %d of the half-metres it rode over pressed\n", Pressed);
		SIMTEST_CHECK(Pressed > 3, "and leaves a rut the trucks will feel");
	}

	SimTest::Section("a ford: the water holds it back, the current pushes it, the airbox drowns it");
	{
		Field Firm;
		Firm.Soft = 0.15;
		Ride R(Firm);
		double Surface = 0.3;
		V3 Current(1.5, 0.0, 0.0);
		R.Water = [&](double X, double Z, WaterHit& Out) {
			(void)X;
			if (Z > -6.0) return false;   // (the ford starts 6 m ahead)
			Out.Surface = Surface;
			Out.Depth = Surface;
			Out.Current = Current;
			return true;
		};
		R.Run(2.0);
		R.S.Throttle = 0.6;
		double MostDrag = 0.0, Push = 0.0;
		bool Wet = false;
		R.Run(5.0, [&] {
			if (R.S.Wheels[0].Wading > 0.0) Wet = true;
			MostDrag = std::max(MostDrag, -R.S.WaterForce.z * -1.0 < 0 ? 0.0 : R.S.WaterForce.z);
			Push = std::max(Push, R.S.WaterForce.x);
		});
		std::printf("       through 0.3 m: most drag back %.0f N, most push downstream %.0f N, %.1f m/s, x %.2f m\n", MostDrag, Push, R.S.Speed,
			R.S.Position.x);
		SIMTEST_CHECK(Wet, "the wheels went in");
		SIMTEST_CHECK(MostDrag > 20.0, "the water holds it back");
		SIMTEST_CHECK(Push > 5.0, "the current pushes it downstream");
		SIMTEST_CHECK(R.S.EngineOn && !R.S.Drowned, "a knee-deep ford: the engine runs on");
		Surface = 1.1;
		R.Run(1.0);
		SIMTEST_CHECK(R.S.Drowned && !R.S.EngineOn, "over the airbox: the engine drowns");
		SIMTEST_CHECK(!R.S.StartEngine().empty(), "and won't start");
		R.S.Place(V3(0, 0, 0), 0.0);
		SIMTEST_CHECK(!R.S.Drowned, "fetched home, it is dried out");
	}

	SimTest::Section("standing on the pegs: the legs soak the bumps");
	{
		Field Rough;
		Rough.Soft = 0.1;
		Rough.Bumps = 0.06;
		Rough.Pitch = 1.3;
		double Spread[2] = {0, 0};
		bool Off[2] = {false, false};
		for (int Up = 0; Up < 2; ++Up)
		{
			Ride R(Rough);
			R.S.Standing = Up == 1;
			R.Run(2.0);
			R.S.Throttle = 0.5;
			R.Run(3.0);
			// The rider's body up and down: the bike's own, and (standing) theirs on their legs.
			double Sum = 0.0, Sum2 = 0.0;
			int N = 0;
			R.S.Throttle = 0.35;
			R.Run(4.0, [&] {
				const double V = R.S.LinearVelocity.y + (Up ? R.S.RiderBobVel : 0.0);
				Sum += V;
				Sum2 += V * V;
				++N;
			});
			Spread[Up] = std::sqrt(std::max(0.0, Sum2 / N - (Sum / N) * (Sum / N)));
			Off[Up] = R.S.IsCrashed;
			std::printf("       %s: the rider's body moves up and down %.3f m/s (rms) at %.1f m/s\n", Up ? "standing" : "seated", Spread[Up], R.S.Speed);
		}
		SIMTEST_CHECK(!Off[0] && !Off[1], "still on, both ways");
		SIMTEST_CHECK(Spread[1] < Spread[0] * 0.85, "stood up, the rider is shaken less");
	}
	return SimTest::Finish("bike_dirt_test");
}
