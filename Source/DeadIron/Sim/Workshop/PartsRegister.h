// Taking a truck apart and putting her back together: Dead Iron's parts register and its rules
// (src/sim/parts.ts at 64766a9), in plain C++17 with no Unreal types.
//
// The register is the Vehicles thread's export of Dead Iron's own (Data/Vehicles/<kind>/vehicle.json,
// group "part"): every place on a kind where a part comes off, what holds it (bolts for the spanner,
// screws for the screwdriver, or nothing but its weight: by hand), where the fixings are, its mass,
// what is over it in its way (`under`), what it hangs on (`on`), whether her bonnet must be open, and
// for a road wheel which wheel it is (it comes off only with that corner jacked clear).
//
// A truck's teardown state is TruckState.Gone (the places with nothing in them: the truck sim reads
// it, so a wheel gone puts her corner on its drum, the engine gone drives nothing) plus what this file
// keeps: which bolts of each place are out (a bitmask, Dead Iron `unbolted`), which hinged panels are
// open, and which wheels are jacked. The host is the only one that changes it; the Unreal side
// (Workshop/DITeardownComponent) replicates it and writes Gone and MassOff into the truck sim.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronWorkshop
{
using DeadIronSim::V3;

enum class EFixing : uint8_t { Bolts, Screws, Hand };
enum class EDrawn : uint8_t { Body, Door, Bonnet, Lid, Wheel };
enum class ETool : uint8_t { None, Spanner, Screwdriver };

// One paintable or bare surface of a part (a material slot of its mesh).
struct Surface
{
	std::string Tag;        // paint, paint_frame, paint_engine, paint_trim, raw_steel, glass...
	bool bPaintable = false;
	double Colour[3] = {0.5, 0.5, 0.5};   // linear RGB as Dead Iron drew it
	double Metallic = 0, Roughness = 0.7;
};

// A place on a kind where a part comes off (Dead Iron PartPlace), as vehicle.json has it.
struct Place
{
	std::string Id, Label;
	EFixing Fixing = EFixing::Bolts;
	EDrawn Drawn = EDrawn::Body;
	int Side = -1;                 // a door or bonnet panel: 0 her left, 1 her right
	std::vector<V3> Bolts;         // in the part's own frame (glTF, m, from its pivot)
	V3 Grip;                       // where it is held, same frame
	// Which way its bolts' heads face, the same frame (vehicle.json "boltOut"; bBoltOut false: the game finds
	// it from the part's shape, its thinnest side). A mirror's foot plates face out from the cab's side.
	V3 BoltOut;
	bool bBoltOut = false;
	V3 Pivot;                      // the pivot on the vehicle (glTF frame of the whole vehicle, m)
	std::vector<std::string> Under;   // parts over it, in its way
	std::vector<std::string> On;      // what it hangs on
	bool bOpen = false;            // only got at with her bonnet open
	bool bCab = false;             // on a cab that tips (not worked while tipped)
	bool bBed = false;             // on a tilt bed that turns on its pivot (vehicle.json "bed": the car transporter's)
	// Not drawn while any of these parts (an upgrade's, upg_<id>) is on her: vehicle.json "hiddenBy" (a towbar
	// where a rear winch or tow pack takes its place, Tools/vehicles/towbars.py).
	std::vector<std::string> HiddenBy;
	double Mass = 0;               // kg
	int Wheel = -1;                // a road wheel: which
	bool bEye = false;             // lifted by a crane's hook at its eye (the engine, the gearbox)
	V3 Eye;
	bool bAddon = false;           // not on her as she comes (the snorkel): her mass is without it
	bool bLeftOff = false;         // only for show, left off every truck (Dead Iron parts.leftOff)
	// A vehicle upgrade's place (Sim/VehicleUpgrades, Docs/VehicleUpgrades.md): its upgrade's id, and the
	// fitting point it bolts to. "" for her own parts. An upgrade is an add-on: not on her as she comes.
	// Its place has the same id on every kind that takes it ("upg_<id>"), and a loose one from any kind
	// goes on any of them.
	std::string Upgrade, Point;
	// (V5) Ballast: an upgrade whose weight doesn't count against her allowance (ballast blocks).
	bool Ballast = false;
	// An upgrade's slot ("winchDrum", "tyres"): two upgrades with the same slot are never on her at once
	// (one winch drum, one set of tyres). "" for none. The second is refused (ERefusal::SlotTaken).
	std::string Slot;
	// A part any of her like places takes (Docs/SparkPlugs.md): "plug" (a spark plug), "glow" (a glow plug).
	// A loose one goes in whichever hole of hers for it is empty, and from any kind. "" for none.
	std::string Swap;
	// (Docs/DieselConversion.md) A part one fuel's engine takes: "petrol" (a spark plug, the carburettor,
	// a petrol engine itself), "diesel" (a glow plug, the injection pump, a diesel engine), "" for any. It
	// goes on her only with an engine of that fuel in her (or none yet), and the truck sim sees it only
	// then: a petrol Scout has no injection pump to miss.
	std::string Fuel;
	// Places it goes in instead of (the diesel engine instead of her petrol one, in the same bay): it goes
	// on only once they are off, and they only once it is. What hangs on one of them hangs on it too.
	std::vector<std::string> Instead;
	// The truck sim's slot it stands for (the diesel engine is her "engine" to the sim, its fuel filter her
	// "fuelFilter"); "" for its own id. Her record of the part (wear, faults) is kept under it.
	std::string As;
	// The tool that put it on her (vehicle.json "maker", e.g. "engine_parts": Tools/vehicles/engine_parts.py).
	std::string Maker;
	bool bHinged = false;          // a door, bonnet panel, lid or tailgate that swings
	V3 HingeAxis;                  // its hinge's axis (part frame) and how far it swings open (degrees)
	double OpenDeg = 0;
	// The hinge line's point in the part's frame (vehicle.json hinge "at"): (0,0,0), its pivot, for every
	// part the exporter hinged; set for a door hinged afterwards whose mesh has its pivot elsewhere (the
	// Wayfarer's drop-down tail door, hinged along its bottom edge: Docs/CabDoors.md).
	V3 HingeAt;
	std::string File;              // parts/<id>.glb
	std::vector<Surface> Surfaces;
	bool Paintable() const;
};

// A piece of her that never come off but are worked as a part (her shell: the painted body; her frame:
// the chassis, cab floor and load bed). Blasted and painted in place, and they rust like the rest.
struct Fixed
{
	std::string Id, File;
	std::vector<Surface> Surfaces;
	bool bFrame = false;   // her frame ("fixed"): pointed at only when nothing else is in the way
};

class Register
{
public:
	std::string Kind;
	std::vector<Place> Places;
	std::vector<Fixed> Shells;     // "shell" and her frame, "fixed"
	// kg of vehicle upgrades her engine can carry (vehicle.json "upgradeAllowanceKg"; -1 none given:
	// no limit). Docs/VehicleUpgrades.md.
	double UpgradeAllowanceKg = -1;
	// Her cab tilts forward on a hinge (vehicle.json "tiltCab", the Drover's: the person, 2026-12-07, climbing on
	// top to reach the engine "is a bit challenging, and daft"). Its hinge line's point and axis (design frame:
	// x left, y up, z forward, m) and how far it tips (degrees about the axis, right-handed). Her "cab" piece and
	// every place marked "cab" turn with it while it is tipped (Teardown::bCabUp, drawn by the teardown).
	bool bTiltCab = false;
	V3 TiltAt, TiltAxis;
	double TiltDeg = 0;

	// From Data/Vehicles/<kind>/vehicle.json. False (and Error says why) if it doesn't read.
	bool Load(const DeadIronSim::Json& J, std::string* Error = nullptr);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);

	const Place* Find(const std::string& Id) const;
	int IndexOf(const std::string& Id) const;
	// The places empty as she comes, wreck or new: her add-ons and what is only for show (Dead Iron
	// goneAtStart without a decay record).
	std::vector<std::string> GoneAtStart() const;
	// kg of parts gone from her (Dead Iron goneMass): her mass is less by it. Her add-ons and what is
	// left off are not in her own mass, so one put on makes her heavier by its own.
	double GoneMass(const std::vector<std::string>& Gone) const;
	// kg of vehicle upgrades on her (their places not in Gone).
	double UpgradeMass(const std::vector<std::string>& Gone) const;

	// (Docs/DieselConversion.md) Her engine places: "engine" and whatever goes in instead of it.
	bool IsEngine(const Place& P) const;
	std::vector<std::string> Engines() const;
	// The engine place on her now ("" for none), and its fuel ("" for none, or an engine of no stated fuel).
	std::string EngineOn(const std::vector<std::string>& Gone) const;
	std::string FuelOn(const std::vector<std::string>& Gone) const;
	// The truck sim's slot for a place (its As, else its id).
	std::string SimSlot(const std::string& Id) const;
	// What the truck sim is told is gone from her: Gone, less the slots a place on her stands for (the
	// diesel engine is her "engine"), less every place of the other fuel to the engine in her (a petrol
	// Scout has no injection pump to miss; a converted one no carburettor).
	std::vector<std::string> SimGone(const std::vector<std::string>& Gone) const;
};

