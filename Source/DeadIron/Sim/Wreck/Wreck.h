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
//
// A FALLEN TREE may lie across a wreck (most often one in the trees): its root on the ground to one side,
// its trunk over the wreck. While it lies across, the wreck can't be moved; a winch's hook on its trunk
// drags it off (it slides once the pull passes its Drag, its top trailing behind the hook), and once no
// part of its trunk is over the wreck the wreck is free. (A chainsaw may come later: it would cut the trunk
// where it crosses, which is Log::Cut; nothing sets it yet.)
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

// A fallen tree across a wreck (wreck.json "fallenTree").
struct LogTuning
{
	double Chance[int(Lie::Count)] = {0, 0, 0.6, 0.15, 0.15, 0.1, 0.2}; // by lie
	std::string Asset = "/Game/Map/Trees/SM_Tree_ash_0_bare.SM_Tree_ash_0_bare";
	double Length = 13.4;      // m, root to top (the mesh's height)
	double Trunk = 9;          // m of it, from the root, that is stout enough to pin a wreck
	double Root = 3.5;         // m from the wreck's middle to the root, across it
	double Hook = 1.5;         // m from the root along the trunk: where a hook or strap goes on it
	double HookHeight = 0.6;   // m above the ground there
	double Rest = 1.6;         // m above the ground where the trunk lies on the wreck
	double WreckR = 1.6;       // m: the wreck's own radius (the trunk is off it once further than this)
	double Drag = 14000;       // N: the pull it takes to slide it
	double Give = 2.0e-6;      // m it slides for each N over Drag (one tick: about a winch cable's stretch)
	double MaxSpeed = 0.5;     // m/s it slides at most
	double Skew = 25;          // degrees either side of straight across the wreck it may lie
};

struct Tuning
{
	double Age = 0.97;          // every wreck's body age (the workshop's 0 sound .. 1 a wreck)
	LieTuning Lies[int(Lie::Count)];
	BarnTuning Barn;
	LogTuning Log;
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
// A fallen tree (sim m; Yaw: the way from its root to its top, radians, atan2(z, x)).
struct Log
{
	double X = 0, Z = 0;     // its root
	double Yaw = 0;
	double Cut = -1;         // (room for a chainsaw: m from the root where it is cut through, -1 whole)
	double HookX() const;    // where a hook goes on it
	double HookZ() const;
	double Hook = 1.5;
	double TopX(double L) const;
	double TopZ(double L) const;
};
// Whether a wreck of this lie (from its seed) has a tree across it.
bool HasLog(Lie L, uint32_t Seed, const LogTuning& T);
// The tree across a wreck at (X, Z) facing Heading (radians, atan2(z, x) of its nose), from Seed.
Log LogOver(double X, double Z, double Heading, uint32_t Seed, const LogTuning& T);
// How near (m) the stout part of its trunk comes to (X, Z).
double LogGap(const Log& G, double X, double Z, const LogTuning& T);
// Whether it still lies across the wreck at (X, Z).
bool Across(const Log& G, double X, double Z, const LogTuning& T);
// A pull of Tension (N) on its hook from (FromX, FromZ) for Dt s: slides it toward the pull (its top
// trailing) once the pull passes its Drag. Returns how far (m) the hook moved.
double Drag(Log& G, double FromX, double FromZ, double Tension, double Dt, const LogTuning& T);
// How high (m above the ground at its root) the trunk is raised toward its top: resting on the wreck while
// across it (its pitch, radians), else lying flat.
double LogPitch(const Log& G, double WreckX, double WreckZ, const LogTuning& T);

// A part low on a wreck (wheels, axles, springs, shafts, bumpers, sills, the sump).
bool Low(const std::string& Id);
// A part's own luck from the wreck's seed (0..1).
double PartLuck(uint32_t Seed, const std::string& Id);
} // namespace DeadIronWreck
