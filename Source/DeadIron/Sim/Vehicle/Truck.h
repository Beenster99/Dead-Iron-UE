// The truck as a vehicle: Dead Iron's src/sim/vehicle.ts stepTruck, engine.ts, systems.ts and
// turbo.ts, ported to plain C++ (no Unreal types). One rigid chassis on ray-cast wheels, with the
// engine and driveline turning them and the ground (hard, soft or bog) pushing back. No physics
// engine: everything she does is worked out here, in small fixed steps (Dead Iron: a 60 Hz tick of
// 4 small steps; the host steps every truck in one such loop).
//
// Each small step (StepTruck):
//   1. Suspension: a ray down from each spring's top in her own frame, a spring and damper.
//   2. Driveline: engine, clutch, gearbox and range, transfer box, diffs and lock, brakes and the
//      tyres' grip solved together (Driveline.h).
//   3. Tyres sideways and the mud's drag; her body, axle ends and tyre faces on the ground; posts.
//   4. Gravity, air drag and outside pulls move the chassis (Euler's equations for her turning).
//      (With an ExternalBody, Docs/TruckPhysics.md: the sums are handed to a physics engine, Chaos in the
//      game, which moves her and meets the world by her real shape; she is not moved here.)
//   5. Wheels in soft ground settle, spinning ones dig in, rolling ones climb out (and press the dig map).
//
// What is ported (stage 1 of the plan): wheeled kinds of four or six wheels, the diesel engine with
// its starter, batteries, fuel, oil, cooling and turbocharger, the automatic clutch, the gearbox,
// range, four-wheel drive, the six-wheeler's bogie, the diff locks, brakes and handbrake, tyres
// (pressure, flats), mud, grass, the dig map's ruts, her body touching the ground, posts and trees,
// planks under her wheels (IBoards), pulls from outside (winch cables, ropes) as forces, with her
// winch's drag on her engine (Sim/Recovery steps the winch itself), and water (IWater: wading,
// buoyancy, the current, a drowned engine; Wading.h), and tracks (Dead Iron run 4: road wheels on rays,
// two tracks and a steering gear in the driveline, two steering levers, thrown, broken and seized
// tracks). Not yet: the soft shell (softBody.ts:
// her body points are the rigid ones), trailers' drawbars, transporter decks, drive-up ramps,
// bridges, a petrol engine's ignition.
//
// Parts and faults are data (Dead Iron's catalogue): `Gone` lists the slots and places with
// nothing in them; `Fit` holds the parts in her slots that differ from her own (their wear and
// faults). Take a part off or put one on by changing these: the step reads them each time.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Driveline.h"
#include "Ground.h"
#include "Water/Water.h"
#include "Wading.h"
#include "VecMath.h"
#include "VehicleSpec.h"