// Dead Iron CONFIG.parts.
struct Tuning
{
	double BoltTime[2] = {1.5, 2.0};   // seconds a bolt takes to turn, a sound truck's .. a wreck's
	double HandMost = 150;             // kg above which no hands lift a part: it goes on a crane's hook
	double OneHand = 20;               // kg above which it is carried in both hands
	double WheelFree = 200;            // N: a jacked wheel carrying less than this is clear to come off
};

// Why a part won't come off or go on now, for the hands' prompt (never a fault: what is in the way).
enum class ERefusal : uint8_t
{
	None,
	NoSuchPart,
	AlreadyOff,
	NotOff,          // fitting: something is in its place already
	InTheWay,        // parts over it still on (Blocking lists them)
	BonnetShut,      // only got at with her bonnet open
	CabTipped,       // a tipping cab's part while it's up
	BoltsIn,         // bolts or screws still in
	NotJacked,       // a wheel carrying her weight
	TooHeavy,        // over HandMost: a crane's job
	MountsGone,      // fitting: what it hangs on is off her (Blocking lists them)
	WrongKind,       // fitting: not this kind's part for this place
	NoBolt,          // turning: no such bolt, or a part with no fixings
	WrongTool,
	OverAllowance,   // fitting: an upgrade that takes her over the weight her engine can carry
	SlotTaken,       // fitting: an upgrade of the same slot is on her (Blocking names it)
	InsteadOn,       // fitting: what it goes in instead of (or what goes in instead of it) is on her (Blocking names it)
	WrongFuel,       // fitting: a part for the other fuel's engine (a spark plug in a diesel)
};

