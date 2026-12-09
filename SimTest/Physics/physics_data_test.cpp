// What loose things are made of and the ropes' sums (Source/DeadIron/Sim/Physics/PhysicsData.h) against the real data.
#include "simtest.h"

#include <cmath>
#include <string>

#include "Gear/Gear.h"
#include "Kit/Items.h"
#include "Physics/PhysicsData.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronPhysics;

int main()
{
	SIMTEST_SECTION("Data/Physics");
	DeadIronSim::Json M, R, G;
	std::string Err;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Physics/materials.json", M, &Err), "materials.json parses");
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Physics/ropes.json", R, &Err), "ropes.json parses");
	Table T;
	SIMTEST_CHECK(ReadMaterials(M, T, &Err), "every material reads (friction, static at least sliding, bounce 0..1)");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	SIMTEST_CHECK(ReadRopes(R, T, &Err), "every rope reads (sizes, weights, strength in range, a model and a /Game material)");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	const Material* Steel = T.FindMaterial("steel");
	const Material* Rubber = T.FindMaterial("rubber");
	SIMTEST_CHECK(Steel && Rubber, "steel and rubber are there");
	if (Steel && Rubber)
	{
		SIMTEST_CHECK(Rubber->Friction > Steel->Friction, "rubber grips better than steel");
		SIMTEST_CHECK(Rubber->Bounce > Steel->Bounce, "and bounces more");
	}
	for (const char* Need : {"winchWire", "kineticRope", "strap", "liftChain", "powerLead", "chargerLead", "airHose", "washerHose"})
		SIMTEST_CHECK(T.FindRope(Need) != nullptr, (std::string("the ") + Need + " is there").c_str());

	SIMTEST_SECTION("Every piece of shed gear is made of a material that exists, at a real weight");
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Gear/gear.json", G, &Err), "gear.json parses");
	DeadIronGear::Table GT;
	SIMTEST_CHECK(DeadIronGear::ReadTable(G, GT, &Err), "gear.json reads");
	bool bAll = true;
	for (const DeadIronGear::Kind& K : GT.Kinds)
		if (!T.FindMaterial(K.Mat))
		{
			std::printf("       %s: no material %s\n", K.Prop.c_str(), K.Mat.c_str());
			bAll = false;
		}
	SIMTEST_CHECK(bAll, "every gear kind's mat is in materials.json");
	const DeadIronGear::Kind* Tyres = GT.Find("tyre_stack");
	const DeadIronGear::Kind* Stand = GT.Find("axle_stand");
	SIMTEST_CHECK(Tyres && Stand && Tyres->Kg > Stand->Kg * 10.0, "a stack of tyres weighs far more than an axle stand");
	DeadIronSim::Json Bad;
	SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"kinds\": {\"x\": {\"name\": \"x\", \"kg\": 0}}}", Bad), "a weightless row parses");
	SIMTEST_CHECK(!DeadIronGear::ReadTable(Bad, GT), "and is refused");

	SIMTEST_SECTION("Every kit item is made of a material that exists");
	DeadIronKit::ItemTable Items;
	SIMTEST_CHECK(Items.LoadFile("Data/Kit/items.json", &Err), "items.json reads");
	bool bKit = true;
	for (const DeadIronKit::ItemKind& K : Items.All())
		if (!T.FindMaterial(K.Mat))
		{
			std::printf("       %s: no material %s\n", K.Id.c_str(), K.Mat.c_str());
			bKit = false;
		}
	SIMTEST_CHECK(bKit, "every kit item's mat is in materials.json");
	const DeadIronKit::ItemKind* Plank = Items.Find("plank");
	SIMTEST_CHECK(Plank && Plank->Mat == "wood", "a plank is wood");

	SIMTEST_SECTION("A rope as beads");
	const Rope* Wire = T.FindRope("winchWire");
	const Rope* Kinetic = T.FindRope("kineticRope");
	if (Wire && Kinetic)
	{
		SIMTEST_CHECK(BeadsFor(*Wire, 0.0) == MinBeads, "a line reeled right in still has its ends and one bead between");
		SIMTEST_CHECK(BeadsFor(*Wire, 9.0) == int(std::ceil(900.0 / Wire->BeadCm)) + 1, "9 m of wire is a bead every bead length");
		SIMTEST_CHECK(BeadsFor(*Wire, 45.0) == Wire->MaxBeads, "45 m is capped at its most beads");
		SIMTEST_NEAR(LinkCm(9.0, 21), 45.0, 1e-9, "9 m in 21 beads: 45 cm links");
		SIMTEST_CHECK(BeadKg(*Wire, 1.0, 40) >= 0.1, "no bead is lighter than a tenth of a kilo");
		SIMTEST_NEAR(BeadKg(*Wire, 45.0, 64), 0.5 * 45.0 / 64.0, 1e-9, "45 m of wire's weight shared over its beads");
		// Stretch: a kinetic rope gives a lot (that is the point of it), a steel wire hardly at all.
		const double KStretch = StretchUnder(*Kinetic, 9.0, 40000.0);
		const double WStretch = StretchUnder(*Wire, 9.0, 40000.0);
		SIMTEST_CHECK(KStretch > 20.0 * WStretch, "under 40 kN a kinetic rope stretches far more than wire");
		SIMTEST_NEAR(StretchUnder(*Kinetic, 9.0, Kinetic->BreakKn * 1000.0), Kinetic->Stretch * 9.0, 1e-9, "at its breaking load it has stretched its full stretch");
		SIMTEST_NEAR(StretchUnder(*Kinetic, 9.0, 1e9), Kinetic->Stretch * 9.0, 1e-9, "and never more");
		SIMTEST_CHECK(StretchUnder(*Wire, 9.0, -5.0) == 0.0, "a line never pushes");
		SIMTEST_CHECK(Stiffness(*Wire, 20.0) < Stiffness(*Wire, 10.0), "a longer line is springier");
		SIMTEST_CHECK(!Breaks(*Kinetic, 70000.0) && Breaks(*Kinetic, 76000.0), "a kinetic rope holds 70 kN and breaks at 76");
		SIMTEST_CHECK(Breaks(*Kinetic, 40000.0, 1.0), "frayed through, half its strength is gone");
		SIMTEST_CHECK(CollideRadiusCm(*Wire) >= 1.0, "a thin wire still collides as a centimetre");
	}
	return SimTest::Finish("physics_data_test");
}