namespace DeadIronSim
{
// What the engine and the truck tell the world in a step (sounds, the hints): OR-ed into TruckState::Events.
enum ETruckEvent : uint32_t
{
	EvStart = 1u << 0,
	EvStall = 1u << 1,
	EvStop = 1u << 2,
	EvClick = 1u << 3,
	EvClunk = 1u << 4,
	EvKnock = 1u << 5,
	EvOverheat = 1u << 6,
	EvWinchSlip = 1u << 7,
	// (D4 running gear, RunningGear.h) A worn universal joint's clunk as the drive takes up; a worn synchro
	// letting her jump out of gear.
	EvDriveClunk = 1u << 8,
	EvJumpOut = 1u << 9,
	// (Engine plan E4/E6, Shift.inl) A gear going in (the lever's clunk), and a gear grinding: rushed on a gearbox
	// without synchromesh, or pushed at with the clutch in.
	EvGearIn = 1u << 10,
	EvCrunch = 1u << 11,
	// (E5, Starting.inl) A flooded petrol engine catching at last: rough, with a puff of black smoke.
	EvRichCatch = 1u << 12,
	// (V3 M8, RunningGear StepAir) The Surveyor III's air governor cutting out (the dryer's purge), and its brake
	// valve exhausting as the pedal comes up after a firm push.
	EvAirBlow = 1u << 13,
	EvAirRelease = 1u << 14,
};

// (E4, Shift.inl) A gear change in progress. The lever (TruckState::Gear) is where the player put it; InMesh is
// the gear the gearbox is really in (0 while the lever goes through neutral). At: how far through an automatic
// change, s (<0: none). Gap: how long the gearbox has been out of gear. Grind: until the next grind may sound.
struct ShiftState
{
	int InMesh = 0;
	int From = 0;
	double At = -1, Gap = 0, Grind = 0;
	// The lift of her throttle the automatic change makes (0 none .. 1 foot right off), and whether it is the
	// automatic change (not the player's clutch) holding her clutch out.
	double Lift = 0;
	bool Holding = false;
	// An automatic change from one gear to the next has just put the new gear in: the clutch comes back up at the
	// change's own quick pace (the gearbox is already turning with the road), not a pull-away's slow take-up.
	// Over once the clutch locks up, the foot comes off or another change starts.
	bool Rejoin = false;
	double RejoinTime = 0;
	// (18 Dec 2026) A change DOWN made by the automatic clutch: out of gear, her foot blips the throttle to bring
	// the revs up to what the lower gear will turn her at (as a driver double-declutching does), 0..1. Heard as the
	// rise a change down makes, and the new gear goes in with the engine already near the road's speed.
	double Blip = 0;
};

// A jack under her frame rather than under an axle end (Dead Iron UE: the workshop's other jacking
// points, Sim/Vehicle/JackPlaces.h): the point in her design frame about her centre of mass, how far it
// is pumped (m, 0 .. Spec.Running.Jack.Most; below 0 for none there), and the head's height over the
// ground when it was set (m; below 0: taken from where she stands, so it starts just touching).
// Or an axle stand there (Dead Iron UE, the person 2026-11-30: "put the axle stands underneath a jacked
// up or hoisted vehicle so that I can set it down on the axle stands"): a fixed head at Head (m, her
// world y), that holds her up when she comes down on it and never lifts her (Lift and Base unused).
struct FrameJack
{
	V3 P;
	double Lift = -1;
	double Base = -1;
	double Head = NoHead;
	static constexpr double NoHead = -1e9;
	bool IsStand() const { return Head > NoHead * 0.5; }
};

struct WheelState
{
	double Pressure = 1; // tyre pressure, share of road pressure
	double Seized = 0;   // a brake rusted on, 0..1
	double Omega = 0;    // spin, rad/s
	double Length = 0;   // spring length, m
	bool Contact = true;
	double Load = 0;     // N
	double Slip = 0;     // tread speed less ground speed, m/s
	double Sink = 0;     // how far down in the ground, m
	double Dug = 0;      // the dig map's depth just ahead, m
	double Soft = 0;     // the ground's softness under it
	double Steer = 0;    // rad, + to her right
	double Bx = 0, By = 0; // the tyre's brush (bristle stretch), along and across, m
	// A jack under this wheel's axle end (Dead Iron TruckState.jacks): how far it is pumped up, m
	// (0 .. Spec.Running.Jack.Most), or below 0 for none there. A wheel may come off once it carries
	// next to nothing (its Load; Dead Iron wheelFree).
	double Jack = -1;
	// (W2) The water at her tyre this step: how deep over its foot (m, 0 dry), and the surface's height
	// (m; meaningful while WaterDepth > 0). Her brake's drum wetted, 0..1 (Dead Iron UE's model only).
	double WaterDepth = 0, WaterSurface = 0;
	double BrakeWet = 0;
	// Last step it stood on a made thing (a deck, a ramp, another truck: WheelHit), not the ground. A tyre
	// rolling on the ground takes a made thing well above it only as a kerb it can climb (Truck.cpp).
	bool OnMade = false;
};

struct EngineState
{
	double Rpm = 0;
	bool Running = false, Cranking = false, Engaged = false;
	double Catching = 0, Fuel = 0, Clutch = 1;
	bool Locked = true;
	double Torque = 0;
	bool Injecting = false;
	double Warm = 1, Phase = 0;
	int64_t Firing = 0;
	bool Hit = true;
	double Rough = 0;
	bool Seized = false; // nipped up hot (cools free)
	double SolenoidWait = 0, Turbo = 0;
	double Settled = 0;
	bool HasSettled = false; // (Dead Iron: undefined until she first runs)
};

struct SystemsState
{
	double Charge = 1, Health = 1;
	bool Boost = false; // a booster pack across her batteries
	double Volts = 0, Tank = 0, Primed = 1;
	bool BleedOpen = false;
	double StopLever = 0;
	bool StopSeized = false;
	double OilLevel = 0.9, OilPressure = 0, Coolant = 1, Temp = 0;
	// (V4, Dead Iron UE) Her oil's temperature, deg C: her water's, more under load, slower to follow. Read
	// only by an oil temperature gauge; nothing else in her sim turns on it.
	double OilTemp = 0;
	// (Read only by logs and tests: her cooling's last step. Heat into her water and out through her radiator, W;
	// her radiator's conductance now, W/K; her power at the flywheel, W; the thermostat's opening, 0..1.)
	double HeatIn = 0, HeatOut = 0, CoolUa = 0, ShaftW = 0, ThermoOpen = 0;
	double OilAge = 0, FilterAge = 0;
	// (Dead Iron UE: oil and coolant draining, Docs/Fix.md "Oil changes and coolant flushes") How worn her
	// coolant is, 0 fresh .. 1 rusty and spent, as OilAge is her oil's. The truck sim doesn't read it; the
	// fixing ages it as she runs (Sim/Fix/Drain) and her radiator clogs with it.
	double CoolantAge = 0;
	// (Docs/OilLeaks.md) Oil in her water from a leaking head gasket, 0 clean .. 1 thick brown sludge under
	// her radiator cap. Sim/Vehicle/OilLeaks.h raises it; draining her water right out clears it.
	double OilInCoolant = 0;
	bool FilterOff = false;
	double Ether = 0;
	bool Cracked = false; // injectors cracked open (to blow water out)
	bool DrainOpen = false; // the fuel filter bowl's drain tap
	// (Engine plan E5, Starting.inl) A petrol engine: the neat fuel standing in her cylinders and manifold (1: what a
	// warm engine wants to catch), and where her accelerator pedal was last step (each stroke down squirts).
	double Wet = 0, LastPedal = 0;
};

// (D4) What her running gear's faults carry from step to step (RunningGear.h): each hub's and drum's heat over the
// air (deg C), where her road wheels are steered through the steering's free play, and the timers of a worn
// synchro, a stuck clutch being freed and a worn joint's clunk. All 0 on a sound truck that has stood.
struct RunGearState
{
	double HubHeat[6] = {0, 0, 0, 0, 0, 0};
	double DrumHeat[6] = {0, 0, 0, 0, 0, 0};
	double SteerHeld = 0, Wander = 0;
	double JumpTimer = 0, FreeingWork = 0, LastTorque = 0;
	int LastGear = 0;
	// (V3 M7b, RunningGear.h "air-assisted brakes") The air in her brake reservoir (bar over the air), whether her
	// governor has the compressor unloaded, and the brake pedal last step (each push spends air).
	double Air = 0;
	bool AirUnloaded = false;
	double LastBrake = 0;
	double BrakePeak = 0;   // (V3 M8) how far the pedal went down since it was last up, for its release puff
};

// A part in one of her slots that is not simply her own as she came (Dead Iron FittedPart).
struct FittedPart
{
	struct Fault
	{
		std::string Name;
		double Amount = 0;
	};
	std::string Slot;
	double Wear = 0;
	std::vector<Fault> Faults;
};

// A pull on her from outside the step (another truck's winch cable, a rope, a hand winch): world N at a world point.
struct OutsideForce
{
	V3 F, At;
};

struct TruckState
{
	const VehicleSpec* Spec = nullptr;
	std::string Id;
	// (V3, Docs/V3.md) Her variant ("v3"), or empty: her kind's own truck. The drive never reads it, so a
	// variant with its layers off drives bit for bit as her kind does.
	std::string Variant;
	// (V3 M7b) Her brakes are plumbed for air (the Surveyor III, its mech layer on: ADITruck sets it with her
	// variant): with the air kit on her (RunningGear::HasAirBrakes) the air helps her brakes. Off on every other truck.
	bool AirKit = false;

