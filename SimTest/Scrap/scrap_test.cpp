// The scrap skip and Mr Hughes's skip lorry (Source/DeadIron/Sim/Scrap, Docs/Scrap.md).
#include <cmath>
#include <string>
#include <vector>

#include "Scrap/Skip.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronScrap;
using DeadIronSim::Json;

namespace
{
constexpr double Pi = 3.14159265358979323846;

struct Box2
{
	std::string Label;
	double X0, Y0, X1, Y1;
};

// A point of the lorry's footprint (its frame: x forward from the rear axle, y across) in the skip's frame.
void ToSkip(const Pose& L, double Fx, double Fy, double& X, double& Y)
{
	const double A = L.Yaw * Pi / 180.0;
	X = L.X + Fx * std::cos(A) - Fy * std::sin(A);
	Y = L.Y + Fx * std::sin(A) + Fy * std::cos(A);
}
} // namespace

int main()
{
	Json J;
	std::string Err;
	SIMTEST_SECTION("skip.json");
	SIMTEST_CHECK(Json::ParseFile("Data/Scrap/skip.json", J, &Err), "Data/Scrap/skip.json parses");
	Tuning T;
	SIMTEST_CHECK(T.Read(J, &Err), "and reads");
	const LorryShape& L = T.Lorry;
	const SkipShape& S = T.Skip;

	SIMTEST_SECTION("Scrap is paid by weight at the price list's rate");
	Json Prices;
	SIMTEST_CHECK(Json::ParseFile("Data/Shop/prices.json", Prices, &Err), "Data/Shop/prices.json parses");
	const Json* Trade = Prices.Get("trade");
	const double PerKg = Trade ? Trade->Num("scrapPerKg", -1.0) : -1.0;
	SIMTEST_CHECK(PerKg > 0.0, "prices.json has trade.scrapPerKg");
	SIMTEST_CHECK(Pence(412.0, 0.01) == 412, "412 kg at 1p a kilo is 412p");
	SIMTEST_CHECK(Money(412) == "\xC2\xA3" "4.12", "shown as £4.12");
	SIMTEST_CHECK(Money(45) == "45p", "under a pound in pence");
	SIMTEST_CHECK(Money(123456) == "\xC2\xA3" "1,234.56", "thousands with a comma");
	SIMTEST_CHECK(PoundsPaid(412) == 4, "paid in whole pounds");
	SIMTEST_CHECK(Pence(-5.0, 0.01) == 0 && Pence(10.0, -1.0) == 0, "never less than nothing");
	SIMTEST_CHECK(Pence(S.MostKg, PerKg) > 0, "a full skip fetches something at today's rate");

	SIMTEST_SECTION("What it takes");
	SIMTEST_CHECK(Room(T, 0.0, 200.0, 60.0, false) == ERoom::Fits, "a 200 kg engine in an empty skip fits");
	SIMTEST_CHECK(Room(T, S.MostKg - 100.0, 200.0, 60.0, false) == ERoom::TooHeavy, "not over its weight");
	SIMTEST_CHECK(Room(T, 0.0, 10.0, S.Height + S.Heap + 5.0, false) == ERoom::NoSpace, "not heaped over the line");
	SIMTEST_CHECK(Room(T, 0.0, 10.0, -1.0, false) == ERoom::NoSpace, "nowhere to put it is no space");
	SIMTEST_CHECK(Room(T, 0.0, 10.0, 40.0, true) == ERoom::Away, "not while the lorry has it");
	SIMTEST_CHECK(!RoomWords(T, ERoom::TooHeavy).empty() && !RoomWords(T, ERoom::NoSpace).empty() && !RoomWords(T, ERoom::Away).empty(), "each refusal has words");
	SIMTEST_CHECK(Inside(T, 0, 0, 40), "its middle is inside");
	SIMTEST_CHECK(Inside(T, 0, S.Length * 0.5 - 10, S.Height - 5), "the top of its sloped end is inside");
	SIMTEST_CHECK(!Inside(T, 0, S.BaseLength * 0.5 + 20, S.Floor + 5), "under the sloped end, outside it, is not");
	SIMTEST_CHECK(!Inside(T, S.Width, 0, 50), "beside it is not");
	SIMTEST_CHECK(!Inside(T, 0, 0, S.Height + S.Heap + 10), "well over it is not");

	SIMTEST_SECTION("The lift: chains to the lugs, the skip on the ground at theta0 and on the bed at theta1");
	SIMTEST_NEAR(SkipHung(L, L.Theta0).Y - S.LugUp, 0.0, 1.0, "theta0: its bottom on the ground");
	SIMTEST_NEAR(SkipHung(L, L.Theta1).Y - S.LugUp, L.BedTop, 1.0, "theta1: its bottom on the bed");
	const double Clear = LiftClearance(L, S);
	std::printf("       least clearance over the lorry while lifting: %.1f cm\n", Clear);
	SIMTEST_CHECK(Clear >= -0.5, "it never meets the bed or the cab on the way up");
	const P2 OnBed = SkipHung(L, L.Theta1);
	SIMTEST_CHECK(OnBed.X + S.Length * 0.5 <= L.CabBack - 20.0, "on the bed it stands 20 cm clear of the cab");
	SIMTEST_CHECK(OnBed.X - S.BaseLength * 0.5 >= L.Rear - 40.0, "and its bottom isn't hanging off the back");
	const Pose Pick = PickPose(L);
	SIMTEST_CHECK(-Pick.Y - S.Length * 0.5 >= -L.Rear + 30.0, "at the pick spot the skip's end is 30 cm clear of the lorry's back");
	SIMTEST_NEAR(Pick.Yaw, -90.0, 1e-9, "the lorry faces away from the skip along its -y");
	// The rams: each a 145 cm barrel and a 145 cm rod; the pins never further apart than both less 15 cm of overlap,
	// never closer than one.
	double RamLo = 1e9, RamHi = 0.0;
	for (int i = 0; i <= 100; ++i)
	{
		const double Th = L.Theta0 + (L.RestTheta - L.Theta0) * i / 100.0;
		const double A = Th * Pi / 180.0;
		const double Px = L.PivotX - L.RamOnArm * std::cos(A), Pz = L.PivotZ + L.RamOnArm * std::sin(A);
		const double D = std::hypot(Px - L.RamAnchorX, Pz - L.RamAnchorZ);
		RamLo = std::min(RamLo, D);
		RamHi = std::max(RamHi, D);
	}
	std::printf("       ram pins %.0f..%.0f cm apart\n", RamLo, RamHi);
	SIMTEST_CHECK(RamLo > 150.0 && RamHi < 145.0 * 2 - 15.0, "the rams reach through the whole swing");

	SIMTEST_SECTION("The run: smooth paths, the steps in order");
	Run R(T);
	auto Smooth = [&](auto At, double Len, const char* What) {
		double Worst = 0.0, WorstYaw = 0.0;
		Pose Prev = At(0.0);
		for (double D = 10.0; D <= Len; D += 10.0)
		{
			const Pose P = At(D);
			Worst = std::max(Worst, std::fabs(std::hypot(P.X - Prev.X, P.Y - Prev.Y) - 10.0));
			double Dy = P.Yaw - Prev.Yaw;
			while (Dy > 180) Dy -= 360;
			while (Dy < -180) Dy += 360;
			WorstYaw = std::max(WorstYaw, std::fabs(Dy));
			Prev = P;
		}
		std::printf("       %s: %.0f m, worst step error %.2f cm, worst turn %.2f deg in 10 cm\n", What, Len / 100.0, Worst, WorstYaw);
		SIMTEST_CHECK(Worst < 1.0 && WorstYaw < 2.0, What);
	};
	Smooth([&](double D) { return R.OnIn(D); }, R.InLength(), "in: no jumps, no kinks");
	Smooth([&](double D) { return R.OnOut(D); }, R.OutLength(), "out: no jumps, no kinks");
	SIMTEST_CHECK(R.HookedAt() > T.Wait && R.HookedAt() < R.PaidAt() && R.PaidAt() < R.GoneAt() && R.GoneAt() < R.BackAt() && R.BackAt() < R.DoneAt(), "hooked, paid, gone, back, done in that order");
	SIMTEST_CHECK(R.At(0.0).Phase == EPhase::Waiting && !R.At(0.0).bLorry, "at the call: waiting, no lorry");
	SIMTEST_CHECK(R.At(R.HookedAt() - 0.1).Skip == ESkipAt::Ground, "on the ground till it is hooked");
	SIMTEST_CHECK(R.At(R.PaidAt() + 0.1).Skip == ESkipAt::Bed, "on the bed when it is paid for");
	SIMTEST_CHECK(R.At(R.GoneAt() + 1.0).Skip == ESkipAt::Away && !R.At(R.GoneAt() + 1.0).bLorry, "away with the lorry, out of sight");
	SIMTEST_CHECK(R.At(R.BackAt() + 0.1).Skip == ESkipAt::Ground && !R.At(R.BackAt() + 0.1).bChains, "back on the ground, unhooked");
	SIMTEST_CHECK(R.At(R.DoneAt() + 1.0).Phase == EPhase::Done, "and done");
	// The whole run: the lorry never jumps, its arms never snap, the skip goes ground, hung, bed (and back).
	double Jump = 0.0, Snap = 0.0;
	RunState Prev = R.At(T.Wait + 0.001);
	int Order = 0;
	bool bOrdered = true;
	const EPhase Want[] = {EPhase::Coming, EPhase::Reversing, EPhase::LegsDown, EPhase::Swing, EPhase::Hook, EPhase::Lift, EPhase::LegsUp, EPhase::Leaving, EPhase::Gone};
	for (double t = T.Wait + 0.02; t < R.GoneAt() + 1.0; t += 0.02)
	{
		const RunState N = R.At(t);
		if (N.bLorry && Prev.bLorry) Jump = std::max(Jump, std::hypot(N.Lorry.X - Prev.Lorry.X, N.Lorry.Y - Prev.Lorry.Y));
		if (N.bLorry && Prev.bLorry) Snap = std::max(Snap, std::fabs(N.Theta - Prev.Theta));
		if (N.Phase != Prev.Phase)
		{
			while (Order < 9 && Want[Order] != N.Phase) ++Order;
			if (Order >= 9) bOrdered = false;
		}
		Prev = N;
	}
	std::printf("       most in 20 ms: %.1f cm, arms %.2f deg\n", Jump, Snap);
	SIMTEST_CHECK(Jump < L.Drive * 0.02 + 2.0, "the lorry never jumps");
	SIMTEST_CHECK(Snap < 1.0, "the arms never snap");
	SIMTEST_CHECK(bOrdered, "the first trip's steps come in order");

	SIMTEST_SECTION("The run keeps clear of the shed and everything in the yard (Data/Shed/placed.json)");
	Json Placed;
	SIMTEST_CHECK(Json::ParseFile("Data/Shed/placed.json", Placed, &Err), "placed.json parses");
	const Json* Sheds = Placed.Get("sheds");
	const Json* Yard = Sheds ? Sheds->Get("yard") : nullptr;
	SIMTEST_CHECK(Yard != nullptr, "the yard's shed is there");
	double Sx = 0, Sy = 0, SYaw = 0;
	bool bSpot = false;
	std::vector<Box2> Boxes;
	// The barn itself: its walls and roof (Tools/ue_build_yard.py), and the hardstanding's slab is flat (passable).
	Boxes.push_back({"the barn", -1215, 700, 1215, 1885});
	if (Yard)
		if (const Json* Acts = Yard->Get("actors"))
			for (const Json& A : Acts->A)
			{
				if (A.Str("marker") == "DIScrapSkip")
				{
					const Json* Loc = A.Get("loc");
					Sx = Loc ? Loc->At(0) : 0;
					Sy = Loc ? Loc->At(1) : 0;
					SYaw = A.Num("yaw");
					bSpot = true;
					continue;
				}
				const Json* B = A.Get("box");
				if (!B || B->Size() < 6 || A.Str("prop") == "hardstanding" || A.Str("prop") == "shed_frame_yard") continue;
				Boxes.push_back({A.Str("label"), B->At(0), B->At(1), B->At(3), B->At(4)});
			}
	SIMTEST_CHECK(bSpot, "the yard has the DIScrapSkip spot");
	const double Ca = std::cos(SYaw * Pi / 180.0), Sa = std::sin(SYaw * Pi / 180.0);
	auto ToShed = [&](double X, double Y, double& Ox, double& Oy) {
		Ox = Sx + X * Ca - Y * Sa;
		Oy = Sy + X * Sa + Y * Ca;
	};
	// The lean-to (an upgrade: Data/Upgrades/layout_upgrades.json): 9 m along the east wall, 5.4 m out.
	Boxes.push_back({"the lean-to", 1185, 850, 1725, 1750});
	std::string Hit;
	double Closest = 1e9;
	for (double t = T.Wait; t < R.DoneAt(); t += 0.1)
	{
		const RunState N = R.At(t);
		if (!N.bLorry) continue;
		for (double Fx = L.Rear; Fx <= L.Front; Fx += 30.0)
			for (double Fy = -L.Width * 0.5; Fy <= L.Width * 0.5; Fy += 30.0)
			{
				double X, Y, Ox, Oy;
				ToSkip(N.Lorry, Fx, Fy, X, Y);
				ToShed(X, Y, Ox, Oy);
				for (const Box2& B : Boxes)
				{
					const double Dx = std::max({B.X0 - Ox, 0.0, Ox - B.X1}), Dy = std::max({B.Y0 - Oy, 0.0, Oy - B.Y1});
					const double D = std::hypot(Dx, Dy);
					Closest = std::min(Closest, D);
					if (D < 50.0 && Hit.empty()) Hit = B.Label;
				}
			}
	}
	std::printf("       the lorry comes no nearer than %.1f m to anything in the yard%s%s\n", Closest / 100.0, Hit.empty() ? "" : ": ", Hit.c_str());
	SIMTEST_CHECK(Hit.empty(), "the lorry keeps half a metre off the shed, the lean-to and the yard's things");

	SIMTEST_SECTION("The models agree with skip.json (Data/Scrap/Models/models.json, Tools/scrap/blender_scrap.py)");
	Json Models;
	SIMTEST_CHECK(Json::ParseFile("Data/Scrap/Models/models.json", Models, &Err), "models.json parses");
	const Json* Ms = Models.Get("models");
	const Json* Sk = Ms ? Ms->Get("scrap_skip") : nullptr;
	SIMTEST_CHECK(Sk != nullptr, "the skip's model is there");
	if (Sk)
	{
		const Json* Lo = Sk->Get("min_m");
		const Json* Hi = Sk->Get("max_m");
		SIMTEST_NEAR((Hi->At(1) - Lo->At(1)) * 100.0, S.Length + 9.0, 3.0, "its length over the rim");
		SIMTEST_NEAR(Hi->At(2) * 100.0, S.Height, 2.5, "its height");
		SIMTEST_NEAR(Hi->At(0) * 100.0, S.LugOut + 1.6, 1.0, "its trunnions' reach");
	}
	for (const char* M : {"scrap_chains", "skip_lorry", "skip_lorry_arms", "skip_lorry_leg", "skip_lorry_wheel", "skip_lorry_barrel", "skip_lorry_rod"})
		SIMTEST_CHECK(Ms && Ms->Get(M) != nullptr, (std::string("model ") + M).c_str());
	if (const Json* W = Ms ? Ms->Get("skip_lorry_wheel") : nullptr) SIMTEST_NEAR(W->Num("radius_m") * 100.0, L.WheelR, 0.5, "the wheel's radius");
	if (const Json* A = Ms ? Ms->Get("skip_lorry_arms") : nullptr) SIMTEST_NEAR(A->Get("max_m")->At(1) * 100.0, L.Arm + 9.0, 1.0, "the arms' reach");
	return SimTest::Finish("scrap_test");
}