const char* RefusalText(ERefusal R);
ETool ToolFor(const Place& P);
// The torque a place's bolts are done up to (Nm; 0 for screws and what comes off by hand): a road wheel's
// nuts their WheelNutOf torque, an engine's or gearbox's mounts (on a crane's hook) 120, a heavy part's 90,
// a middling one's 50, a light one's 25. A bolt done up to less than TorqueShort of it is still in, but
// slack (Teardown::Slack).
double SpecTorque(const Place& P);

// A road wheel's nuts (the person, 1 Dec 2026: "please add bolts for all of the wheels"), by the size of
// its studs' circle, as real wheels go: a trailer's and a light 4x4's small nuts, a middling truck's M20
// and a heavy one's M22. Drawn by the game (Workshop/DITeardownComponent: ShowNuts) at AcrossFlats; done
// up with the torque wrench to Torque. Tools/workshop/wheel_nuts.py --check reads this table too.
struct WheelNut
{
	double UpTo;          // m: the stud circle's radius it is for, up to (the last row takes the rest)
	const char* Thread;   // the stud's thread
	double AcrossFlats;   // m, the nut's spanner size
	double Torque;        // Nm
};
// WHEEL_NUTS_BEGIN
constexpr WheelNut WheelNuts[] = {
	{0.065, "M12 x 1.5", 0.021, 90.0},    // a trailer's
	{0.110, "M14 x 1.5", 0.021, 130.0},   // a light 4x4's (the Scout, the Wayfarer)
	{0.150, "M20 x 1.5", 0.030, 450.0},   // a middling truck's (the Ranger, the Carrier, the Surveyor)
	{9.000, "M22 x 1.5", 0.032, 600.0},   // a heavy truck's (the Drover, the Colossus)
};
// WHEEL_NUTS_END
// The radius of a wheel's stud circle (m; 0 for a place with fewer than three bolts): the bolts' mean
// distance from the axle, which runs along the axis they are spread least on.
double StudCircle(const Place& P);
const WheelNut& WheelNutOf(const Place& P);
constexpr double TorqueShort = 0.9;