	V3 Pos, Vel, AngVel;
	Quat Rot;

	// The controls (Dead Iron TruckState): steer -1..1 (+ right), pedals 0..1, gear (-1 R, 0 N, 1..),
	// range (1 high, 0 low), and her switches.
	double Steer = 0, SteerActual = 0, Throttle = 0, Brake = 0, HandThrottle = 0;
	bool Handbrake = true;
	double HandPull = -1; // a car's handbrake part way up, 0..1 (-1: a truck's lever, all or nothing)
	int Gear = 0, Range = 1;
	// (Engine plan E6, Shift.inl, Docs/Clutch.md) Her clutch pedal: below 0 the game works it (automatic clutch, as
	// Dead Iron's); 0..1 the player's own foot (0 up, the drive in; 1 right down). ClutchManual: the player changes
	// gear with their own clutch (a clutch button or a full pedal), so a change with the clutch in grinds and a
	// gearbox without synchromesh must be given time; with the button let go the game takes the drive up gently.
	double ClutchPedal = -1;
	bool ClutchManual = false;
	ShiftState Shift;
	bool FourWD = false, DiffLock = false, Master = false, Starter = false, Stop = false;
	int CtisLever = 0; // central tyre inflation: -1 out, 0 hold, +1 in
	bool Lights = false, WorkLights = false; // her lamps and work lamps switches (V4: their load on her batteries)
	bool Searchlight = false, Beacons = false; // a searchlight's and amber beacons' own switches (their load on her batteries)
	bool Heater = false; // (V4) her cab heater's switch: with a heater fitted, her water's heat goes into her cab
	// (Snow, Docs/Weather.md) The air round her, C, set by the game from the weather. Under 5 C a cold engine
	// turns slower on its thick oil and needs to turn faster to fire: a weak battery may not do it. At 10
	// (Dead Iron's: no weather) nothing changes.
	double Air = 10;
	bool Blade = false, Spade = false;       // (V5) her dozer blade and recovery spade switches: down (Sim/VehicleUpgrades/GroundKit)

