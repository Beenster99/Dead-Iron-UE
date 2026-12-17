// Carrying parts (Source/DeadIron/Sim/Cargo): Dead Iron's load floor. Parts go where they fit, slide to
// the front and to the nearer side, turn a quarter if that is the only way, stack when the floor is full
// (two wheels and a couple of wings in the Ranger's bed), nest (a wing in a wing), come down when what
// held them up is taken out, and weigh where they lie. Run from the repository root (ctest does).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Cargo/Cargo.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronCargo;

namespace
{
bool FloorOf(const std::string& Kind, Floor& F, std::vector<Room>& Fixed)
{
	DeadIronSim::Json J;
	std::string E;
	if (!DeadIronSim::Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", J, &E)) return false;
	const DeadIronSim::Json* L = J.Get("loadFloor");
	if (!L) return false;
	F.X = L->Num("x");
	F.Z0 = L->Get("z")->At(0);
	F.Z1 = L->Get("z")->At(1);
	F.Y = L->Num("y");
	F.Top = L->Num("top");
	Fixed.clear();
	if (const DeadIronSim::Json* Fx = L->Get("fixed"))
		for (const DeadIronSim::Json& R : Fx->A) Fixed.push_back({R.Get("x")->At(0), R.Get("x")->At(1), R.Get("z")->At(0), R.Get("z")->At(1)});
	return true;
}

bool Inside(const Floor& F, const Room& R, const Tuning& Tu)
{
	return R.X0 >= -F.X - Tu.Overhang - 1e-6 && R.X1 <= F.X + Tu.Overhang + 1e-6 && R.Z0 >= F.Z0 - Tu.Overhang - 1e-6 && R.Z1 <= F.Z1 + Tu.Tail + 1e-6;
}

bool Apart(const std::vector<Laid>& On)
{
	for (size_t i = 0; i < On.size(); i++)
		for (size_t j = i + 1; j < On.size(); j++)
		{
			if (std::fabs(On[i].Lift - On[j].Lift) > 1e-6) continue;
			const Room a = Footprint(On[i].S, On[i].X, On[i].Z, On[i].Yaw), b = Footprint(On[j].S, On[j].X, On[j].Z, On[j].Yaw);
			if (a.X0 < b.X1 && b.X0 < a.X1 && a.Z0 < b.Z1 && b.Z0 < a.Z1) return false;
		}
	return true;
}

Laid Put(std::vector<Laid>& On, const std::string& Id, const Shape& S, const Spot& At, double Kg)
{
	Laid L{Id, S, At.X, At.Z, At.Yaw, At.Lift, Kg};
	On.push_back(L);
	return L;
}
} // namespace

int main()
{
	Tuning Tu;
	{
		std::string E;
		if (!SIMTEST_CHECK(Tu.LoadFile("Data/Cargo/cargo.json", &E), "Data/Cargo/cargo.json loads")) std::printf("  %s\n", E.c_str());
	}
	Floor Bed, Box, Car;
	std::vector<Room> BedFixed, BoxFixed, CarFixed;
	SIMTEST_CHECK(FloorOf("ranger", Bed, BedFixed), "the Ranger has a bed");
	SIMTEST_CHECK(FloorOf("boxtrailer", Box, BoxFixed), "the box trailer has a floor");
	SIMTEST_CHECK(FloorOf("scout", Car, CarFixed), "the Scout has a floor behind her seats");
	SIMTEST_CHECK(BedFixed.size() == 1, "the Ranger's tool chest is in her bed");
	for (const char* K : {"carrier", "drover", "wayfarer", "colossus"})
	{
		Floor F;
		std::vector<Room> Fx;
		char Line[64];
		std::snprintf(Line, sizeof Line, "the %s has a load floor", K);
		SIMTEST_CHECK(FloorOf(K, F, Fx) && F.X > 0 && F.Z1 > F.Z0, Line);
	}
	{
		Floor F;
		std::vector<Room> Fx;
		SIMTEST_CHECK(!FloorOf("surveyor", F, Fx), "the Surveyor has none (a shut body)");
	}

	SIMTEST_SECTION("Families that nest");
	{
		SIMTEST_CHECK(NestOf("ranger", "wingL", Tu) == NestOf("ranger", "wingR", Tu) && !NestOf("ranger", "wingL", Tu).empty(), "her left and right wings nest");
		SIMTEST_CHECK(NestOf("ranger", "wingL", Tu) != NestOf("scout", "wingL", Tu), "not another kind's");
		SIMTEST_CHECK(NestOf("ranger", "wheel0", Tu).empty() && NestOf("ranger", "rearWingL", Tu).empty(), "a wheel does not nest");
	}

	const Shape Wheel{0.47, 0.47, 0.30, ""};          // a Ranger's wheel lying flat
	const Shape Wing{0.25, 0.55, 0.22, NestOf("ranger", "wingL", Tu)};
	const Shape Starter{0.12, 0.2, 0.15, ""};
	const Shape Long{0.15, 1.3, 0.15, ""};            // a long thing: a 2.6 m bar

	SIMTEST_SECTION("One part in the Ranger's bed");
	{
		std::vector<Laid> On;
		auto At = RoomFor(Bed, BedFixed, On, Wheel, 0.5, 2.8, 0, Tu);
		SIMTEST_CHECK(At.has_value(), "a wheel goes in her bed");
		if (At)
		{
			const Room R = Footprint(Wheel, At->X, At->Z, At->Yaw);
			SIMTEST_CHECK(Inside(Bed, R, Tu), "inside her bed");
			SIMTEST_CHECK(R.Z0 >= BedFixed[0].Z1 + Tu.Gap - 1e-6, "clear of her tool chest");
			SIMTEST_CHECK(R.Z0 < BedFixed[0].Z1 + Tu.Step, "slid forward against the chest");
			SIMTEST_CHECK(At->X > 0 && R.X1 > Bed.X - Tu.Step, "and over to the side asked for (her right)");
			SIMTEST_NEAR(At->Lift, 0, 1e-9, "on her floor");
		}
		auto Held = RoomFor(Bed, BedFixed, On, Wheel, -0.4, 2.6, 0, Tu, false);
		SIMTEST_CHECK(Held && std::fabs(Held->X + 0.4) < 1e-9 && std::fabs(Held->Z - 2.6) < 1e-9, "not slid: just where it was asked for");
		SIMTEST_CHECK(!RoomFor(Bed, BedFixed, On, Shape{1.5, 2, 0.2, ""}, 0, 2, 0, Tu), "a part bigger than her bed every way round does not go");
		SIMTEST_CHECK(!RoomFor(Bed, BedFixed, On, Shape{0.3, 0.3, 1.5, ""}, 0, 2, 0, Tu), "nor one taller than her stack");
		auto L = RoomFor(Bed, BedFixed, On, Long, 0, 2, 0, Tu);
		SIMTEST_CHECK(L && Footprint(Long, L->X, L->Z, L->Yaw).Z1 > Bed.Z1, "a long bar rides out over her tailgate");
		auto Panel = RoomFor(Car, CarFixed, On, Shape{0.55, 0.2, 0.1, ""}, 0, 1, 0, Tu);
		// The Scout's floor is 1.32 m across: a 1.1 m panel across her fits as asked.
		SIMTEST_CHECK(Panel && std::fabs(std::sin(Panel->Yaw)) < 1e-9, "a panel goes in behind the Scout's seats, as it was held");
		// The trailer's floor is 1.38 m across, 2.98 m along: a 2 m bar held across her is turned to lie along.
		auto Turn = RoomFor(Box, {}, On, Shape{1.0, 0.15, 0.1, ""}, 0, 0, 0, Tu);
		SIMTEST_CHECK(Turn && std::fabs(std::fabs(std::sin(Turn->Yaw)) - 1) < 1e-9, "a 2 m bar held across the trailer is turned a quarter to fit");
	}

	SIMTEST_SECTION("Filling the bed (owner: at least two wheels plus a couple of wings)");
	{
		std::vector<Laid> On;
		int Wheels = 0;
		for (int i = 0; i < 6; i++)
			if (auto At = RoomFor(Bed, BedFixed, On, Wheel, i % 2 ? 0.5 : -0.5, 2.5, 0, Tu))
			{
				Put(On, "wheel" + std::to_string(i), Wheel, *At, 95);
				Wheels++;
			}
		SIMTEST_CHECK(Wheels >= 4, "four wheels or more go in (stacked once the floor is full)");
		bool bStacked = false;
		for (const Laid& o : On) bStacked = bStacked || o.Lift > 0.2;
		SIMTEST_CHECK(bStacked, "some ride on others");
		auto W1 = RoomFor(Bed, BedFixed, On, Wing, 0, 2, 0, Tu);
		SIMTEST_CHECK(W1.has_value(), "a wing goes in too");
		if (W1) Put(On, "wingL", Wing, *W1, 15);
		auto W2 = RoomFor(Bed, BedFixed, On, Wing, 0, 2, 0, Tu);
		SIMTEST_CHECK(W2.has_value(), "and another");
		if (W1 && W2)
		{
			Put(On, "wingR", Wing, *W2, 15);
			SIMTEST_CHECK(W2->Lift > W1->Lift && W2->Lift < W1->Lift + Wing.H * 0.5, "the second wing nests in the first (less than half its height up)");
		}
		bool bIn = true, bLow = true;
		for (const Laid& o : On)
		{
			bIn = bIn && Inside(Bed, Footprint(o.S, o.X, o.Z, o.Yaw), Tu);
			bLow = bLow && o.Lift + o.S.H <= Tu.High + 1e-6;
		}
		SIMTEST_CHECK(bIn, "everything lies within her bed");
		SIMTEST_CHECK(bLow, "nothing stands higher than her stack allows");
		SIMTEST_CHECK(Apart(On), "nothing lies inside anything else");
		SIMTEST_CHECK(!Settle(On, Tu), "settled as laid: nothing moves");

		// Take out what is under a stacked wheel: it comes down.
		size_t Top = 0;
		for (size_t i = 0; i < On.size(); i++)
			if (On[i].Lift > On[Top].Lift && On[i].S.Nest.empty()) Top = i;
		const Room R = Footprint(On[Top].S, On[Top].X, On[Top].Z, On[Top].Yaw);
		const double Was = On[Top].Lift;
		const std::string TopId = On[Top].Id;
		std::vector<Laid> Less;
		for (const Laid& o : On)
		{
			const Room Q = Footprint(o.S, o.X, o.Z, o.Yaw);
			const bool bUnder = o.Id != TopId && o.Lift < Was && Q.X0 < R.X1 && R.X0 < Q.X1 && Q.Z0 < R.Z1 && R.Z0 < Q.Z1;
			if (!bUnder) Less.push_back(o);
		}
		SIMTEST_CHECK(Settle(Less, Tu), "taken from under it: the pile settles");
		for (const Laid& o : Less)
			if (o.Id == TopId) SIMTEST_CHECK(o.Lift < Was - 0.1, "the wheel that was on it comes down");
	}

	SIMTEST_SECTION("The box trailer: a roofed floor");
	{
		std::vector<Laid> On;
		std::vector<Room> Kit = {{-0.3, 0.3, -1.45, -1.0}};   // a booster pack at her front
		auto At = RoomFor(Box, Kit, On, Wheel, 0, 0, 0, Tu);
		SIMTEST_CHECK(At && Footprint(Wheel, At->X, At->Z, At->Yaw).Z0 >= -1.0 + Tu.Gap - 1e-6, "a wheel goes in behind the kit at her front");
		auto L = RoomFor(Box, Kit, On, Long, 0, 0, 0, Tu);
		SIMTEST_CHECK(!RoomFor(Box, Kit, On, Shape{0.15, 1.6, 0.15, ""}, 0, 0, 0, Tu), "nothing sticks out of her doors: a 3.2 m bar does not go");
		SIMTEST_CHECK(L.has_value(), "the 2.6 m bar does");
		SIMTEST_CHECK(!RoomFor(Box, Kit, On, Shape{0.3, 0.3, 1.4, ""}, 0, 0, 0, Tu), "nor anything taller than under her roof");
		int n = 0;
		for (int i = 0; i < 12; i++)
			if (auto P = RoomFor(Box, Kit, On, Wheel, 0, 1, 0, Tu))
			{
				Put(On, "w" + std::to_string(i), Wheel, *P, 95);
				n++;
			}
		bool bUnder = true;
		for (const Laid& o : On) bUnder = bUnder && Box.Y + o.Lift + o.S.H <= Box.Top + 1e-6;
		SIMTEST_CHECK(n >= 4 && bUnder, "a stack of wheels, all under her roof");
	}

	SIMTEST_SECTION("Their weight where they lie");
	{
		std::vector<Laid> On;
		Put(On, "a", Wheel, Spot{-0.5, 3.0, 0, 0}, 95);
		Put(On, "b", Starter, Spot{0.5, 1.0, 0, 0}, 19);
		const Weight W = Weigh(Bed, On);
		SIMTEST_NEAR(W.Kg, 114, 1e-9, "a wheel and a starter: 114 kg");
		SIMTEST_NEAR(W.Z, (95 * 3.0 + 19 * 1.0) / 114, 1e-9, "riding towards her tail, where the wheel is");
		SIMTEST_CHECK(W.X < 0, "and to her left");
		SIMTEST_CHECK(W.Y > Bed.Y && W.Y < Bed.Y + 0.3, "a little above her floor");
		SIMTEST_CHECK(Weigh(Bed, {}).Kg == 0, "empty: nothing");
	}
	SIMTEST_SECTION("Ratchet straps hook on what the load stands on");
	{
		// (0.19.0 playtest: a Scout's strap ran up to its cab roof. "You strap them to the floor!" A load on the roof
		// bars is lashed to the roof bars.)
		const StrapSurface Floor{-Bed.X, Bed.X, Bed.Y};
		const StrapEnds E = StrapAnchors(&Floor, -0.1, 0.1, Bed.Y);
		SIMTEST_NEAR(E.Y, Bed.Y, 1e-9, "a floor load: both ends at her floor's height, not up a side or on the roof");
		SIMTEST_NEAR(E.X0, -0.1 - StrapReach, 1e-9, "a hand's width out from the load on the near side");
		SIMTEST_NEAR(E.X1, 0.1 + StrapReach, 1e-9, "and on the far side");
		const StrapEnds W = StrapAnchors(&Floor, -Bed.X + 0.05, Bed.X - 0.05, Bed.Y);
		SIMTEST_CHECK(W.X0 >= -Bed.X - 1e-9 && W.X1 <= Bed.X + 1e-9 && W.X0 < -Bed.X + 0.05 && W.X1 > Bed.X - 0.05, "a bed-wide load: hooked at her floor's edges, inside them");
		const StrapEnds O = StrapAnchors(&Floor, -Bed.X - 0.2, 0.0, Bed.Y);
		SIMTEST_CHECK(O.X0 < -Bed.X - 0.2 && O.Y == Bed.Y, "a load over her side: just beyond its edge, at floor height");
		const StrapSurface Roof{-0.6, 0.6, 1.9};
		const StrapEnds R = StrapAnchors(&Roof, -0.5, 0.5, 1.9);
		SIMTEST_NEAR(R.Y, 1.9, 1e-9, "a roof load: lashed at the roof's height, not down to her floor");
		SIMTEST_CHECK(R.X0 >= -0.6 && R.X0 < -0.5 && R.X1 <= 0.6 && R.X1 > 0.5, "to the roof bars at its edges");
		const StrapEnds Up = StrapAnchors(&Floor, -0.1, 0.1, Bed.Y + 0.3);
		SIMTEST_NEAR(Up.Y, Bed.Y, 1e-9, "a load stood on another: strapped down to the floor under them");
		const StrapSurface High{-1, 1, Bed.Y + 1.2};
		SIMTEST_CHECK(StrapAnchors(&High, -0.1, 0.1, Bed.Y).Y <= Bed.Y, "never hooked above where the load stands");
		const StrapEnds G = StrapAnchors(nullptr, -0.2, 0.2, 0.3);
		SIMTEST_NEAR(G.Y, 0.3, 1e-9, "nothing under it measured: at the load's foot");
	}
	return SimTest::Finish("cargo_test");
}
