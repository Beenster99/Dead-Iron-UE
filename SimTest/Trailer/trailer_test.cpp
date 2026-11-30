// The Kilbrannan box trailer: standing on her jockey wheel, coupling herself to a Scout backed up to
// her, towed straight, round a bend and braked, let go by hand, refused with her drawbar off, lifted on
// a Ranger's high hook; and her parts stripped to the frame and put back by the workshop's rules.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Hitch.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSim;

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
	HitchSpec Hitch;
	std::unique_ptr<TruckSim> Sim;
};

bool LoadKind(const char* Id, const SimWorld& W, Kind& K)
{
	std::string Err;
	const std::string Path = std::string("Data/Sim/Vehicles/") + Id + ".json";
	if (!VehicleSpec::LoadFile(Path, K.Spec, &Err) || !HitchSpec::LoadFile(Path, K.Hitch, &Err))
	{
		std::printf("  %s: %s\n", Id, Err.c_str());
		return false;
	}
	K.Sim = std::make_unique<TruckSim>(K.Spec, W);
	return true;
}

bool Finite(const TruckState& S) { return std::isfinite(S.Pos.x) && std::isfinite(S.Pos.y) && std::isfinite(S.Pos.z) && std::isfinite(S.Rot.w); }
double Flat(const V3& V) { return std::sqrt(V.x * V.x + V.z * V.z); }
double Yaw(const TruckState& S)
{
	const V3 F = V3(0, 0, -1).Rotated(S.Rot);
	return std::atan2(-F.x, -F.z);
}

// One 60 Hz tick of the host's loop for these trucks (UDITruckSubsystem::StepAll's order).
struct Yard
{
	FlatGround Ground;
	std::vector<HitchMember> M;
	std::vector<std::vector<Obstacle>> Others;

	void Tick()
	{
		const double Dt = 1.0 / 60;
		HitchTick(M, Dt);
		// Each truck takes her four small steps in turn, but a coupled pair take theirs together
		// (HitchStepOrder): each small step the coupling's force is worked out for both from where both
		// are, then both step. (Worked out by each in her own turn, the second sees the first a small
		// step on, and at speed that gap feeds the pull: the pair speed up by themselves.)
		for (const std::vector<size_t>& Group : HitchStepOrder(M))
			for (int k = 0; k < 4; k++)
			{
				for (size_t i : Group)
				{
					M[i].S->Pulls.clear();
					HitchForces(M, i, Ground, M[i].S->Pulls);
				}
				for (size_t i : Group) M[i].Sim->Step(*M[i].S, Dt / 4, Ground);
			}
	}
	double Gap(size_t Trailer, size_t Tug) const { return (HitchHeadWorld(M[Trailer]) - HitchHookWorld(M[Tug])).Length(); }
};

// Her engine started, then away in a gear with this much throttle.
void Drive(TruckState& T, int Gear, double Throttle, double Steer)
{
	T.Master = true;
	T.Starter = !T.Engine.Running;
	T.Handbrake = false;
	T.HandPull = T.HandPull >= 0 ? 0 : -1;
	T.Brake = 0;
	T.Gear = Gear;
	T.Throttle = Throttle;
	T.Steer = Steer;
}

