// What loose things are made of and how every rope, cable, chain and lead behaves, plain C++ (Docs/Physics.md).
//
// The game's loose things (shed gear, kit, workshop parts, cargo) are Chaos rigid bodies; their surfaces are
// Data/Physics/materials.json, made into Unreal physical materials by Physics/DIPhysicsMats. Every rope is a
// chain of Chaos beads (Physics/DIRope) laid out by Data/Physics/ropes.json; the sums it needs (how many beads,
// how far apart, how stiff the line is, when it breaks) are here so SimTest/Physics checks them without Unreal.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronPhysics
{
struct Material
{
	std::string Name;
	double Friction = 0.5;   // sliding
	double Static = 0.6;     // before it slides
	double Bounce = 0.1;     // restitution
};

struct Rope
{
	std::string Name;
	double DiaCm = 1.0;
	double KgPerM = 0.5;
	double BeadCm = 40;
	int MaxBeads = 48;
	double Stretch = 0.02;   // its extra length (a fraction) at its breaking load
	double BreakKn = 50;
	bool bFlat = false;
	std::string Model, Material;
	double Colour[3] = {0.2, 0.2, 0.2};
};

struct Table
{
	std::vector<Material> Materials;
	std::vector<Rope> Ropes;
	const Material* FindMaterial(const std::string& Name) const;
	const Rope* FindRope(const std::string& Name) const;
};

// Reads Data/Physics/materials.json ({"materials": {...}}) and ropes.json ({"ropes": {...}}) into one table.
// False (and why) on anything missing or out of its range.
bool ReadMaterials(const DeadIronSim::Json& J, Table& Out, std::string* Why = nullptr);
bool ReadRopes(const DeadIronSim::Json& J, Table& Out, std::string* Why = nullptr);

// ---- a rope as beads ----
// Fewest beads a rope ever has: its two ends and one between, so it always sags.
constexpr int MinBeads = 3;
// How many beads a rope this long (m) is made of: one a bead length, never fewer than MinBeads nor more
// than its MaxBeads (a long line's beads spread further apart instead).
int BeadsFor(const Rope& R, double LengthM);
// How far apart its beads may be (cm) for the rope to be this long (m) with N beads (N-1 links).
double LinkCm(double LengthM, int Beads);
// Each bead's mass (kg): the rope's own weight shared out, never under a tenth of a kilo, so Chaos's solver
// is never asked to hold a feather against a ten-tonne truck.
double BeadKg(const Rope& R, double LengthM, int Beads);
// The line as a spring that only pulls (N/m) for a length (m): its breaking load at its stretch.
double Stiffness(const Rope& R, double LengthM);
// How much longer (m) it is under a pull (N): straight from Stiffness, never more than at its breaking load.
double StretchUnder(const Rope& R, double LengthM, double PullN);
// Does a pull (N) break it? Wear 0 (new) .. 1 (frayed through) takes up to half its strength away.
bool Breaks(const Rope& R, double PullN, double Wear = 0.0);
// Its radius for collision (cm): at least 1 cm, so a thin wire still lies on the ground and on a truck's bed
// instead of slipping between the physics' contact points.
double CollideRadiusCm(const Rope& R);
} // namespace DeadIronPhysics