	// (A tracked vehicle, Dead Iron run 4.) Her two steering levers, left and right, 0..1 back: Steer is
	// right less left (set both through SteerTracked / PullLever). Her sprockets' speeds (rad/s), kept
	// apart from her road wheels' only while a track is off her. Her track tensioners backed off, and
	// how long each slack track has been scrubbing sideways (s).
	double Levers[2] = {0, 0};
	bool HasSprockets = false;
	double Sprockets[2] = {0, 0};
	bool Slack[2] = {false, false};
	double SlackScrub[2] = {0, 0};

	EngineState Engine;
	SystemsState Systems;
	RunGearState Run;
	std::vector<WheelState> Wheels;
	std::vector<FrameJack> FrameJacks;   // (the jacks under her frame; her axle ends' are WheelState::Jack)
	double Speed = 0; // along her forward, m/s
	// (W2) Water: how far her engine's air intake (or snorkel's head) is under the water or her bow
	// wave (m; > 0 she is drinking it), her water line this step (the highest the water stands up her
	// body, m up her design frame, i.e. above her own ground line; 0 dry), the bow wave she pushes
	// (m above the surface), and how full her cab is of water (0..1, Dead Iron UE's model only).
	double Wading = 0;
	double WaterLine = 0, Bow = 0, Flooded = 0;
	bool InWater = false;

	// Parts (see the header): the slots and places with nothing in them, and the parts that differ from her own.
	std::vector<std::string> Gone;
	// The places on her with a fixing undone (Dead Iron `unbolted`): the Workshop writes it with Gone.
	// The truck sim reads it for her spark plugs: one screwed out does not fire (Docs/SparkPlugs.md).
	std::vector<std::string> Loosened;
	std::vector<FittedPart> Fit;
	double OwnWear = 0;  // how worn her own parts are (Dead Iron ownWear: her age)
	double MassOff = 0;  // her mass less the parts gone (Dead Iron goneMass), kg
	double Cargo = 0;    // the parts on her load floor, kg, and where (design frame)
	V3 CargoAt{0, 1, 0};
	std::vector<OutsideForce> Pulls;
	// (Docs/TruckPhysics.md) A load on her engine from her power take-off, N m at the crank: a physical
	// winch drum's (the ropes' own drum model), as her Sim/Recovery winch's drag is. 0: none.
	double PtoLoad = 0;

	// Where each of her body's touching points grips the ground (Dead Iron t.scrape).
	struct Spot
	{
		bool Set = false;
		double X = 0, Z = 0;
	};
	std::vector<Spot> Scrape;

	uint32_t Events = 0; // ETruckEvent, OR-ed in by each step; the caller clears it