void HitchTests()
{
	std::string Err;
	SimWorld W;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", W, &Err), "the world's numbers load");
	Kind Box, Scout, Ranger;
	SIMTEST_CHECK(LoadKind("boxtrailer", W, Box), "the box trailer's tuning loads");
	SIMTEST_CHECK(LoadKind("scout", W, Scout) && LoadKind("ranger", W, Ranger), "the Scout and the Ranger load");
	if (!Box.Sim || !Scout.Sim || !Ranger.Sim) return;
	SIMTEST_CHECK(Box.Spec.Trailer && Box.Hitch.IsTrailer && Box.Hitch.Ball && Box.Hitch.HasJockey, "she is a ball-coupled trailer with a jockey wheel");
	SIMTEST_CHECK(Scout.Hitch.HasHook && Ranger.Hitch.HasHook && !Box.Hitch.HasHook, "the cars have hooks at the tail, she has none");
	for (const char* K : {"surveyor", "carrier", "drover", "wayfarer", "colossus"})
	{
		HitchSpec H;
		HitchSpec::LoadFile(std::string("Data/Sim/Vehicles/") + K + ".json", H, &Err);
		SIMTEST_CHECK(H.HasHook && !H.IsTrailer, (std::string(K) + " can tow her").c_str());
	}

	SIMTEST_SECTION("Standing alone on her jockey wheel");
	Yard Y;
	TruckState Tr = Box.Sim->NewTruck("trailer", 0, 20, 0, Y.Ground);
	HitchState TrH;
	Y.M.push_back({&Tr, Box.Sim.get(), &Box.Hitch, &TrH});
	for (int i = 0; i < 240; i++) Y.Tick();
	const V3 Head = HitchHeadWorld(Y.M[0]);
	SIMTEST_CHECK(Finite(Tr) && Flat(Tr.Vel) < 0.01 && std::fabs(Tr.Vel.y) < 0.01, "she settles and stands still");
	SIMTEST_CHECK(Head.y > 0.40 && Head.y < 0.58, ("her coupling stands at a car's ball height on the jockey (" + std::to_string(Head.y) + " m)").c_str());
	SIMTEST_CHECK(Tr.Handbrake, "her parking brake is on");

	SIMTEST_SECTION("A Scout backed up to her: she couples herself");
	TruckState Sc = Scout.Sim->NewTruck("scout", 0, 0, 0, Y.Ground);
	{
		// Her hook 25 cm ahead of the coupling.
		const V3 Hook = Scout.Sim->DesignToWorld(Sc, Scout.Hitch.Hook);
		Sc.Pos += V3(Head.x - Hook.x, 0, Head.z - 0.25 - Hook.z);
	}
	Y.M.insert(Y.M.begin(), HitchMember{&Sc, Scout.Sim.get(), &Scout.Hitch, nullptr}); // (the tug steps first, as in the yard)
	Tr.Events = 0;
	Y.Tick();
	SIMTEST_CHECK(TrH.Tug == &Sc && (Tr.Events & EvClunk), "coupled, with a clunk");
	SIMTEST_CHECK(HitchTrailerOf(Y.M, 0) == 1 && HitchTugOf(Y.M, 1) == 0, "each knows the other");
	for (int i = 0; i < 120; i++) Y.Tick();
	SIMTEST_CHECK(Y.Gap(1, 0) < 0.01, ("the head slides home on the ball (" + std::to_string(Y.Gap(1, 0) * 100) + " cm)").c_str());
	SIMTEST_CHECK(TrH.Jockey > 0.1, "her jockey wheel is wound up");
	SIMTEST_CHECK(!Tr.Handbrake, "her parking brake comes off");

	SIMTEST_SECTION("Towed along, round a bend, braked");
	for (int i = 0; i < 60 * 8 && !Sc.Engine.Running; i++)
	{
		Sc.Master = true;
		Sc.Starter = true;
		Y.Tick();
	}
	Sc.Starter = false;
	for (int i = 0; i < 60; i++) Y.Tick();
	SIMTEST_CHECK(Sc.Engine.Running, "the Scout's engine runs");
	double MostGap = 0;
	for (int i = 0; i < 60 * 14; i++)
	{
		Drive(Sc, 2, 0.6, 0);
		Y.Tick();
		if (i > 60) MostGap = std::max(MostGap, Y.Gap(1, 0));
	}
	const double Along = Tr.Pos.z;
	SIMTEST_CHECK(Finite(Tr) && Finite(Sc), "both still sane");
	SIMTEST_CHECK(Flat(Sc.Vel) > 2.0, ("the Scout gets going with her (" + std::to_string(Flat(Sc.Vel)) + " m/s)").c_str());
	SIMTEST_CHECK(std::fabs(Flat(Tr.Vel) - Flat(Sc.Vel)) < 0.2, "she keeps the Scout's speed");
	SIMTEST_CHECK(Along < 20 - 15, ("she has come along behind (" + std::to_string(20 - Along) + " m)").c_str());
	SIMTEST_CHECK(MostGap < 0.03, ("the coupling holds within 3 cm (" + std::to_string(MostGap * 100) + " cm)").c_str());
	SIMTEST_CHECK(V3(0, 1, 0).Rotated(Tr.Rot).y > 0.99, "she runs level");
	const double Y0 = Yaw(Tr);
	double MostAngle = 0;
	for (int i = 0; i < 60 * 10; i++)
	{
		Drive(Sc, 1, 0.5, 0.7);
		Y.Tick();
		MostGap = std::max(MostGap, Y.Gap(1, 0));
		double A = std::fabs(Yaw(Sc) - Yaw(Tr));
		if (A > 3.14159) A = 6.28318 - A;
		MostAngle = std::max(MostAngle, A);
	}
	double Turned = std::fabs(Yaw(Tr) - Y0);
	if (Turned > 3.14159) Turned = 6.28318 - Turned;
	SIMTEST_CHECK(Finite(Tr) && Turned > 0.5, ("she follows round the bend (" + std::to_string(Turned * 57.3) + " deg)").c_str());
	SIMTEST_CHECK(MostAngle < 1.3, ("and doesn't jack-knife (most " + std::to_string(MostAngle * 57.3) + " deg between them)").c_str());
	SIMTEST_CHECK(MostGap < 0.03, "the coupling still holds");
	// Up the gears on a straight, then a swerve at speed.
	for (int g = 2; g <= 4; g++)
		for (int i = 0; i < 60 * 6; i++)
		{
			Drive(Sc, g, 1.0, 0);
			Y.Tick();
			MostGap = std::max(MostGap, Y.Gap(1, 0));
		}
	const double Fast = Flat(Sc.Vel);
	MostAngle = 0;
	for (int i = 0; i < 60 * 4; i++)
	{
		Drive(Sc, 4, 1.0, i < 60 ? 0.08 : (i < 120 ? -0.08 : 0));
		Y.Tick();
		MostGap = std::max(MostGap, Y.Gap(1, 0));
		double A = std::fabs(Yaw(Sc) - Yaw(Tr));
		if (A > 3.14159) A = 6.28318 - A;
		MostAngle = std::max(MostAngle, A);
	}
	SIMTEST_CHECK(Fast > 10 && Finite(Tr), ("towed at speed (" + std::to_string(Fast * 3.6) + " km/h)").c_str());
	SIMTEST_CHECK(MostGap < 0.03 && MostAngle < 0.5 && V3(0, 1, 0).Rotated(Tr.Rot).y > 0.95,
		("a swerve at speed: she follows, upright (most " + std::to_string(MostAngle * 57.3) + " deg, gap " + std::to_string(MostGap * 100) + " cm)").c_str());
	for (int i = 0; i < 60 * 8; i++)
	{
		Sc.Throttle = 0;
		Sc.Brake = 1;
		Sc.Steer = 0;
		Y.Tick();
		MostGap = std::max(MostGap, Y.Gap(1, 0));
	}
	SIMTEST_CHECK(Tr.Brake > 0.99, "her brakes go on with the Scout's");
	SIMTEST_CHECK(Flat(Sc.Vel) < 0.1 && Flat(Tr.Vel) < 0.1, "both stop");
	SIMTEST_CHECK(MostGap < 0.04, ("the coupling holds under braking (" + std::to_string(MostGap * 100) + " cm)").c_str());

	SIMTEST_SECTION("Let go by hand");
	Sc.Handbrake = true;
	Sc.HandPull = Sc.HandPull >= 0 ? 1 : -1;
	Sc.Brake = 0;
	SIMTEST_CHECK(HitchToggle(Y.M, 1) && TrH.Tug == nullptr && Tr.Handbrake, "the coupling lets go and her parking brake goes on");
	for (int i = 0; i < 240; i++) Y.Tick();
	SIMTEST_CHECK(TrH.Tug == nullptr, "she doesn't couple again while the Scout stands there");
	SIMTEST_CHECK(Flat(Tr.Vel) < 0.02 && HitchHeadWorld(Y.M[1]).y > 0.35, "she stands on her jockey wheel");
	for (int i = 0; i < 60 * 3; i++)
	{
		Drive(Sc, 1, 0.4, 0);
		Y.Tick();
	}
	SIMTEST_CHECK(!TrH.Unhitched && TrH.Tug == nullptr, "drawn clear, she may couple again");
	Sc.Throttle = 0;
	Sc.Brake = 1;
	for (int i = 0; i < 120; i++) Y.Tick();

	SIMTEST_SECTION("No drawbar, no towing");
	{
		const V3 H2 = HitchHeadWorld(Y.M[1]);
		const V3 Hook = Scout.Sim->DesignToWorld(Sc, Scout.Hitch.Hook);
		Sc.Pos += V3(H2.x - Hook.x, 0, H2.z - 0.2 - Hook.z);
		Sc.Vel = V3();
		Tr.Gone.push_back("drawbar");
		Y.Tick();
		SIMTEST_CHECK(TrH.Tug == nullptr && !HitchToggle(Y.M, 1), "with her drawbar off she can't be coupled");
		Tr.Gone.clear();
		Y.Tick();
		SIMTEST_CHECK(TrH.Tug == &Sc, "put back, she couples");
	}

	SIMTEST_SECTION("On a Ranger's high hook");
	{
		Yard R;
		TruckState Bx = Box.Sim->NewTruck("trailer", 10, 20, 0, R.Ground);
		HitchState BxH;
		TruckState Rg = Ranger.Sim->NewTruck("ranger", 10, 0, 0, R.Ground);
		R.M.push_back({&Rg, Ranger.Sim.get(), &Ranger.Hitch, nullptr});
		R.M.push_back({&Bx, Box.Sim.get(), &Box.Hitch, &BxH});
		for (int i = 0; i < 120; i++) R.Tick();
		const V3 H3 = HitchHeadWorld(R.M[1]);
		const V3 Hook = Ranger.Sim->DesignToWorld(Rg, Ranger.Hitch.Hook);
		Rg.Pos += V3(H3.x - Hook.x, 0, H3.z - 0.2 - Hook.z);
		for (int i = 0; i < 240; i++) R.Tick();
		SIMTEST_CHECK(BxH.Tug == &Rg && R.Gap(1, 0) < 0.01, "she couples, her nose lifted onto the hook");
		SIMTEST_CHECK(HitchHeadWorld(R.M[1]).y > 0.9 && Finite(Bx), "her coupling rides a metre up");
		for (int i = 0; i < 60 * 8; i++)
		{
			Drive(Rg, 2, 0.5, 0);
			R.Tick();
		}
		SIMTEST_CHECK(Finite(Bx) && Flat(Bx.Vel) > 1.0 && R.Gap(1, 0) < 0.03, "and comes along behind the Ranger");
	}
}