// A bolt (or screw) that can be turned now with the tool in hand: for the hands' highlights.
struct BoltMark
{
	std::string Place;
	int Bolt = -1;
	bool bOut = false;   // out now: it can be done back up; else it can be undone
	bool bSlack = false; // in, but done up short of its torque: the torque wrench can pull it up
};

// One truck's teardown, host side. Gone is the same list as TruckState.Gone (the Unreal side copies it
// across after each change).
class Teardown
{
public:
	const Register* Reg = nullptr;
	Tuning Tune;
	double Age = 0;                                 // 0 a sound truck .. 1 a wreck (her rust: bolts take longer)
	std::vector<std::string> Gone;
	std::map<std::string, uint32_t> Unbolted;       // by place: bit i set while bolt i is out
	std::map<std::string, uint32_t> Slack;          // by place: bit i set while bolt i is in but short of its torque
	std::set<std::string> Opened;                   // hinged parts swung open
	std::set<int> Jacked;                           // wheels with a jack under them
	std::vector<double> WheelLoad;                  // N, per wheel, from the sim's last step
	// A kind with no bonnet panel or lid gets at her engine another way (the Drover's cab tips forward,
	// Dead Iron cabTilt): this is that, up.
	bool bCabUp = false;

	void Start(const Register& R, double InAge = 0);
	bool IsGone(const std::string& Id) const;
	uint32_t BoltsOut(const std::string& Id) const;
	uint32_t SlackOf(const std::string& Id) const;
	static uint32_t AllOut(const Place& P) { return P.Bolts.empty() ? 0u : (P.Bolts.size() >= 32 ? 0xFFFFFFFFu : ((1u << P.Bolts.size()) - 1u)); }
	// Free to lift off: by hand, or every bolt out.
	bool Loose(const Place& P) const;
	// A bonnet or lid held open lifts off its hinges, its hinge bolts left in it, with nothing else off her
	// first (the person, 3 Dec 2026: "A bonnet should be removable without the need to remove anything
	// else"; an old Land Rover's does just that).
	bool LiftsOffHinges(const Place& P) const;
	// Her bonnet open (a side panel or a one-piece lid open or gone; with neither, her cab tipped up).
	bool BonnetOpen() const;
	bool IsOpen(const std::string& Id) const { return Opened.count(Id) > 0 || IsGone(Id); }
	// What is in a part's way now: the parts over it still on, and what hangs on it still on.
	std::vector<std::string> InTheWay(const Place& P) const;
	// What it hangs on that is off her now (it can't go on until they are).
	std::vector<std::string> MountsGone(const Place& P) const;
	// Got at: nothing over it, her bonnet open if it needs that, a tipping cab down.
	ERefusal Reach(const Place& P, std::vector<std::string>* Blocking = nullptr) const;
	bool WheelFree(const Place& P) const;
	double BoltTime() const;