	bool IsGone(const char* Slot) const;
	bool IsLoosened(const char* Place) const;
	const FittedPart* FitIn(const char* Slot) const;
	// A fault of the part in a slot (0: none, or no part there): Dead Iron faultIn.
	double FaultIn(const char* Slot, const char* Fault) const;
	void SetFault(const char* Slot, const char* Fault, double Amount);
	double PartWear(const char* Slot) const;
	// A part taken off her: what was in that slot (its wear and faults) goes with it, and the slot is hers
	// again as she came (Dead Iron UE: a fouled plug, a seized starter travel with the part, so a new one
	// put in her place mends it). PutPart puts one back in: its own record replaces the slot's.
	FittedPart TakePart(const char* Slot);
	void PutPart(const FittedPart& P);
};

// A tracked vehicle's steering (Dead Iron's `steer`, `leverL` and `leverR` intents, simulation.ts). She has
// no wheel: a steer of -1..1 (the keys, a stick, a pad) pulls back the lever on the side to turn to by as
// much; a lever worked by hand (Side 0 left, 1 right, 0..1 back) sets Steer to right less left. On a
// truck on wheels SteerTracked is only her steering and PullLever does nothing.
void SteerTracked(TruckState& S, double Steer);
void PullLever(TruckState& S, int Side, double Pull);
// The game's controls onto her (Dead Iron UE, Vehicle/DITruck): a lever held back by hand wins; with both
// forward, her steer (the keys, a stick, a pad, a test's driver) moves them. On wheels only Steer counts.
void SteerFromControls(TruckState& S, double Steer, double LeverL, double LeverR);

// Her winch, stepped inside her own step at the place Dead Iron's stepTruck steps it (Sim/Recovery's
// world implements it: the cable, the hook, what it is on). Within the step, before her engine: how
// much its drum takes off her crank (Dead Iron winchEngineDrag, from its last tension). After her
// tyres, her body on the ground and the air: the cable's pulls on her (world N at world points),
// given where she is and how fast at the start of this step (her chassis has not moved yet), her
// engine as it is after this step's turn of it. It may set her Events (EvWinchSlip).
class IWinch
{
public:
	virtual ~IWinch() = default;
	virtual double EngineDrag(const TruckState& S) const = 0;
	virtual void Pull(TruckState& S, double Dt, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel, std::vector<OutsideForce>& Out) = 0;
};

// Worked out once per kind from her description (Dead Iron kitOf), in her own frame about the centre of mass.
struct TruckKit
{
	struct Mount
	{
		V3 P;
		bool Front = false;
		double Stiffness = 0, Damping = 0;
		// Her leaf pack's second stage (SpringSpec::Second): in below this spring length, Second N/m more. 0: none.
		double SecondAt = 0, Second = 0;
		// Her anti-roll bar across this axle (SpringSpec::AntiRoll), to the mount beside it (index ^ 1). 0: none.
		double AntiRoll = 0, AntiRollDamping = 0;
	};
	double R = 0, Wheelbase = 0;
	V3 Com;
	double Quarter = 0, Bearing = 0;
	std::vector<Mount> Mounts;
	std::vector<V3> BodyPoints, BumperPoints;
	// (W2) Her body's points for the water (Dead Iron hullOf), each with its share of her buoyancy
	// wholly under (N) and the slab of height it stands for; her intake and snorkel's head.
	std::vector<V3> Hull;
	double HullLift = 0, HullSlab = 0;
	V3 Intake, Snorkel;
	bool HasSnorkel = false;
	// Dead Iron UE's model: the same points over her own slab, each its share of her body's box (m^3)
	// and of her frontal, side and underside areas (m^2); her starter's and her filler's places.
	std::vector<V3> HullOwn;
	double HullOwnSlab = 0, PointVolume = 0, PointFront = 0, PointSide = 0, PointUp = 0, OwnBottom = 0;
	V3 Electrics, Filler;
	bool HasFiller = false;
};

// A wheel finding made things under it (Docs/TruckPhysics.md): a physics engine's shape cast of the
// wheel down its spring's line against what is not the ground (another truck, a deck, a ramp, cargo).
// The ground itself is still read from ITerrain and the dig map, as Dead Iron does; where a made
// thing stands higher than that ground, the wheel stands on it (hard, never dug). Set on ExternalBody.
struct WheelHit
{
	double Dist = 0;     // how far the wheel's centre travels from the spring's top before it touches, m
	V3 Point;            // where the tyre touches (world, Dead Iron's frame)
	V3 Normal;           // the face it touches, unit, world
	bool Ground = true;  // the ground itself (soft, diggable); false: a made thing (a deck, a ramp, a truck), hard and kept
};
class IWheelProbe
{
public:
	virtual ~IWheelProbe() = default;
	// Wheel `Wheel` of radius `Radius` (and `Width` across), its centre moving from `From` along unit `Dir`
	// for at most `MaxLen` m. False: nothing there.
	virtual bool Probe(int Wheel, const V3& From, const V3& Dir, double MaxLen, double Radius, double Width, WheelHit& Out) const = 0;
};

// A truck whose body is moved by a physics engine (Unreal's Chaos, Docs/TruckPhysics.md), not by
// the step. The caller puts her pose and velocities into TruckState before each step; the step works
// out everything the wheels, tyres, driveline, jacks, water, air and pulls do to her and leaves the
// sum here for the engine to apply over the step, without moving her. Gravity is the engine's, and so
// are her body's touches (ground, posts, trees, other trucks): her body points and posts are not used.
struct ExternalBody
{
	const IWheelProbe* Probe = nullptr;
	V3 Force;   // N, world, through her centre of mass (TruckState::Pos)
	V3 Torque;  // N m, world, about her centre of mass
};

class TruckSim
{
public:
	// The kind's tuning and the world's numbers must outlive the sim.
	TruckSim(const VehicleSpec& Spec, const SimWorld& World);

