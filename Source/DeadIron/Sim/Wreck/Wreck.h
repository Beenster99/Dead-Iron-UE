// WRECKS THAT ARE HARD TO FIND (Docs/Wreck.md), plain C++17 with no Unreal types. The director deals a
// rumoured wreck with a lie (Director.h LieRule: barn, trees, buried, sections, fire, flood); this says what
// each lie does to the wreck and its place, the same on every machine from the deal's own luck:
//   - BARN:     an old open-fronted shed stood over it, its open front to the track. You only find it by
//               walking in (FoundWithin), and it comes out the front only: the walls are solid to the truck.
//   - TREES:    in a wood (the place's setting is "trees"): only seen from close to, trees all round to
//               winch round (and from).
//   - BURIED:   sunk in soft ground to its axles (every wheel's Sink): dig it out, then winch.
//   - SECTIONS: someone has had a go at it: some parts lie apart round about (to carry home, or leave),
//               some are gone altogether.
//   - FIRE:     burnt out: every part's paint gone to rust and soot, the glass, rubber and canvas burnt away.
//   - FLOOD:    left in the wet: silt in and over everything, rust low down; its engine full of water (the
//               director's "drowned" condition).
// Every wreck is old (Age) whatever its lie. Numbers: Data/Wreck/wreck.json.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronWorkshop
{
class Register;
struct PartFinish;
} // namespace DeadIronWorkshop

namespace DeadIronWreck
{
enum class Lie : uint8_t
{
	None,
	Barn,
	Trees,
	Buried,
	Sections,
	Fire,
	Flood,
	Count
};
const char* LieName(Lie L);
bool LieByName(const std::string& Name, Lie& Out);
// What the caller's lie is called in a line: "in an old shed", "in the trees" ...
const char* LieWords(Lie L);

struct LieTuning
{
	double FoundWithin = 35;    // m: someone this near has found it
	double Sink = 0;            // m each wheel starts sunk (Buried)
	int Apart[2] = {0, 0};      // parts lying apart round it (Sections), at least .. at most
	int Missing[2] = {0, 0};    // parts gone altogether
	double ScatterNear = 5, ScatterFar = 16;   // m from it the pieces lie
};

// The shed over a wreck in a barn: FredDibnah's open-fronted lean-to (/Game/Env/FredDibnah/context/
// SM_context_farm_lean_to, 18.7 x 9 m, roof at 4 m), in its own glb frame (x along, z out of the open
// front, metres; Unreal yaw turns local +x toward local +z). Its walls as the truck sim's circles.
struct BarnTuning
{
	std::string Asset = "/Game/Env/FredDibnah/context/SM_context_farm_lean_to.SM_context_farm_lean_to";
	double TruckX = -2.3, TruckZ = 0.4;   // where the wreck stands in it (the wide west bay), nose out (+z)
	double Sink = 0.2;                    // m it stands below the ground at its middle
	double PostR = 0.3, Step = 0.45;      // the walls' circles: radius and spacing
	// Its solid walls (local x0, z0 to x1, z1): the back, both ends and the bay dividers.
	struct Wall
	{
		double X0, Z0, X1, Z1;
	};
	std::vector<Wall> Walls = {{-9.0, -4.0, 9.0, -4.0}, {-9.0, -4.0, -9.0, 3.8}, {9.0, -4.0, 9.0, 3.8}, {0.0, -4.0, 0.0, 4.0}, {4.5, -4.0, 4.5, 4.0}, {-4.5, -4.0, -4.5, -3.8}};
};

struct Tuning
{
	double Age = 0.97;          // every wreck's body age (the workshop's 0 sound .. 1 a wreck)
	LieTuning Lies[int(Lie::Count)];
	BarnTuning Barn;
	// Parts that may come off a wreck in sections (place-id patterns, a `*` ends a prefix), and the ones
	// a fire burns away (and patterns: any part made only of glass, rubber, canvas, wood or lenses burns too).
	std::vector<std::string> SectionParts = {"door*", "bonnet*", "wing*", "rearWing*", "tailgate", "bedSide*", "bumper", "lamp*", "mirror*", "radiator", "starter", "headboard", "hoops", "roof", "screen*"};
	std::vector<std::string> BurnParts = {"screen*", "hose*", "fanBelt", "fuelLine", "intakeHose", "fuse*", "seat*", "hoops"};

	Tuning();
	void Read(const DeadIronSim::Json& J);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
	const LieTuning& Of(Lie L) const { return Lies[int(L) < int(Lie::Count) ? int(L) : 0]; }
};

// A place-id pattern ("door*") matches a place.
bool Matches(const std::string& Pattern, const std::string& Id);

struct Circle
{
	double X = 0, Z = 0, R = 0;
};
// The barn over a wreck at (X, Z) whose way out is Out (a unit vector in sim x, z: toward the track).
struct Barn
{
	double X = 0, Z = 0;        // its middle (sim m)
	double Yaw = 0;             // Unreal degrees (its glb +z, the open front, turned to Out)
	double TruckYaw = 0;        // the wreck's Unreal yaw in it (nose along Out)
	std::vector<Circle> Walls;  // sim m
};
Barn BarnFor(double TruckX, double TruckZ, double OutX, double OutZ, const BarnTuning& T);
// Whether a circle at (X, Z) of radius R is clear of every wall.
bool ClearOfWalls(const Barn& B, double X, double Z, double R);

// One part of a wreck in sections: lying apart (where, sim m) or gone altogether.
struct Piece
{
	std::string Id;
	bool bLying = false;
	double X = 0, Z = 0, Yaw = 0;
};
// The parts a wreck in sections has off it, from Seed: only of SectionParts, only those on it now (not in
// Gone), and none another part still on it hangs on.
std::vector<Piece> Sections(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, uint32_t Seed, const LieTuning& L, const Tuning& T, double AtX, double AtZ);
// The parts a fire burns away (of those on it now).
std::vector<std::string> BurntAway(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const Tuning& T);

// What a lie does to a part's finish (U: the part's own 0..1 luck). Low: the part is low on the wreck (a
// wheel, axle, spring, sill, bumper: the wet gets at it first).
void Burn(DeadIronWorkshop::PartFinish& F, double U, bool bHoley);
void Silt(DeadIronWorkshop::PartFinish& F, double U, bool bLow);
void Bury(DeadIronWorkshop::PartFinish& F, double U, bool bLow);
// A part low on a wreck (wheels, axles, springs, shafts, bumpers, sills, the sump).
bool Low(const std::string& Id);
// A part's own luck from the wreck's seed (0..1).
double PartLuck(uint32_t Seed, const std::string& Id);
} // namespace DeadIronWreck
