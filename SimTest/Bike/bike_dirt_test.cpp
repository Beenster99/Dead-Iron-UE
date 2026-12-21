// Off-road (motorbikes M1, Docs/Bikes.md "Off-road"): the Corvano MX on an outside body as Chaos steps it (240 Hz),
// its tyres in soft ground through BikeSoil (the trucks' own wheel in the mud, Data/Sim/Vehicles/_world.json, with
// the knobblies' bite on each ground type, Data/Bikes/dirt.json), in water, and stood up on the pegs.
#include "simtest.h"

#include "Bike/BikeData.h"
#include "Bike/BikeSim.h"
#include "Bike/BikeSoil.h"
#include "Mud/MudFling.h"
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
	double Side = 0.0;                 // a slope across (rise per m of x)
	double Rough = 0.0, Ph = 0.0;      // uneven both ways: waves this high (m) across and along, and where they start
	double CrestZ = -1e9, Drop = 0.0;  // past CrestZ (ahead is -z) the ground falls away, Drop per m
	double Step = 0.0, SlopeFor = 1e9; // a sheer drop at CrestZ, and the slope stops (flat again) after SlopeFor m
	double Height(double X, double Z) const override
	{
		const double Waves = Rough > 0.0 ? Rough * (std::sin(1.3 * X + 0.7 * Z + Ph) + std::sin(0.6 * X - 1.1 * Z + 2.0 * Ph) + 0.5 * std::sin(2.1 * X + 1.9 * Z + 3.0 * Ph)) : 0.0;
		return Waves + Side * X + (Z < CrestZ ? -Step - Drop * std::min(CrestZ - Z, SlopeFor) : 0.0) + (Bumps > 0.0 ? Bumps * 0.5 * (1.0 - std::cos(2.0 * Pi * Z / Pitch)) : 0.0);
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
			H.Normal = V3(-(F.Height(Q.x + E, Q.z) - F.Height(Q.x - E, Q.z)) / (2 * E), 1.0, -(F.Height(Q.x, Q.z + E) - F.Height(Q.x, Q.z - E)) / (2 * E)).Normalized();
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
	// Optional: the actor's Chaos shapes (DIBike SetupBody: the frame box, the wheels' stops at full travel) as hard
	// contacts on the surveyed surface (Hard returns its height), as the landscape meets them in the game.
	std::function<double(double, double)> Hard;
	double Dug = 0.0;   // (the stops' allowance for a tyre dug in: dirt.json's maxSink, as DIBike sizes them)
	double MostHardN = 0.0, LeastGap = 1e9;
	int LeastAt = -1;
	void HardContacts(double Dt)
	{
		if (!Hard) return;
		const BikeSpec& Sp = S.Build;
		const V3 Bc = S.BodyCom();
		auto Body = [&](double X, double Z) { return V3(0.0, Z - Sp.RearRadius, Sp.Wheelbase * 0.5 - X); };
		struct Probe { V3 P; double R; };
		std::vector<Probe> Ps;
		for (double X : {0.40, 1.12})
			for (double Y : {-0.14, 0.14}) Ps.push_back({Body(X, 0.30 + Dug) + V3(Y, 0.0, 0.0), 0.0});
		Ps.push_back({V3(0.0, 0.0, -Sp.Wheelbase * 0.5) + Sp.ForkPath * Sp.FrontTravel, Sp.FrontRadius - Dug - 0.03});
		Ps.push_back({Sp.RearAxleAt(Sp.RearTravel), Sp.RearRadius - Dug - 0.03});
		const double M = Sp.TotalMass;
		const V3 I = Sp.Inertia;
		for (size_t K = 0; K < Ps.size(); ++K)
		{
			const Probe& Pr = Ps[K];
			const V3 Arm = Rot * (Pr.P - Bc);
			const V3 W = Com + Arm;
			const double Pen = Hard(W.x, W.z) - (W.y - Pr.R);
			if (-Pen < LeastGap) LeastGap = -Pen, LeastAt = int(K);
			if (Pen <= 0.0) continue;
			const V3 Pv = Vel + AngVel.Cross(Arm);
			const double Fy = std::max(0.0, 4.0e5 * Pen - 8.0e3 * Pv.y);
			const V3 F(-Pv.x * 0.3 * Fy / std::max(0.5, std::abs(Pv.x) + std::abs(Pv.z)), Fy, -Pv.z * 0.3 * Fy / std::max(0.5, std::abs(Pv.x) + std::abs(Pv.z)));
			MostHardN = std::max(MostHardN, Fy);
			Vel += F / M * Dt;
			const V3 L = Rot.Transposed() * Arm.Cross(F);
			AngVel += Rot * V3(L.x / I.x, L.y / I.y, L.z / I.z) * Dt;
		}
	}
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
		HardContacts(Dt);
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

	SimTest::Section("deep bog (deformable mud on): the back wheel digs in no deeper than the bike can take");
	{
		Field Bog;
		Bog.Soft = 0.95;
		Bog.Type = 4;
		Ride R(Bog);
		DeadIronSim::FDigConfig Deep;
		Deep.bDeep = true;
		R.Dig = DeadIronSim::FDigMap(Deep);
		R.S.Standing = true;
		R.Run(2.0);
		R.S.Throttle = 1.0;
		double MostDug = 0.0, LeastLoad = 1e9;
		R.Run(8.0, [&] {
			MostDug = std::max(MostDug, R.Soil.State(1).Sink);
			if (R.S.Wheels[1].Contact) LeastLoad = std::min(LeastLoad, R.S.Wheels[1].Load);
		});
		std::printf("       8 s flat out, stood up: dug in %.0f mm at most, %.1f m/s, back wheel's least load %.0f N%s\n", MostDug * 1000.0, R.S.Speed,
			LeastLoad, R.S.IsCrashed ? ", DOWN" : "");
		SIMTEST_CHECK(MostDug <= Dirt.MaxSink + 0.005, "no deeper than dirt.json's maxSink");
		SIMTEST_CHECK(!R.S.IsCrashed, "still on");
		SIMTEST_CHECK(R.S.Speed > 2.0, "and it gets through, not beached");
	}

	SimTest::Section("into a bog at speed (as the game's bike test): half throttle on firm ground, then stood up flat out in the bog, its Chaos frame box and wheel stops meeting the hard ground under the mud");
	{
		for (double Bm : {0.0, 0.03, 0.08})
		for (double Sf : {0.86, 0.95})
		{
		Field Ground;
		Ground.Soft = 0.15;
		Ground.Bumps = Bm;
		Ride R(Ground);
		R.B->Hard = [&R](double X, double Z) { return R.F.Height(X, Z); };
		R.B->Dug = Dirt.MaxSink;
		DeadIronSim::FDigConfig Deep;
		Deep.bDeep = true;
		R.Dig = DeadIronSim::FDigMap(Deep);
		R.Run(2.0);
		R.S.Throttle = 0.5;
		R.Run(5.0);
		const double In = R.S.Speed;
		R.F.Soft = Sf;
		R.F.Type = 4;
		R.S.Standing = true;
		R.S.Throttle = 1.0;
		double Least = 1e9, MostPitch = 0.0, MostLean = 0.0, DownAt = -1.0, T = 0.0;
		R.Run(5.0, [&] {
			T += Dt;
			Least = std::min(Least, R.S.Speed);
			const V3 Fwd = R.S.Basis * V3(0, 0, -1), Up = R.S.Basis * V3(0, 1, 0);
			MostPitch = std::max(MostPitch, std::abs(std::asin(std::clamp(Fwd.y, -1.0, 1.0))) * 180.0 / Pi);
			MostLean = std::max(MostLean, std::acos(std::clamp(Up.y, -1.0, 1.0)) * 180.0 / Pi);
			if (R.S.IsCrashed && DownAt < 0.0) DownAt = T;
		});
		std::printf("       bumps %.2f soft %.2f: ", Bm, Sf);
		std::printf("in at %.1f m/s: slowest %.1f, now %.1f m/s, most pitch %.0f deg, most tilt %.0f deg%s\n", In, Least, R.S.Speed, MostPitch,
			MostLean, DownAt >= 0.0 ? ", DOWN" : "");
		if (DownAt >= 0.0) std::printf("       came off %.2f s in\n", DownAt);
		std::printf("       most hard contact %.0f N, least gap %.0f mm (%s)\n", R.B->MostHardN, R.B->LeastGap * 1000.0,
			R.B->LeastAt < 4 ? "frame box" : R.B->LeastAt == 4 ? "front stop" : "rear stop");
		SIMTEST_CHECK(!R.S.IsCrashed, "still on");
		SIMTEST_CHECK(R.S.Speed > 2.0, "and still going");
		SIMTEST_CHECK(R.B->LeastGap > 0.06, "its Chaos shapes stay clear of the hard ground under the mud (room for the land's own lumps)");
		}
	}

	SimTest::Section("off a crest at speed (M2): the rider sets the bike to the line it flies, and lands it");
	{
		auto Crest = [&](double Drop, double Assist, double Thr, double& MostPitch) {
			Field G;
			G.Soft = 0.15;
			Ride R(G);
			R.S.Assist = Assist;
			R.Run(2.0);
			R.S.Throttle = 0.5;
			R.Run(5.0);
			const double In = R.S.Speed;
			R.F.CrestZ = R.S.Position.z - 0.5;
			R.F.Drop = Drop;
			R.S.Throttle = Thr;
			MostPitch = 0.0;
			R.Run(4.0, [&] { MostPitch = std::max(MostPitch, std::abs(R.S.PitchAngle) * 180.0 / Pi); });
			std::printf("       %.0f%% drop at %.1f m/s, realism assist %.1f, throttle %.1f: most pitch %.0f deg, now %.1f m/s%s\n", Drop * 100.0, In, Assist, Thr,
				MostPitch, R.S.Speed, R.S.IsCrashed ? ", DOWN" : "");
			return !R.S.IsCrashed;
		};
		double P = 0.0;
		for (double Drop : {0.15, 0.2, 0.3})
			for (double Thr : {1.0, 0.0})
			{
				SIMTEST_CHECK(Crest(Drop, 0.7, Thr, P), "default assist: still on");
				SIMTEST_CHECK(Crest(Drop, 0.5, Thr, P), "half assist: still on");
			}
		{
			// (The 0.20.2 bike test's fall: over a crest flat out at 20 m/s and into a bog, stood up.)
			Field G;
			G.Soft = 0.15;
			Ride R(G);
			R.S.Assist = 0.7;
			R.Run(2.0);
			R.S.Throttle = 0.5;
			R.Run(5.0);
			R.F.CrestZ = R.S.Position.z - 0.5;
			R.F.Drop = 0.2;
			R.F.Soft = 0.86;
			R.F.Type = 4;
			R.S.Standing = true;
			R.S.Throttle = 1.0;
			double Tt = 0.0;
			R.Run(5.0, [&] {
				Tt += Dt;
				if (std::getenv("DI_TRACE") && int(Tt / Dt) % 12 == 0 && Tt < 2.0)
					std::printf("         t %.2f v %.1f vy %.2f pitch %.1f lean %.1f comp %.0f/%.0f sink %.0f/%.0f touch %d%d drag %.0f\n", Tt, R.S.Speed, R.B->Vel.y,
						R.S.PitchAngle * 180.0 / Pi, R.S.LeanAngle * 180.0 / Pi, R.S.Wheels[0].Compression * 1000, R.S.Wheels[1].Compression * 1000,
						R.S.Wheels[0].Sink * 1000, R.S.Wheels[1].Sink * 1000, int(R.S.Wheels[0].Contact), int(R.S.Wheels[1].Contact), R.Last.Drag);
			});
			std::printf("       over a 20%% crest into a bog, stood up flat out: %.1f m/s%s\n", R.S.Speed, R.S.IsCrashed ? ", DOWN" : "");
			SIMTEST_CHECK(!R.S.IsCrashed, "over a crest into a bog flat out (the 0.20.2 bike test): still on");
		}
		Crest(0.2, 0.0, 1.0, P);
		std::printf("       (full sim: the landing is the rider's own, by weight and throttle)\n");
	}

	SimTest::Section("landings (M2): to flat from a small drop, a big drop onto a downslope, too big to flat, crossed up");
	{
		// Throttle 0.5 to about 10 m/s, then off a sheer ledge Step m high onto ground falling Drop per m for SlopeFor m.
		// Whip: lean held this long in the air (s; < 0 all the way down). MostOff: the most it turned off its line (deg).
		double Whip = 0.0, MostOff = 0.0;
		auto Ledge = [&](double Step, double Drop, double SlopeFor, bool Stand, double Kick, BikeSim*& Out, Ride*& Keep) {
			Field G;
			G.Soft = 0.15;
			Keep = new Ride(G);
			Ride& R = *Keep;
			R.S.Assist = 0.7;
			R.S.Standing = Stand;
			R.Run(2.0);
			R.S.Throttle = 0.5;
			R.Run(4.0);
			const double In = R.S.Speed;
			R.F.CrestZ = R.S.Position.z - 0.5;
			R.F.Step = Step;
			R.F.Drop = Drop;
			R.F.SlopeFor = SlopeFor;
			bool Kicked = false, Up = false, Down = false;
			double Air = 0.0;
			MostOff = 0.0;
			R.Run(4.0, [&] {
				const bool Off = !R.S.Wheels[0].Contact && !R.S.Wheels[1].Contact;
				if (!Kicked && Off) { Kicked = true; R.B->AngVel.y += Kick; }
				if (Off && !Down) { Up = true; Air += Dt; }
				if (Up && !Off && !Down && std::getenv("DI_TRACE")) std::printf("         landed: lean %.0f deg, air %.2f s\n", R.S.LeanAngle * 180.0 / Pi, Air);
				if (Up && !Off) Down = true;
				R.S.LeanInput = Whip != 0.0 && Up && (Whip < 0.0 ? !Down : Air < Whip) ? 1.0 : 0.0;
				if (Up && !Down)
				{
					V3 Go = R.S.LinearVelocity, Pt = R.S.Basis * V3(0, 0, -1);
					Go.y = Pt.y = 0.0;
					if (Go.Length() > 1.0) MostOff = std::max(MostOff, std::acos(std::clamp(Go.Normalized().Dot(Pt.Normalized()), -1.0, 1.0)) * 180.0 / Pi);
				}
			});
			std::printf("       %.1f m ledge, then %.0f%% down for %.0f m, %s at %.1f m/s%s: into the ground %.1f m/s, %.0f deg off line%s\n", Step, Drop * 100.0,
				std::min(SlopeFor, 99.0), Stand ? "stood" : "sat", In, Kick != 0.0 ? ", yawed in the air" : "", R.S.LastLandInto, R.S.LastLandSlip * 180.0 / Pi,
				R.S.IsCrashed ? (R.S.LandedOff ? ", OFF (landing)" : ", DOWN") : "");
			Out = &R.S;
		};
		BikeSim* S = nullptr;
		Ride* R = nullptr;
		Ledge(1.2, 0.0, 0.0, true, 0.0, S, R);
		SIMTEST_CHECK(!S->IsCrashed, "a metre-odd drop to flat, stood up: ridden out");
		delete R;
		Ledge(1.2, 0.0, 0.0, false, 0.0, S, R);
		SIMTEST_CHECK(!S->IsCrashed, "and sitting down");
		delete R;
		Ledge(4.5, 0.0, 0.0, true, 0.0, S, R);
		SIMTEST_CHECK(S->IsCrashed && S->LandedOff, "4.5 m to flat: too hard, off");
		delete R;
		Ledge(0.5, 0.4, 200.0, true, 0.0, S, R);   // (off the lip at 18 m/s it falls about 11 m, landing on the slope)
		SIMTEST_CHECK(!S->IsCrashed, "a big jump onto a steep downslope landing: ridden out");
		delete R;
		Ledge(2.5, 0.0, 0.0, true, 1.5, S, R);
		SIMTEST_CHECK(!S->IsCrashed, "knocked sideways in the air: the rider brings it straight for the landing");
		delete R;
		// (Whips: off a 2.5 m ledge at 18 m/s, about 0.7 s up.)
		Whip = 0.35;
		Ledge(2.5, 0.0, 0.0, true, 0.0, S, R);
		std::printf("       whipped for 0.35 s: turned %.0f deg off its line\n", MostOff);
		SIMTEST_CHECK(MostOff > 15.0, "a whip: leaning in the air throws it sideways");
		SIMTEST_CHECK(!S->IsCrashed, "and let go, it's brought back straight for the landing");
		delete R;
		Whip = -1.0;
		Ledge(2.5, 0.0, 0.0, true, 0.0, S, R);
		std::printf("       whipped all the way down: turned %.0f deg off its line\n", MostOff);
		SIMTEST_CHECK(S->IsCrashed, "held whipped into the landing, crossed up: off");
		delete R;
		Whip = 0.0;
	}

	SimTest::Section("wheelies and stoppies on dirt (M2): weight back on the gas brings the front up and holds it; weight forward on the front brake lifts the back");
	{
		auto Start = [&](Ride& R) {
			R.S.Assist = 0.7;
			R.S.Standing = true;
			R.Run(2.0);
			R.S.Throttle = 0.35;
			R.Run(3.0);
		};
		for (int Type : {0, 1, 4})
		{
			// (0 a made track, 1 pasture, 4 bog: the trucks' ground types.)
			Field G;
			G.Soft = Type == 4 ? 0.55 : (Type == 0 ? 0.05 : 0.15);
			G.Type = Type;
			for (double Shift : {-0.5, -0.8})
			{
				Ride R(G);
				Start(R);
				const double In = R.S.Speed;
				R.S.BodyShift = Shift;
				R.S.Throttle = 1.0;
				double Up = 0.0, MostUp = 0.0;
				R.Run(4.0, [&] {
					if (!R.S.Wheels[0].Contact && R.S.Wheels[1].Contact) Up += Dt;
					MostUp = std::max(MostUp, R.S.PitchAngle * 180.0 / Pi);
				});
				std::printf("       ground type %d, weight %.1f, flat out from %.1f m/s: front up %.1f s of 4, most %.0f deg, now %.1f m/s%s\n", Type, Shift, In, Up, MostUp,
					R.S.Speed, R.S.IsCrashed ? ", DOWN (looped)" : "");
				// (Right back and flat out it loops, as Torque Shed has it: "asked for, nothing holds it up". Half back holds.)
				if (Shift > -0.6) SIMTEST_CHECK(!R.S.IsCrashed, "a wheelie on dirt, weight half back: not looped");
				if (Shift > -0.6 && Type != 4) SIMTEST_CHECK(Up > 3.0, "and the front stays up");
			}
			Ride R(G);
			Start(R);
			R.S.Throttle = 0.6;
			R.Run(2.0);
			const double In = R.S.Speed;
			R.S.Throttle = 0.0;
			R.S.BodyShift = 0.6;
			R.S.FrontBrake = 0.9;
			double Back = 0.0, MostDown = 0.0;
			R.Run(3.0, [&] {
				if (R.S.Wheels[0].Contact && !R.S.Wheels[1].Contact) Back += Dt;
				MostDown = std::max(MostDown, -R.S.PitchAngle * 180.0 / Pi);
			});
			std::printf("       a stoppie from %.1f m/s: back up %.2f s, most %.0f deg, now %.1f m/s%s\n", In, Back, MostDown, R.S.Speed, R.S.IsCrashed ? ", DOWN" : "");
			SIMTEST_CHECK(!R.S.IsCrashed, "a stoppie on dirt: not over the bars");
			if (Type == 0) SIMTEST_CHECK(Back > 0.2, "and on a made track the back comes up");
		}
	}

	SimTest::Section("braking from speed on a camber (as the game's bike test before its bog): the front stops it, a locked back steps out");
	{
		auto Brake = [&](double Fb, double Rb, double& MostYaw) {
			Field G;
			G.Soft = 0.15;
			G.Side = 0.08;   // (about 5 degrees across, as the estate's runs are)
			G.Bumps = 0.02;
			Ride R(G);
			R.Run(2.0);
			R.S.Throttle = 0.5;
			R.Run(5.0);
			const double In = R.S.Speed;
			R.S.Throttle = 0.0;
			R.S.FrontBrake = Fb;
			R.S.RearBrake = Rb;
			MostYaw = 0.0;
			double Tt = 0.0;
			R.Run(6.0, [&] {
				MostYaw = std::max(MostYaw, std::abs(R.B->AngVel.y));
				Tt += Dt;
				if (std::getenv("DI_TRACE") && int(Tt / Dt) % 12 == 0 && Tt < 3.0)
				{
					V3 Go = R.S.LinearVelocity, Pt = R.S.Basis * V3(0, 0, -1);
					Go.y = Pt.y = 0.0;
					const double Off = Go.Length() > 0.5 ? std::acos(std::clamp(Go.Normalized().Dot(Pt.Normalized()), -1.0, 1.0)) * 180.0 / Pi : 0.0;
					std::printf("         t %.2f v %.1f yaw %.2f off %.0f lean %.1f rear w %.1f\n", Tt, R.S.Speed, R.B->AngVel.y, Off, R.S.LeanAngle * 180.0 / Pi, R.S.Wheels[1].Omega);
				}
			});
			std::printf("       brakes %.1f front / %.1f back from %.1f m/s: now %.1f, most yaw rate %.2f rad/s%s\n", Fb, Rb, In, R.S.Speed, MostYaw,
				R.S.IsCrashed ? ", DOWN" : "");
			return !R.S.IsCrashed && std::abs(R.S.Speed) < 1.0;
		};
		double YawFront = 0.0, YawBack = 0.0;
		SIMTEST_CHECK(Brake(0.5, 0.0, YawFront), "the front brake alone stops it, still on");
		SIMTEST_CHECK(Brake(0.0, 0.4, YawBack), "the back brake alone stops it, still on, the skid theirs to ride");
		SIMTEST_CHECK(YawBack > 0.5 && YawBack > YawFront * 5.0, "but it steps out downhill first (the skid, M1)");
		double YawBoth = 0.0;
		Brake(0.4, 0.4, YawBoth);
		// (Open: both brakes hard on a camber, the light back locks, steps out and spins a hands-off rider round. An eased back
		// brake (tried in M2) didn't save it: the front brake on a leaning bike pulls it down. A rider's catch here is still to do.)
		std::printf("       (both brakes hard on a camber: a hands-off rider isn't saved yet)\n");
	}

	SimTest::Section("into a bog from 7 m/s on a camber, stood up flat out (the game's bike test bog step)");
	{
		Field G;
		G.Soft = 0.15;
		G.Side = 0.08;
		G.Bumps = 0.02;
		Ride R(G);
		DeadIronSim::FDigConfig Deep;
		Deep.bDeep = true;
		R.Dig = DeadIronSim::FDigMap(Deep);
		R.Run(2.0);
		R.S.Throttle = 0.5;
		R.Run(5.0);
		R.S.Throttle = 0.0;
		R.S.FrontBrake = 0.5;
		for (int K = 0; K < 2400 && R.S.Speed > 7.0; ++K) R.Run(Dt);
		R.S.FrontBrake = 0.0;
		const double In = R.S.Speed;
		R.F.Soft = 0.86;
		R.F.Type = 4;
		R.S.Standing = true;
		R.S.Throttle = 1.0;
		double MostLean = 0.0, MostYaw = 0.0;
		R.Run(5.0, [&] {
			MostLean = std::max(MostLean, std::abs(R.S.LeanAngle) * 180.0 / Pi);
			MostYaw = std::max(MostYaw, std::abs(R.B->AngVel.y));
		});
		std::printf("       in at %.1f m/s: %.1f m/s after 5 s, most lean %.0f deg, most yaw rate %.2f%s\n", In, R.S.Speed, MostLean, MostYaw, R.S.IsCrashed ? ", DOWN" : "");
		SIMTEST_CHECK(!R.S.IsCrashed, "still on");
		SIMTEST_CHECK(R.S.Speed > 2.0, "and going");
	}

	SimTest::Section("braking on rough slopes, then flat out into a bog (the game's bike test on uneven ground): the front brake doesn't pull it over");
	{
		unsigned Seed = 77u;
		auto Draw = [&Seed](double Lo, double Hi) {
			Seed = Seed * 1664525u + 1013904223u;
			return Lo + (Hi - Lo) * ((Seed >> 8) / 16777216.0);
		};
		const char* Many = std::getenv("DI_BIKE_CROOKED");
		const int Rides = Many ? std::atoi(Many) : 200;
		int Braking = 0, InBog = 0, Far = 0;
		for (int N = 0; N < Rides; ++N)
		{
			Field G;
			G.Soft = 0.1;
			G.Side = Draw(-0.15, 0.15);
			G.Rough = Draw(0.0, 0.06);
			G.Ph = Draw(0.0, 2.0 * Pi);
			G.Drop = Draw(-0.12, 0.12);
			const double Ground = Draw(0.35, 0.6), For = Draw(2.0, 5.0);
			Ride R(G);
			R.S.Assist = 0.7;   // (the game's default)
			DeadIronSim::FDigConfig Deep;
			Deep.bDeep = true;
			R.Dig = DeadIronSim::FDigMap(Deep);
			R.Run(1.0);
			R.S.Throttle = 0.5;
			R.Run(For);
			R.F.Soft = Ground;
			R.S.Throttle = 0.0;
			R.S.FrontBrake = 0.5;
			for (int K = 0; K < 2400 && R.S.Speed > 7.0 && !R.S.IsCrashed; ++K) R.Run(Dt);
			if (R.S.IsCrashed || R.S.Speed > 7.0)
			{
				++Braking;
				continue;
			}
			Far += std::abs(R.S.LeanAngle) > 20.0 * Pi / 180.0;
			R.S.FrontBrake = 0.0;
			R.F.Soft = 0.86;
			R.F.Type = 4;
			R.S.Standing = true;
			R.S.Throttle = 1.0;
			R.Run(4.0);
			InBog += R.S.IsCrashed;
		}
		std::printf("       %d rides: %d fell (or never slowed) braking, %d met the bog past 20 degrees over, %d fell in it\n", Rides, Braking, Far, InBog);
		SIMTEST_CHECK((Braking + InBog) * 25 <= Rides, "still on 24 times in 25");
	}

	SimTest::Section("into a bog from 7 m/s crooked (as the game's bike test met it on Si-Beast, 20 Dec): leaning, the bars turned, rolling, the back wheel off the ground, sliding");
	{
		// (The fall: 8 degrees over to the left, the bars 0.28 rad that way, the back wheel in the air and pitching, straight
		// from the front brake to flat out. Entries drawn round that, the same ones every time.)
		unsigned Seed = 20261220u;
		auto Draw = [&Seed](double Lo, double Hi) {
			Seed = Seed * 1664525u + 1013904223u;
			return Lo + (Hi - Lo) * ((Seed >> 8) / 16777216.0);
		};
		const char* Many = std::getenv("DI_BIKE_CROOKED");
		const int Rides = Many ? std::atoi(Many) : 200;
		int Falls = 0;
		for (int N = 0; N < Rides; ++N)
		{
			const double LeanDeg = Draw(-12, 12), Bars = Draw(-0.3, 0.3), RollDeg = Draw(-40, 40), YawDeg = Draw(-30, 30), PitchDeg = Draw(-75, 75);
			const double NoseDeg = Draw(-6, 0), OffDeg = Draw(-10, 10), Up = Draw(0.0, 0.08), Vy = Draw(-0.7, 0.3), Side = Draw(-0.12, 0.12), Fall = Draw(-0.1, 0.1);
			Field G;
			G.Soft = 0.15;
			G.Side = Side;
			G.Bumps = 0.02;
			Ride R(G);
			DeadIronSim::FDigConfig Deep;
			Deep.bDeep = true;
			R.Dig = DeadIronSim::FDigMap(Deep);
			R.Run(1.5);
			R.S.Throttle = 0.5;
			R.Run(3.0);
			R.S.Throttle = 0.0;
			R.S.FrontBrake = 0.5;
			for (int K = 0; K < 2400 && R.S.Speed > 7.0; ++K) R.Run(Dt);
			R.S.FrontBrake = 0.0;
			const double Rad = Pi / 180.0;
			const V3 Ahead = (R.B->Rot * V3(0, 0, -1)).Normalized(), Right = (R.B->Rot * V3(1, 0, 0)).Normalized();
			R.B->Rot = M3::AxisAngle(UP, OffDeg * Rad) * M3::AxisAngle(Right, NoseDeg * Rad) * M3::AxisAngle(Ahead, LeanDeg * Rad - R.S.LeanAngle) * R.B->Rot;
			R.B->Com.y += Up;
			R.B->Vel.y = Vy;
			R.B->AngVel = Ahead * (RollDeg * Rad) + Right * (PitchDeg * Rad) + UP * (YawDeg * Rad);
			R.S.Steer = Bars;
			R.F.CrestZ = R.S.Position.z;
			R.F.Drop = Fall;
			R.F.Soft = 0.86;
			R.F.Type = 4;
			R.S.Standing = true;
			R.S.Throttle = 1.0;
			double MostLean = 0.0, MostYaw = 0.0, DownAt = -1.0, T = 0.0;
			R.Run(4.0, [&] {
				T += Dt;
				if (R.S.IsCrashed) { if (DownAt < 0.0) DownAt = T; return; }
				MostLean = std::max(MostLean, std::abs(R.S.LeanAngle) / Rad);
				MostYaw = std::max(MostYaw, std::abs(R.B->AngVel.y));
			});
			Falls += DownAt >= 0.0;
			if (Many || DownAt >= 0.0)
				std::printf("       ride %d: lean %.1f bars %.2f roll %.0f yaw %.0f pitch %.0f nose %.1f off %.1f up %.3f vy %.2f side %.3f fall %.3f -> most %.0f deg, yaw rate %.2f, %.1f m/s, down %.2f\n", N, LeanDeg,
					Bars, RollDeg, YawDeg, PitchDeg, NoseDeg, OffDeg, Up, Vy, Side, Fall, MostLean, MostYaw, R.S.Speed, DownAt);
		}
		std::printf("       %d falls in %d\n", Falls, Rides);
		// (Not every one: the most sideways of these throw a real rider too. It was more than half of them.)
		SIMTEST_CHECK(Falls * 20 <= Rides, "met crooked, the rider gathers it up: still on 19 times in 20");
	}

	SimTest::Section("a shallow puddle or burn edge at speed: it holds the bike back, it doesn't throw the rider");
	{
		for (double Deep : {0.03, 0.08, 0.15, 0.22})
			for (double Thr : {0.12, 0.3, 0.5, 1.0})
			{
				Field Firm;
				Firm.Soft = 0.15;
				Ride R(Firm);
				R.Run(2.0);
				R.S.Throttle = Thr;
				R.Run(Thr > 0.9 ? 3.0 : 5.0);
				const double In = R.S.Speed;
				const double At = R.S.Position.z - 3.0;
				R.Water = [&](double X, double Z, WaterHit& Out) {
					(void)X;
					if (Z > At || Z < At - 8.0) return false;   // (8 m of water, 3 m ahead)
					Out.Surface = Deep;
					Out.Depth = Deep;
					return true;
				};
				double Least = 1e9, MostLean = 0.0, MostPitch = 0.0;
				R.Run(3.0, [&] {
					Least = std::min(Least, R.S.Speed);
					MostLean = std::max(MostLean, std::abs(R.S.LeanAngle) * 180.0 / Pi);
					const V3 F = R.S.Basis * V3(0, 0, -1);
					MostPitch = std::max(MostPitch, std::abs(std::asin(std::clamp(F.y, -1.0, 1.0))) * 180.0 / Pi);
				});
				std::printf("       %.0f mm at %.1f m/s (throttle %.1f): slowest %.1f m/s, most lean %.0f, most pitch %.0f%s\n", Deep * 1000.0, In, Thr, Least,
					MostLean, MostPitch, R.S.IsCrashed ? ", DOWN" : "");
				// (Puddles and 15 cm at any speed, the rider bracing back (M2); a burn crossing's 22 cm up to about 40 km/h.
				// Flat out into 22 cm still throws a hands-off rider over the bars, as it would a real one.)
				if (Deep < 0.2 || Thr < 0.4) SIMTEST_CHECK(!R.S.IsCrashed, "still on");
				if (Deep > 0.1 && In > 8.0) SIMTEST_CHECK(Least < In - 1.0, "and the water holds it back");
			}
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
	SimTest::Section("roost: the back tyre throws the mud it spins in (Sim/Mud/MudFling, as the trucks')");
	{
		// The bits the back tyre throws in 5 s: pulling away flat out on a bog, and on a dry firm track.
		auto Throw = [](double Soft, int Type, double Gas, double& Slip) {
			Field G;
			G.Soft = Soft;
			G.Type = Type;
			Ride R(G);
			DeadIronSim::FMudFling Fling;
			R.Run(2.0);
			R.S.Throttle = Gas;
			int Bits = 0, N = 0;
			Slip = 0.0;
			R.Run(5.0, [&] {
				const Wheel& W = R.S.Wheels[1];
				using DV = DeadIronSim::V3;
				const V3 Hub = R.S.BodyToWorld(W.Centre), Hv = R.S.LinearVelocity;
				DeadIronSim::FMudWheelIn In;
				In.Id = 1;
				In.Hub = DV(Hub.x, Hub.y, Hub.z);
				In.Up = DV(0, 1, 0);
				In.Forward = DV(0, 0, -1);
				In.HubVel = DV(Hv.x, Hv.y, Hv.z);
				In.Radius = W.Radius;
				In.Width = 0.12;
				In.Spin = W.Omega;
				In.bContact = W.Contact;
				In.Soft = W.Soft;
				const DeadIronSim::FMudThrown T = Fling.Wheel(In, Dt);
				Bits += T.Globs + T.Specks;
				Slip += W.Omega * W.Radius - std::fabs(R.S.LinearVelocity.z);
				++N;
			});
			Slip /= std::max(1, N);
			return Bits;
		};
		double SlipBog = 0.0, SlipFirm = 0.0, SlipEasy = 0.0;
		const int Bog = Throw(0.86, 4, 1.0, SlipBog);
		const int Easy = Throw(0.86, 4, 0.2, SlipEasy);
		const int Firm = Throw(0.08, 1, 1.0, SlipFirm);
		std::printf("       5 s: flat out on a bog %d bits (tread %.1f m/s over its speed), easing across it %d (%.1f), flat out on firm turf %d (%.1f)\n",
			Bog, SlipBog, Easy, SlipEasy, Firm, SlipFirm);
		SIMTEST_CHECK(Bog > 20, "flat out in the bog, it roosts");
		SIMTEST_CHECK(Bog > Easy * 2, "far more than easing across it");
		SIMTEST_CHECK(Bog > Firm * 3, "and far more than on firm turf");
	}

	SimTest::Section("skids: the back wheel locks and slides on loose ground, the bike stays up");
	{
		for (int Loose = 0; Loose < 2; ++Loose)
		{
			Field G;
			G.Soft = Loose ? 0.5 : 0.08;
			G.Type = Loose ? 10 : 1;
			Ride R(G);
			R.Run(2.0);
			R.S.Throttle = 1.0;
			R.Run(5.0);
			R.S.Throttle = 0.0;
			const double V0 = R.S.Speed;
			const double Z0 = R.S.Position.z;
			R.S.RearBrake = 1.0;
			double Locked = 0.0;
			int N = 0;
			R.Run(1.5, [&] {
				const Wheel& W = R.S.Wheels[1];
				if (R.S.Speed > 2.0 && std::fabs(W.Omega * W.Radius) < 0.5 * R.S.Speed) Locked += Dt;
				++N;
			});
			std::printf("       %s, %.1f m/s, back brake on: locked %.2f s of 1.5, down to %.1f m/s in %.1f m%s\n", Loose ? "clear-fell" : "firm turf", V0,
				Locked, R.S.Speed, std::fabs(R.S.Position.z - Z0), R.S.IsCrashed ? ", DOWN" : "");
			SIMTEST_CHECK(!R.S.IsCrashed, Loose ? "loose: still on" : "firm: still on");
			SIMTEST_CHECK(R.S.Speed < V0, Loose ? "loose: it slows" : "firm: it slows");
			if (Loose) SIMTEST_CHECK(Locked > 0.3, "loose: the back wheel locks and skids");
		}
	}
	SimTest::Section("power slide: leaned over flat out on loose ground, the back steps out");
	{
		double Rear[2] = {0, 0}, Front[2] = {0, 0};
		bool Off[2] = {false, false};
		for (int Gas = 0; Gas < 2; ++Gas)
		{
			Field G;
			G.Soft = 0.5;
			G.Type = 10;
			Ride R(G);
			R.Run(2.0);
			R.S.Throttle = 0.6;
			R.Run(3.0);
			R.S.Throttle = 0.3;
			// (The game's own Riding realism, and a 12 degree lean: the rider here holds the lean whatever happens, so
			// flat out leaned further over it lowsides, as it did before M1 on firm ground too. A real rider eases off.)
			R.S.Assist = 0.7;
			R.S.LeanInput = 0.3;
			R.Run(1.5);
			R.S.Throttle = Gas ? 1.0 : 0.25;
			int N = 0;
			R.Run(1.5, [&] {
				Rear[Gas] += std::fabs(R.S.Wheels[1].Alpha);
				Front[Gas] += std::fabs(R.S.Wheels[0].Alpha);
				++N;
			});
			Rear[Gas] /= N;
			Front[Gas] /= N;
			Off[Gas] = R.S.IsCrashed;
			std::printf("       %s: slip angle back %.1f deg, front %.1f deg, lean %.0f deg at %.1f m/s%s\n", Gas ? "flat out" : "steady", Rear[Gas] * 57.3,
				Front[Gas] * 57.3, R.S.LeanAngle * 57.3, R.S.Speed, Off[Gas] ? ", DOWN" : "");
		}
		SIMTEST_CHECK(!Off[0] && !Off[1], "through the turn: still on, both ways");
		SIMTEST_CHECK(Rear[1] > Rear[0] * 1.3, "opened up, the back tyre slides more");
		SIMTEST_CHECK(Rear[1] - Front[1] > Rear[0] - Front[0], "and steps out against the front");
	}
	return SimTest::Finish("bike_dirt_test");
}