	const VehicleSpec& Spec() const { return T; }
	const SimWorld& World() const { return W; }
	const TruckKit& Kit() const { return K; }

	// A healthy truck standing at (x, z) on the ground, facing yaw (rad about +y; 0 faces -z), as Dead Iron's newTruck(..., 'healthy').
	TruckState NewTruck(const std::string& Id, double X, double Z, double Yaw, const ITerrain& Ground) const;
	// Dead Iron UE's own (Dead Iron has none): stands her back on her wheels where she lies, facing the way
	// she points, on the slope of the ground under her wheels (up to 30 degrees), still and a hand's breadth above it at every wheel and body point; everything else (engine, parts, faults) as it
	// was. A player's way out of a truck rolled onto her side or her roof.
	void Right(TruckState& S, const ITerrain& Ground) const;
	// How far she leans from upright, rad: 0 on her wheels, pi/2 on her side, pi on her roof.
	static double Lean(const TruckState& S);

	// One small step of `Dt` s (a quarter of the 60 Hz tick). `Others`: other trucks' bodies as circles. `Dig` may be null.
	// `Boards`: planks lying on the ground, which her wheels stand on (may be null). `Winch`: her winch (may be null).
	// `Water`: where the water is (may be null: none anywhere).
	// `Ext`: her body is a physics engine's (see ExternalBody); null moves her here, as Dead Iron does.
	void Step(TruckState& S, double Dt, const ITerrain& Ground, IDig* Dig = nullptr, const std::vector<Obstacle>* Others = nullptr, IBoards* Boards = nullptr, IWinch* Winch = nullptr,
			  const IWater* Water = nullptr, ExternalBody* Ext = nullptr) const;
	// The mass the engine's body must have for the step's forces to be right: her own less what is off her, kg.
	double BodyMass(const TruckState& S) const { return T.Mass - S.MassOff; }

	// Dead Iron UE's water model (Wading.h) for this kind: null (the default) is Dead Iron's own, as
	// the wading traces check. The tuning must outlive the sim. Works out her own hull's numbers.
	void SetWater(const WaterTuning* Tuning);
	const WaterTuning* Water() const { return WT; }

	// Helpers the game and the tests share.
	// A point of her design frame (x right, y up from the ground, -z forward, origin between the axles) in the world now (Dead Iron designToWorld).
	V3 DesignToWorld(const TruckState& S, const V3& P) const;
	// What she is to another truck: her posts as circles on the ground (Dead Iron truckAsPosts), appended to Out.
	void AsPosts(const TruckState& S, std::vector<Obstacle>& Out) const;
	double OverallRatio(int Gear, int Range) const;
	double FullTorque(double Rpm) const;
	double RestLength(bool Front) const;
	// Wheel i's spring at rest (a tracked vehicle's road wheels each have their own: trackMounts).
	double RestLengthOf(size_t i) const;

private:
	// The water's part of a step (Wading.cpp): forces on her chassis into Force and Torque (about Pos).
	void InWater(TruckState& S, double Dt, const IWater& Water, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel, V3& Force, V3& Torque) const;
	// Wheel outputs, wet brakes, damp electrics and fuel when there is no water near (they dry).
	void DryOut(TruckState& S, double Dt) const;
	// A tracked vehicle's tracks thrown by scrubbing while slack, and walked back on (Dead Iron stepTracks).
	void StepTracks(TruckState& S, double SprocketL, double SprocketR, double Dt) const;

	const VehicleSpec& T;
	const SimWorld& W;
	TruckKit K;
	const WaterTuning* WT = nullptr;
	const WaterTuning::Kind* WK = nullptr;
};

double RadPerSec(double Rpm);
double ToRpm(double Omega);
} // namespace DeadIronSim