	// A bolt (I) turned out (bOut) or back in, with Tool in hand. Not on a part that's off her or can't
	// be got at. Done up with the torque wrench to Nm (>= 0): short of TorqueShort of its SpecTorque it is
	// in but slack. Nm < 0 (or the screwdriver): done up to its torque.
	ERefusal TurnBolt(const std::string& Id, int I, bool bOut, ETool Tool, double Nm = -1.0);
	// A bolt that is in pulled up to Nm with the torque wrench: no longer slack once it reaches
	// TorqueShort of its torque (a lower pull leaves it as it was). NoBolt if it is out.
	ERefusal Tighten(const std::string& Id, int I, double Nm);
	// Whether Tool can turn any of a part's fixings now (on her, the right tool, got at).
	ERefusal CanTurn(const std::string& Id, ETool Tool) const;
	// Every bolt or screw on her that Tool can turn now, in or out (what the spanner lights up).
	std::vector<BoltMark> Workable(ETool Tool) const;
	// Every bolt or screw of hers Tool would turn but can't yet (still in, on a part that's on her, its
	// right tool, something else to come off first or her bonnet shut): shown grey, with why (WhyBlocked).
	// (The person, 1 Dec 2026: "grille doesnt come off on the kintail": its headlamps' screws come out
	// first, with the screwdriver, and the torque wrench showed nothing at all on it.)
	std::vector<BoltMark> Blocked(ETool Tool) const;
	// Why a part's fixings can't be turned yet, in words, naming what comes off first and its tool: "remove
	// the left and right headlamps first (screwdriver)". "" when they can. (The person, 2 Dec 2026: "the
	// tooltip ... 'remove headlights first' would be more helpful ... helps with the sequencing of
	// removing (and adding) parts".)
	std::string WhyBlocked(const std::string& Id) const;
	// The step to do first for a refusal that names parts (Blocking from CanTakeOff / CanFit / Reach), in
	// words: "remove the left and right headlamps first (screwdriver)" (in the way, its slot or the one
	// it goes instead of on), "fit the grille panel first" (what it hangs on is off), "open the bonnet
	// first", "lower the cab first". "" for any other refusal.
	std::string FirstStep(ERefusal R, const std::vector<std::string>& Blocking) const;
	// Parts named for a line: "the grille panel", "the left and right headlamps", "the a, the b and the c".
	std::string Names(const std::vector<std::string>& Ids) const;
	// Whether the part can come off now: by hand (bCrane false: no more than HandMost) or by a crane's
	// hook (an engine or gearbox).
	ERefusal CanTakeOff(const std::string& Id, bool bCrane = false, std::vector<std::string>* Blocking = nullptr) const;
	// Takes it off: her place empty, its bolts' record gone. None if it came off.
	ERefusal TakeOff(const std::string& Id, bool bCrane = false);
	// A wreck that has come apart (Sim/Wreck, Docs/Wreck.md): the part off her whatever holds it, as if
	// someone had had it off years ago. False if it was off already or she has no such place.
	bool Strip(const std::string& Id);
	// Whether a loose part of FromKind for place Id goes on her now (her place empty, reachable, what it
	// hangs on there, a wheel's corner jacked).
	ERefusal CanFit(const std::string& FromKind, const std::string& Id, std::vector<std::string>* Blocking = nullptr) const;
	// Puts it on, loose: every bolt out, to be turned in.
	ERefusal Fit(const std::string& FromKind, const std::string& Id);
	// The place a loose part of place Id goes into on her: Id itself, except for a `swap` part (a plug):
	// the empty hole of hers for it nearest Near (her vehicle frame, m), or the first; "" if every one
	// of them is full.
	std::string SwapInto(const std::string& Id, const V3* Near = nullptr) const;
	// (Docs/DieselConversion.md) Her built with the engine place EngineId, as if she came so: every other
	// engine place, and every place for the other fuel, off her (their bolts' records gone); every place for
	// its fuel (not an upgrade) on her, done up. A saved game's converted truck, and the tests. False if
	// EngineId is not one of her engines.
	bool SetEngine(const std::string& EngineId);
	// A hinged part swung open or shut (doors, bonnet panels, lid, tailgate).
	bool SetOpen(const std::string& Id, bool bOpen);
	// Whether any part on her has bolts out or slack (rattles; the drive is hers).
	bool AnyLoose() const;
	double MassOff() const { return Reg ? Reg->GoneMass(Gone) : 0; }
};
} // namespace DeadIronWorkshop
