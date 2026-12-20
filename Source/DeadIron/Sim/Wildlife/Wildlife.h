// THE MAP'S WILDLIFE (environment plan E7, Docs/Wildlife.md). Plain C++17.
//
// The person (17 Dec 2026): "I have bad experiences of the models we will find for this, so maybe only seen at distance".
// So every beast and bird here keeps its distance, as real ones on a Scottish hill do: the sheep move off, the red deer
// lift their heads at 400 m and bolt at 300, the roe slip into the trees, the grouse sit tight until you are almost on
// them then whirr away low and drop out of sight, the crows lift and land further off, the buzzards and the eagle stay
// high. Nothing is drawn nearer than its kind's fade (FadeNear .. FadeFull, metres from this machine's camera).
//
// Homes come from the map pack's Wildlife/wildlife.json (Tools/map/make_wildlife.py: the ground types' rules), the same
// on every machine. Each group near anyone (its kind's wake distance) is woken: its animals placed round its home from
// its seed and the server's clock, then moved each frame by their kind's rules away from every person near (on foot or
// driving), back toward home when nobody is. Every machine runs its own (nothing replicates): they see near enough the
// same, as everyone's positions are the same.
//
// Sim metres, x east, z south, y up; a heading is radians from +x toward +z (as the map tools' yaw).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;

// The groups' kinds, as wildlife.json names them.
enum class EWild : uint8_t { Sheep, RedDeer, RoeDeer, Grouse, Buzzard, Kestrel, GoldenEagle, HoodedCrow, Rook, Gull, CarrionCrow, Count };

// What is drawn: one model set each (Tools/wildlife/make_beasts.py, make_birds.py).
enum class EWildModel : uint8_t
{
	Ewe, Lamb, Hind, Stag, Roe, RoeBuck,                                   // beasts: SM_Beast_<name>_<pose>[_<variant>]
	Buzzard, Kestrel, GoldenEagle, HoodedCrow, Rook, Gull, Goose, RedGrouse, CarrionCrow, // birds: SM_Bird_<name>_<pose>
	Count
};
// The beasts' poses (make_beasts.py POSES) and the birds' (make_birds.py POSES_ALL), in their files' order.
enum class EBeastPose : uint8_t { Stand, Graze, Alert, Lie, Walk0, Walk1, Walk2, Walk3, Run0, Run1, Run2, Run3, Count };
enum class EBirdPose : uint8_t { Flap0, Flap1, Flap2, Flap3, Glide, Closed, Perch, Count };

const char* WildKindName(EWild K);
EWild WildKindByName(const std::string& Name);   // Count when unknown
const char* WildModelName(EWildModel M);          // "ewe", "red_grouse", ...
bool WildModelIsBird(EWildModel M);
int WildModelVariants(EWildModel M);              // the beasts' coat variants (1 for birds and the roe buck)
const char* BeastPoseName(EBeastPose P);
const char* BirdPoseName(EBirdPose P);

struct FWildGroup
{
	EWild Kind = EWild::Sheep;
	double X = 0, Z = 0;   // its home
	double R = 80;         // m round home it keeps to
	int N = 1;
	uint32_t Seed = 1;
};
struct FWildSkein
{
	double X = 0, Z = 0, TX = 0, TZ = 0;   // the roost, the feeding field
	int N = 40;
};

// Someone the wildlife minds: a player on foot or driving (every pawn).
struct FWildObserver
{
	double X = 0, Y = 0, Z = 0;
	double Speed = 0;   // m/s (a vehicle coming on fast scares them sooner)
};

// What the wildlife reads of the world, set by the game each frame.
struct FWildWorld
{
	std::function<double(double, double)> Height;   // ground y (m) at (x, z)
	std::function<int(double, double)> Type;         // ground type (Docs/GroundTypes.md) or -1
	double Hour = 12.0;     // local clock, 0..24
	int DayOfYear = 172;
	double Wind = 4.0;      // m/s
	double Rain01 = 0.0;    // 0..1 (Dead Iron's scale)
	double Air = 12.0;      // C
	double Humidity = 75.0; // %
	double DayLight = 1.0;  // 0 night .. 1 day
};

// One thing to draw this frame.
struct FWildDraw
{
	EWildModel Model = EWildModel::Ewe;
	uint8_t Pose = 0;       // EBeastPose or EBirdPose
	uint8_t Variant = 0;
	double X = 0, Y = 0, Z = 0;   // its feet (a beast, a bird on the ground) or its body's middle (a bird in the air)
	double Heading = 0;     // radians from +x toward +z
	double Pitch = 0;       // radians, nose up + (birds climbing or dropping)
	double Roll = 0;        // radians, right wing down + (a bird banking)
	double Scale = 1.0;
	double Fade = 1.0;      // 0 hidden .. 1 fully drawn (the distance fade from this machine's camera)
};