// 0.5.0, the person: "i wanted to push the trailer". Standing alone, a person at her drawbar walks her
// about: their hands 0.9 m out ahead of them, drawing her head.
void HandTests()
{
	std::string Err;
	SimWorld W;
	SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", W, &Err);
	Kind Box;
	if (!LoadKind("boxtrailer", W, Box)) return;
	SIMTEST_SECTION("Pushed and pulled about by hand");
	Yard Y;
	TruckState Tr = Box.Sim->NewTruck("trailer", 0, 0, 0, Y.Ground);
	HitchState H;
	Y.M.push_back({&Tr, Box.Sim.get(), &Box.Hitch, &H});
	for (int i = 0; i < 240; i++) Y.Tick();
	SIMTEST_CHECK(Tr.Handbrake, "standing alone her parking brake is on");
	const V3 Start = Tr.Pos;
	const V3 Fwd = V3(0, 0, -1).Rotated(Tr.Rot);
	// Walked forward (her nose first, as a person pulls her) at 1 m/s for 5 s.
	V3 Hands = HitchHeadWorld(Y.M[0]);
	H.Hand = true;
	bool Off = true;
	for (int i = 0; i < 300; i++)
	{
		Hands = Hands + Fwd * (1.0 / 60);
		H.HandAt = Hands;
		Y.Tick();
		Off = Off && !Tr.Handbrake;
	}
	const double Went = (Tr.Pos - Start).Dot(Fwd);
	SIMTEST_CHECK(Off, "held, her handbrake is off");
	SIMTEST_CHECK(Finite(Tr) && Went > 3.5, ("walked 5 m, she follows (" + std::to_string(Went) + " m)").c_str());
	SIMTEST_CHECK((HitchHeadWorld(Y.M[0]) - Hands).Length() < 0.6, "her head keeps up with the hands");
	SIMTEST_CHECK(HitchHeadWorld(Y.M[0]).y > 0.35, "on her jockey wheel all the way");
	// Pushed back the way she came.
	for (int i = 0; i < 180; i++)
	{
		Hands = Hands - Fwd * (1.0 / 60);
		H.HandAt = Hands;
		Y.Tick();
	}
	SIMTEST_CHECK((Tr.Pos - Start).Dot(Fwd) < Went - 2.0, "pushed back, she goes back");
	// Let go: the handbrake on and she stands.
	H.Hand = false;
	for (int i = 0; i < 90; i++) Y.Tick();
	SIMTEST_CHECK(Tr.Handbrake && Flat(Tr.Vel) < 0.05, "let go, her handbrake goes on and she stands");
	// A hand at her can't fling her: the hands far off, she is drawn no harder than a shove.
	{
		const V3 Was = Tr.Pos;
		H.Hand = true;
		H.HandAt = HitchHeadWorld(Y.M[0]) + Fwd * 30.0;
		for (int i = 0; i < 60; i++) Y.Tick();
		SIMTEST_CHECK(Flat(Tr.Vel) < 2.5 && (Tr.Pos - Was).Length() < 1.5, ("the hands 30 m off move her no faster than a shove (" + std::to_string(Flat(Tr.Vel)) + " m/s)").c_str());
		H.Hand = false;
		for (int i = 0; i < 120; i++) Y.Tick();
	}
	// Her jockey wheel off: she can still be taken by the drawbar and walked about.
	Tr.Gone.push_back("jockey");
	for (int i = 0; i < 120; i++) Y.Tick();
	// (On her tandem axles she balances without it; the hands keep her nose up at the ball's height either way.)
	H.Hand = true;
	Hands = HitchHeadWorld(Y.M[0]);
	const V3 From = Tr.Pos;
	for (int i = 0; i < 180; i++)
	{
		Hands = Hands + Fwd * (1.0 / 60);
		H.HandAt = Hands;
		Y.Tick();
	}
	SIMTEST_CHECK(HitchHeadWorld(Y.M[0]).y > 0.35, ("held, her nose is lifted (" + std::to_string(HitchHeadWorld(Y.M[0]).y) + " m)").c_str());
	SIMTEST_CHECK((Tr.Pos - From).Dot(Fwd) > 2.0, "and she can be walked about");
	H.Hand = false;
	Tr.Gone.clear();
}

