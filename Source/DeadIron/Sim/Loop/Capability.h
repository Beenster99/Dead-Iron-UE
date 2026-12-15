// CLOSING THE GAME LOOP, stage L0 (Docs/Loop.md "What a truck can do"), plain C++17 with no Unreal types.
//
// One shared list of what a truck can do, worked out from the truck and its fitted kit as it stands, so a
// truck with its winch off does not count as having one. L1's capability jobs ("needs a crane", "needs 8
// tonnes towing"), L2's briefs and L5's weather windows all read it.
//
// Read from the same places the game drives the truck from, so the list never says what the truck can't do:
//   - her tuning as the game builds it for her (Vehicle/UDIVehicleUpgradeSubsystem::Retune: her kind's
//     Data/Sim/Vehicles JSON, the engine in her bay, then her working upgrades' edits): her front and rear
//     winches (Sim/Recovery's keys), her deck (Sim/Haul), her drawbar's rating and underlift (Sim/Vehicle/
//     Hitch), her blade and spade (Sim/VehicleUpgrades/GroundKit), her tracks, her air intake and snorkel;
//   - what is on her: a part's place in Gone is not there (the winch off, the snorkel off);
//   - her crane: the crane upgrade on her and working (Sim/VehicleUpgrades/TruckCrane RigOf), or her own
//     (the Drover's, given by the game);
//   - Data/Loop/loop.json for what no tuning says: each kind's payload, and a towing rating for a kind
//     whose tuning has none, the payload a set of springs adds, and how well each set of tyres does in snow.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronVehicleUpgrades
{
class Book;
using Fitted = std::vector<std::pair<std::string, double>>;
}

namespace DeadIronLoop
{
// The list. Weights in kg, lengths in m; 0 for none.
struct Capabilities
{
	double WinchKg = 0;       // her front winch's pull (kg-force: its safety clutch's slip)
	double WinchLine = 0;     // m of line on its drum
	double RearWinchKg = 0;   // a second winch (at her back, or the Surveyor's bumper)
	double CraneKg = 0;       // the most her crane lifts (close in, legs down)
	double CraneReach = 0;    // m out from its slewing ring at full stretch
	double DeckKg = 0;        // the heaviest truck her deck carries
	double UnderliftKg = 0;   // the most her underlift takes on a truck's front axle
	double TowKg = 0;         // her drawbar's rating (the heaviest trailer or towed truck)
	double PayloadKg = 0;     // what she carries on her bed or floor
	double WadeM = 0;         // how deep she wades before her engine drinks (her intake or snorkel's head)
	int Snow = 0;             // 0 road tyres .. 3 chains or tracks
	bool Tracked = false, Blade = false, Spade = false;

	bool operator==(const Capabilities& O) const;
	// A need's measure ("winch", "crane", "tow"...): its number here (a switch 1 or 0); -1 for an unknown id.
	double Of(const std::string& Id) const;
	// As one line for the network ("" never: every field is written).
	std::string Save() const;
	bool Load(const std::string& Text);
	// For the truck's sheet: "winch 8.2 t, crane 2.5 t at 1.6 m, tows 6 t, carries 4 t, wades 1.2 m, good in snow".
	std::string Words() const;
};

// What a job asks of a truck: a capability by id, at least Least of it ("crane" 2000 kg; "tracks" 1).
struct Need
{
	std::string Id;
	double Least = 0;
	// "crane:2000", "winch", "tracks": the forms a job's data writes (Data/Contracts/types.json in L1).
	static bool Parse(const std::string& Text, Need& Out);
	// "needs a crane (2 t)", "needs 8 t towing", "needs tracks": what a card shows.
	std::string Words() const;
};
// Every capability id a Need may name.
const std::vector<std::string>& NeedIds();
bool Meets(const Capabilities& C, const Need& N);
bool MeetsAll(const Capabilities& C, const std::vector<Need>& Ns);
// What is missing for a list of needs, in words ("needs a crane (2 t), needs 8 t towing"); "" for none.
std::string Missing(const Capabilities& C, const std::vector<Need>& Ns);

// Data/Loop/loop.json "capability".
struct CapabilityTuning
{
	struct Kind
	{
		double PayloadKg = 0;   // her bed or floor's rated load as she comes
		double TowKg = 0;       // her drawbar's rating where her tuning has no "tow" block
	};
	std::map<std::string, Kind> Kinds;
	std::map<std::string, double> PayloadBy;   // an upgrade on her and working: payload times this
	std::map<std::string, int> SnowBy;         // an upgrade on her and working: her snow grade (the best one)
	int SnowOwn = 1;                           // her own tyres' snow grade
	double WadeMargin = 0.15;                  // m kept under her intake (spray, a bow wave)
	bool Load(const DeadIronSim::Json& J);
};

// What the capability list is worked out from (see the file's header).
struct CapabilityInputs
{
	std::string Kind;
	const DeadIronSim::Json* Tuned = nullptr;   // her tuning as Retune builds it (her kind's if no upgrades)
	std::vector<std::string> Gone;               // her places with nothing in them (Teardown::Gone)
	const DeadIronVehicleUpgrades::Book* Upgrades = nullptr;
	DeadIronVehicleUpgrades::Fitted On;          // her upgrades and each one's effect (0..1)
	double OwnCraneKg = 0, OwnCraneReach = 0;    // her own crane (not an upgrade), when it is on her
};
Capabilities CapabilitiesOf(const CapabilityTuning& T, const CapabilityInputs& In);
} // namespace DeadIronLoop