// Each kind's distances (m): from this machine's camera it is hidden nearer than FadeNear, fully drawn from FadeFull,
// and not drawn at all past Far; woken when anyone is within Wake of its home (plus its range).
struct FWildKindRules
{
	double FadeNear, FadeFull, Far, Wake;
};
const FWildKindRules& WildRules(EWild K);

class FWildlife
{
public:
	bool Load(const std::string& Path, std::string* Error = nullptr);
	bool Read(const Json& J, std::string* Error = nullptr);
	void Reset();

	const std::vector<FWildGroup>& Groups() const { return Groups_; }
	const std::vector<FWildSkein>& Skeins() const { return Skeins_; }
	const std::vector<std::pair<double, double>>& MidgeSpots() const { return Midges_; }

	// One step: Now the server's seconds (the same on every machine), Dt this frame's seconds, the people about, the
	// world, and this machine's camera (for the fade). Fills Drawn().
	void Update(double Now, double Dt, const std::vector<FWildObserver>& People, const FWildWorld& W, double CamX, double CamY, double CamZ);
	const std::vector<FWildDraw>& Drawn() const { return Draw_; }

	// The midges now (0 none .. 1 a bad evening): summer, still air, damp, no rain, warm enough; worst round dawn and dusk.
	static double MidgeLevel(const FWildWorld& W);
	// The midge spots within Radius of (x, z), nearest first, at most Max.
	void MidgesNear(double X, double Z, double Radius, int Max, std::vector<std::pair<double, double>>& Out) const;

	// For the tests and the log.
	int AwakeGroups() const;
	int AnimalsAwake() const;
	// The nearest drawn animal (Fade > 0) to (x, z), metres; 1e9 with none. Of a kind, or any (Count).
	double NearestDrawn(double X, double Z, EWild Kind = EWild::Count) const;

	struct FAnimal
	{
		EWildModel Model = EWildModel::Ewe;
		uint8_t Variant = 0;
		double X = 0, Y = 0, Z = 0;
		double AnchorX = 0, AnchorZ = 0;   // its own spot near home
		double Heading = 0, Speed = 0;
		double Alt = 0;          // birds: m above the ground (0 on it)
		double Timer = 0;        // seconds left in what it is doing
		double Phase = 0;        // the gait's or the wingbeat's cycle, 0..1
		double Pitch = 0, Roll = 0;
		uint8_t Pose = 0;
		uint8_t State = 0;       // the kind's own (see Wildlife.cpp)
		bool bHidden = false;    // in the heather, the trees, on a perch out of sight
		double Scale = 1.0;
		uint32_t Rng = 1;
	};
	struct FAwake
	{
		int Group = -1;
		std::vector<FAnimal> A;
		double HomeX = 0, HomeZ = 0;   // where the group is now at home (a flushed covey's landing place, for a while)
		double Moved = 0;              // seconds until it goes back to its own home
		double CircleX = 0, CircleZ = 0, CircleR = 60, CircleT = 0;   // a bird of prey's thermal
	};
	const std::vector<FAwake>& Awake() const { return Awake_; }

private:
	std::vector<FWildGroup> Groups_;
	std::vector<FWildSkein> Skeins_;
	std::vector<std::pair<double, double>> Midges_;
	std::vector<FAwake> Awake_;
	std::vector<FWildDraw> Draw_;
	// Groups by 500 m cell, for waking the ones near anyone.
	double CellX0 = 0, CellZ0 = 0;
	int CellsX = 0, CellsZ = 0;
	std::vector<std::vector<int>> Cells;
	double LastWake = -1e9;
	// The skeins in flight: when each set off (server seconds, -1 on the ground) and which way (0 to the field, 1 home).
	std::vector<double> SkeinT0_;
	std::vector<int> SkeinDir_;
	double LastHour_ = -1.0;

	void Wake(const std::vector<FWildObserver>& People, const FWildWorld& W, double Now);
	void StartGroup(FAwake& G, const FWildWorld& W, double Now);
	void StepGroup(FAwake& G, double Now, double Dt, const std::vector<FWildObserver>& People, const FWildWorld& W);
	void StepSkeins(double Now, const FWildWorld& W, double CamX, double CamY, double CamZ);
};
} // namespace DeadIronSim