void TeardownTests()
{
	using namespace DeadIronWorkshop;
	SIMTEST_SECTION("Her parts: stripped to the frame and put back");
	Register Reg;
	SIMTEST_CHECK(Reg.LoadFile("Data/Vehicles/boxtrailer/vehicle.json"), "her register reads");
	// (Her vehicle upgrades' places, Docs/VehicleUpgrades.md, are add-ons: not on her as she comes.)
	size_t Upgrades = 0;
	for (const Place& P : Reg.Places) Upgrades += P.Upgrade.empty() ? 0 : 1;
	SIMTEST_CHECK(Reg.Places.size() - Upgrades == 24, ("24 parts come off, her two axles and four springs among them (" + std::to_string(Reg.Places.size() - Upgrades) + ")").c_str());
	bool Paintable = false;
	for (const Place& P : Reg.Places)
		for (const auto& S : P.Surfaces) Paintable = Paintable || (S.bPaintable && S.Tag == "paint");
	SIMTEST_CHECK(Paintable, "her panels have paint slots to blast, prime and spray");
	Teardown T;
	T.Start(Reg);
	SIMTEST_CHECK(T.CanTakeOff("floor") != ERefusal::None, "the floor won't come out under the sides");
	SIMTEST_CHECK(T.CanTakeOff("drawbar") != ERefusal::None, "nor the drawbar with the coupling on it");
	// (0.5.0: a hand at her drawbar took her jockey wheel off. It is clamped on: the spanner first.)
	SIMTEST_CHECK(T.CanTakeOff("jockey") != ERefusal::None && ToolFor(*Reg.Find("jockey")) == ETool::Spanner, "her jockey wheel is clamped on: it doesn't come off by hand");
	std::vector<std::string> Order;
	T.WheelLoad.assign(16, 0.0);
	for (int Wh = 0; Wh < 16; ++Wh) T.Jacked.insert(Wh);
	for (bool Any = true; Any;)
	{
		Any = false;
		for (const Place& P : Reg.Places)
		{
			if (T.IsGone(P.Id)) continue;
			if (P.bHinged) T.SetOpen(P.Id, true);
			for (size_t I = 0; I < P.Bolts.size(); ++I) T.TurnBolt(P.Id, int(I), true, ToolFor(P));
			if (T.TakeOff(P.Id, true) == ERefusal::None)
			{
				Order.push_back(P.Id);
				Any = true;
			}
		}
	}
	SIMTEST_CHECK(Order.size() == Reg.Places.size() - Reg.GoneAtStart().size(), "every part comes off");
	size_t Back = 0;
	for (auto It = Order.rbegin(); It != Order.rend(); ++It)
		if (T.Fit("boxtrailer", *It) == ERefusal::None)
		{
			++Back;
			const Place* P = Reg.Find(*It);
			for (size_t I = 0; I < P->Bolts.size(); ++I) T.TurnBolt(*It, int(I), false, ToolFor(*P));
		}
	SIMTEST_CHECK(Back == Order.size() && !T.AnyLoose(), "and all goes back on, bolts in");
}
} // namespace

int main()
{
	HitchTests();
	HandTests();
	TeardownTests();
	return SimTest::Finish("trailer_test");
}
