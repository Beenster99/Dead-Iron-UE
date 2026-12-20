// A kind of vehicle as the truck sim sees her: Dead Iron's VehicleSpec (src/sim/specs.ts, from
// src/config.ts), loaded from Data/Sim/Vehicles/<kind>.json. Only the numbers the ported model
// reads are here; every one keeps Dead Iron's name so it can be looked up in config.ts, where each
// is explained. Units: metres, kilograms, seconds, newtons, N m, rpm.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "VecMath.h"

namespace DeadIronSim
{
struct Json;

struct SpringSpec
{
	double Stiffness = 0, Damping = 0;
	// (15 Dec, 0.17.0: "the larger trucks seem to have too stiff suspension") Her leaf pack's second stage: soft
	// for her own weight, and SecondFrom (m) closed past where she rests empty its shorter leaves come in, Second N/m
	// more, to carry a load without sitting on her bump stops. 0: none.
	double Second = 0, SecondFrom = 0;
	// (16 Dec, 0.18.0: "a little too soft for lateral movement, it creates too much body roll") Her anti-roll bar
	// across this axle: AntiRoll N/m pushing down the wheel whose spring is longer and up the shorter, for each metre
	// they differ (her lean, not her pitch or bounce, which close both alike); AntiRollDamping N s/m on how fast they
	// differ. 0: none.
	double AntiRoll = 0, AntiRollDamping = 0;
};

struct AxleSpec
{
	double Z = 0, HalfTrack = 0;
};

struct VehicleSpec
{
	std::string Id, Name;
	double Mass = 0;
	V3 Com;
	double InertiaPitch = 0, InertiaYaw = 0, InertiaRoll = 0;
	AxleSpec Front, Rear, Rear2;
	bool HasRear2 = false;
	bool Tracked = false; // (on tracks: `Track` below; Dead Iron CONFIG.truck.track, run 4)
	// A tracked vehicle's tracks (Dead Iron CONFIG.truck.track, explained at length there): her road
	// wheels at `Stations` along her each side, `HalfTrack` out; the steering levers' and the steering
	// gear's numbers; the track faults' (thrown, broken, seized); how the plates meet the ground.
	struct
	{
		std::vector<double> Stations;
		double HalfTrack = 0, Width = 0, Inertia = 0, SteerRatio = 1, LeverCurve = 2, SteerTorque = 0, TrainDrag = 0, OffRolling = 1;
		double WalkOn = 1, WalkSteer = 0, WalkSpeed = 0, ThrowScrub = 0, ThrowTime = 0, WheelSeized = 0, OilFrees = 1;
		double Spread = 1, SideMu = 1, Scrub = 0, Tear = 0, Brake = 0, Hand = 0;
		int Press = 1;
	} Track;
	bool Trailer = false;

	struct
	{
		double Radius = 0, Width = 0, Inertia = 0;
	} Wheel;
	struct
	{
		double Sideways = 0, MaxLength = 0, MinLength = 0;
		// (Dead Iron UE, vehicle upgrades) Lift blocks: her springs mounted this much further from her
		// axles, so she stands this much higher on them (MaxLength and MinLength already include it).
		double Lift = 0;
		SpringSpec Front, Rear;
		double BumpStiffness = 0, BumpDamping = 0;
		// (15 Dec, 0.17.0) Her rebound straps: a wheel hangs at full droop at this spring length (Lift included),
		// short of MaxLength, where her soft springs would still push (they're preloaded there). 0: at MaxLength.
		double Hang = 0;
		double HangLength() const { return Hang > 0 && Hang < MaxLength ? Hang : MaxLength; }
	} Suspension;
	struct
	{
		double MaxDeg = 0, Rate = 0;
		// (V5, Dead Iron UE: the Sixty's steering dolly) Her last axle steered against her front, this
		// share of it (0: fixed, as every kind as she comes), so her tail follows her front round a bend.
		double Rear = 0;
	} Steering;
	struct
	{
		std::vector<std::array<double, 2>> TorqueCurve;
		double IdleRpm = 0, MaxRpm = 0, DroopRpm = 0, StallRpm = 0, Inertia = 0, Friction = 0, FrictionPerRpm = 0;
		double StoppedDrag = 0, SeizedDrag = 0;
		// (Dead Iron UE, vehicle upgrades.) An exhaust brake: this much more drag (Nm at the crank, at her
		// governed speed, less with the revs) while she runs with her foot off. 0: none. Read from
		// engine.exhaustBrake, a share of her best torque.
		double ExhaustBrake = 0;
		int Cylinders = 6;
		bool Petrol = false;
		// (Dead Iron UE, vehicle upgrades: her torque curve scaled by this; 1 as she comes. A pump tune or
		// a turbo kit raises it. Her radiator stays sized for her own curve, so she runs hotter.)
		double Power = 1;
		// (DeadIronSpool: Dead Iron's own spool-up, which ran the turbo down at low revs and full throttle; only the
		// trace tests against Dead Iron set it, see StepTurbo.)
		struct { double Gain = 0, SpoolRpm = 0, FullRpm = 1, Rise = 1, Fall = 1; bool DeadIronSpool = false; } Turbo;
		struct { double Torque = 0, FreeRpm = 0, FireRpm = 0, FireTime = 0; } Starter;
		struct { double WarmTime = 1, MissCold = 0, CoolTime = 1; } FirstStart;
		struct { double DragLess = 0, FireRise = 0, Power = 0, MissCold = 0, OilUse = 0; } Worn;
		struct { double Lag = 0.5; } OldSmoke;
		struct { double FireRpm = 0, FireLess = 0, Torque = 0, Use = 0, Evaporate = 0, KnockAbove = 0, Wear = 0; } Ether;
		struct { double Ingest = 0, LockAt = 1, BendRpm = 0, Bend = 0, Expel = 0; } Drown;
		// A petrol engine's ignition and carburettor (Dead Iron engine.ignition, sim/ignition.ts; Dead Iron
		// UE: each cylinder has a spark plug of its own, a part `plug<n>`, Docs/SparkPlugs.md).
		struct
		{
			struct { double LowVolts = 20, NoVolts = 15, Fires = 0.35; } Spark;
			struct { double ColdBelow = 0.5, ColdFire = 2.4, RichSmoke = 0.5, RichMiss = 0.25, ColdEven = 0.3, ColdThin = 1.5; } Choke;
			struct { double Refill = 0.3, GumFill = 0.25, GumMiss = 0.55, GumClears = 1800; } Carb;
			// (Engine plan E5, 14 Dec 2026) Pumping the accelerator to start (Starting.inl, Docs/Starting.md): the neat fuel
			// standing in her cylinders and manifold, `Wet` (SystemsState), against what she needs to catch. A full
			// stroke of the pedal squirts Shot; the pedal held while cranking adds Hold a second; cranking draws Draw
			// a second through the carburettor (ChokeDraw times as much with the choke out) and burns Burn x Wet off
			// (FloodBurn once she is flooded and her plugs are wet: slow), all at the speed of a healthy crank
			// (CrankRef rpm); standing, it evaporates over Evap s. She needs NeedCold cold, NeedWarm warm; under
			// Lean x need she is too thin to catch, over Flood x need she is flooded and will not fire.
			struct
			{
				bool On = true;
				double Shot = 0.8, Hold = 1.2, Draw = 1.0, ChokeDraw = 2.5, Burn = 1.0, FloodBurn = 0.12, CrankRef = 165, Evap = 45;
				double NeedCold = 2.5, NeedWarm = 1.0, Lean = 0.55, Flood = 1.9;
			} Pump;
		} Ignition;
		// (E5) A cold DIESEL cranked with the pedal partly down gets the extra fuel she wants and fires sooner, up to
		// Help less of the turning speed she needs at Upto of the pedal; past RoughAbove it is too much: she catches
		// rough and hunting (Rough), smoking white, but she does not flood.
		struct { double Help = 0.15, Upto = 0.4, RoughAbove = 0.6, Rough = 0.6; } ColdThrottle;
		// A diesel's glow plugs (Dead Iron UE, Docs/SparkPlugs.md): one per cylinder, a part `glow<n>`.
		// While her engine is cold a cylinder whose glow plug is burnt out or missing misses ColdMiss more
		// of the time, and with all of them dead she must turn ColdFire times faster to catch (her
		// starter can't: starting spray gets her going). A glow plug out leaves its cylinder open.
		struct { bool On = false; double ColdFire = 2.2, ColdMiss = 0.5; } Glow;
	} Engine;
	struct
	{
		double RestVolts0 = 0, RestVolts1 = 0, Internal = 0, InternalPower = 1, DropOutVolts = 0, ClickPeriod = 0;
		double CrankDrain = 0, ChargeRate = 0, ChargeRpm = 0, ChargeVolts = 0;
	} Electrics;
	// (V4, Docs/VehicleUpgrades.md) Her lamps' load on her batteries with her master switch on: her own
	// headlamps are 1, lamp upgrades on her lamps switch add Extra, those on her work lamps switch Work;
	// each unit takes Drain of a full charge a second (the dynamo more than keeps up once she runs).
	struct
	{
		double Head = 1, Extra = 0, Work = 0, Drain = 0.00008;
		double Search = 0, Beacons = 0;   // (a searchlight's and amber beacons', each on its own switch)
	} Lamps;
	// (V4) Her horn: louder (Level) and lower (Pitch) than her own electric one, and Air: air horns,
	// blown by the compressor's air while her engine runs (not her batteries).
	struct
	{
		double Level = 1, Pitch = 1;
		bool Air = false;
	} Horn;
	// (V4) An onboard compressor: air for air horns.
	bool HasAir = false;
	struct
	{
		// (Dead Iron UE: her tank's litres; a long-range tank or reserve cans raise it. Sim/Fix reads it.)
		double Capacity = 0;
		double Start = 0, Line = 1, FireAt = 0, SolidAt = 1, SelfPurge = 0, DryDraw = 0, Bsfc = 0, IdleBurn = 0;
		struct { double MissBase = 0, MissLoad = 0, Spell = 1; } Air;
		struct { double Reach = 0, Drowned = 1, MissBase = 0, MissLoad = 0, Drain = 0, DrainFuel = 0, DrainAir = 0; } Water;
	} FuelSystem;
	struct
	{
		double Ambient = 0, Capacity = 1, SpeedUp = 1, ShaftToCoolant = 0, FrictionToCoolant = 0, IdleHeat = 0;
		double DesignAmbient = 0, DesignTemp = 1, DesignRefKw = 1;
		double AirRamFull = 1, AirPower = 1, LabourPower = 0, LabourMost = 1;
		double Worn = 0, WornShare = 0, OilShare = 0, OldOilFriction = 0, Clogged = 0, StoppedUa = 0;
		double Thermostat0 = 0, Thermostat1 = 1, LevelPower = 1, BoilAt = 0, VentAt = 0, BoilOff = 0, Derate0 = 0, Derate1 = 1, DerateTo = 1;
		double SeizeAt = 0, RestartBelow = 0, LeakCold = 0, LeakHot = 0;
		// (Dead Iron UE, vehicle upgrades: her radiator's share of the one sized for her engine; 1 as she
		// comes, more with an auxiliary radiator or an oil cooler.)
		double Radiator = 1;
		// (V4) A cab heater's matrix: this share of her radiator's (as sized for her engine) when its
		// switch is on, open whether her thermostat is or not; 0 for none. Turned on, she runs cooler.
		double Heater = 0;
	} Cooling;
	struct
	{
		double ReliefBar = 0, BarAtIdle = 0, BuildTime = 1, HotThin = 0, LowLevel = 1, StarveBelow = 0, StarveHeat = 0, ScuffRate = 0, ScuffFriction = 0;
		double LeakStanding = 0, LeakRunning = 0;
		// (V4) Her oil over her water at full work (deg C), and how long it takes to follow (s).
		double TempRise = 30, TempLag = 60;
	} Oil;
	// (V4) A wireless set's bearing on a caller: her cab set's wedge times this (1 as she comes).
	double RadioBearing = 1;
	// (V5) A long-range wireless's aerial: a bearing also says roughly how far off the caller is, within this
	// share of it either way (0: no idea, as she comes).
	double RadioRange = 0;
	struct
	{
		double Capacity = 0, TakeUpTime = 1, BiteRpm = 0, BiteBand = 1, ReleaseAboveIdle = 0, ThrottleOn = 0, BrakeOut = 0;
	} Clutch;
	struct
	{
		std::vector<double> Gears; // R, N, then the forward gears
		double LowRange = 1, Axle = 1;
		// (Engine plan E4, 14 Dec 2026, Shift.inl) A change of gear as these trucks really make it: clutch down, out
		// of gear, the lever through the gate, into the next, clutch up. ShiftTime: the whole change, s (0: at
		// once, as Dead Iron's). Synchro: her gearbox has synchromesh (the light trucks); without it (the heavy
		// ones) a gear only goes in once its shafts have slowed, NoSynchroWait of ShiftTime out of gear, and a
		// change rushed or made with the clutch in grinds (with a clutch the player works).
		double ShiftTime = 0;
		bool Synchro = true;
		double NoSynchroWait = 0.45;
	} Gearbox;
	bool DiffLockFront = false;
	struct
	{
		double Front = 0, Rear = 0, Hand = 0, Seized = 0, FreeAfter = 1, Bite0 = 0, Bite1 = 1;
	} Brakes;
	struct
	{
		double Mu = 0, SlipPeak = 0, AnglePeak = 0, LowSpeed = 1, MinSide = 0, BristleStiffness = 0, BristleRelax = 1, Rolling = 0;
		double FlatDrop = 0, FlatGripLoss = 0, FlatDrag = 0, Footprint = 0, Rim = 0;
		// (Dead Iron UE, vehicle upgrades: Docs/VehicleUpgrades.md.) The share of the soft ground's grip
		// loss this tread suffers, its grip on tarmac and concrete as a share of Mu, and how much wider a
		// rear wheel spreads its load (twin rears). 1, 1, 1: her own tyres, as Dead Iron's.
		double SoftLoss = 1, HardGrip = 1, RearSpread = 1;
		// Her tyres' road pressure (psi): what a Pressure of 1 is, as the foot pump's gauge reads it (the period
		// truck's own tyre size: a Land Rover's 30, a 4-tonner's 55, a heavy tractor's 75).
		double RoadPsi = 0;
		double PsiOf(double Pressure) const { return (RoadPsi > 0 ? RoadPsi : 60.0) * Pressure; }
	} Tyre;
	struct
	{
		double PerishedLeak = 0, Drum = 1, DrumGrip = 0;
		// The jack under an axle end (Dead Iron truck.running.jack): how high it may lift, its foot's height, how stiff its prop.
		struct { double Lift = 0, Lower = 0, Most = 0, Under = 0, Stiffness = 0, Damping = 0, Foot = 0; } Jack;
	} Running;
	struct
	{
		std::vector<V3> Points; // design frame
		double RubEnds0 = 0, RubEnds1 = 0, RubHalf = 0, RubSides = 0, RubLength = 0, RubMid = 0, RubY = 0;
		double Stiffness = 0, Damping = 0, Mu = 0, Grip = 0;
		bool HasAxleEnd = false;
		double AxleEndInboard = 0, AxleEndTube = 0;
		// What she is to another truck: upright posts down her middle at these design z, each PostRadius m.
		std::vector<double> Posts;
		double PostRadius = 0;
	} Body;
	// (W2) In water (Dead Iron CONFIG.truck.water): her body's buoyancy wholly under as a share of
	// her weight, the slab of her body that floats (bottom..top, m up her design frame), the water's
	// drag on it, and her bow wave (bow: m per (m/s)^2, at most bowDepth times the water's depth).
	struct
	{
		double Float = 0, Bottom = 0, Top = 0, Drag = 0, Bow = 0, BowDepth = 1;
		// (Dead Iron UE's water model only, Wading.h.) Vent: how far her fuel tank's vent stands above
		// her filler (0 as she comes; raised breathers lift it). Exhaust: her exhaust's outlet (m up her
		// design frame; HasExhaust false for none), lifted by a stack exhaust.
		double Vent = 0, Exhaust = 0;
		bool HasExhaust = false;
	} Water;
	// (W2) Where her engine takes its air (design frame; Dead Iron view/truck/works.ts engine.intake),
	// and her snorkel's head where one is made for her (an add-on part, slot "snorkel").
	V3 Intake;
	bool HasIntake = false; // (a trailer has none)
	bool HasSnorkel = false;
	V3 SnorkelHead;
	double Drag = 0;
	struct
	{
		bool On = false;
		double Floor = 0, Deflate = 0, Inflate = 0, RatedRpm = 1;
	} Ctis;
	// Which catalogue slots she has (sim/catalogue.ts): a null slot is one she has not got.
	std::vector<std::string> Slots;
	bool HasSlot(const std::string& S) const;

	// Worked out once from her engine (sim/systems.ts coolingOf, change set 260).
	struct
	{
		double RatedRpm = 0, RatedPower = 0, Scale = 0, Ua = 0, StoppedUa = 0, Capacity = 1, IdleHeat = 0;
	} Cool;

	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, VehicleSpec& Out, std::string* Error = nullptr);
};

// What the truck sim reads that is no one vehicle's (Data/Sim/Vehicles/_world.json).
struct SimWorld
{
	struct
	{
		double MuLoss = 0, SlipPeakSoft = 0, AnglePeakSoft = 0, StaticSink = 0, MaxSink = 1, DigRate = 0, DigFrom = 0, RecoverLength = 1;
		double DragSoft = 0, DragSink = 0, DragSpeed = 0, ChurnSoft = 0, ChurnSink = 0;
		// (15 Dec) The ground's give: from GiveFrom softness (none) to GiveFull (all) the mud's drag and churn come in;
		// firmer, a rut is pressed into packed ground and rolls like it. GiveFull 0: always all (Dead Iron's).
		double GiveFrom = 0, GiveFull = 0;
		// Deep mud (Sim/Ground/MudContact.h; only where the dig map keeps deep mud): how much deeper than
		// MaxSink a wheel can sink in bog (softness from DeepFrom up), but no further than DeepHub of its
		// radius; and how much of the loose mud heaped in front of a wheel counts as ground to plough.
		double DeepSink = 0, DeepFrom = 0.6, DeepHub = 0.85, BowPlough = 0;
		// (19 Dec 2026, the person: "the bogs do seem a little too treacherous - even a 6 wheel drive vehicle should be
		// able to make some progress") Deep bog only: a tyre sunk in it bites the mud round it (more of it to shear: the
		// grip DeepBite more at its hub, in full bog), and the mud it sinks through past MaxSink is wet and flows round
		// it, dragging DeepDrag as hard as the mud above. 0 and 1: as before.
		double DeepBite = 0, DeepDrag = 1;
		struct
		{
			double Press = 0, Tear = 0, Rate = 0;
			double SoilRate0 = 0, SoilRate1 = 0, SpinFrom = 0, SpinMost = 0, Wet = 1, Mud0 = 0, Mud1 = 1, Deep0 = 0, Deep1 = 0, Wall = 0, WallMost = 0;
		} Turf;
	} Mud;
	struct
	{
		double Ahead = 0, Tread = 0, ChurnFrom = 0, ChurnFull = 1, Compact = 0, CompactDepth = 1, Hold = 0, HoldMax = 0, From = 0, Slump = 0;
		// Worked ground (not Dead Iron's; Docs/Ground.md): how much a wheel churns the ground for each metre
		// it rolls at full bearing and each second it spins at 1 m/s; how much fully worked ground softens
		// (toward bog); and the softness from which ground takes the full effect (wetter works up faster).
		double WorkPerM = 0, WorkSpin = 0, WorkSoften = 0, WorkWet = 1;
	} Dig;
	double BearingRefMass = 0, BearingRefWheelWidth = 1, BearingRefWheelRadius = 1;
	double StarterWorn = 0;
	double OilSludge = 0, OilClog = 0;
	double OwnWear = 0;
	int TickRate = 60, Substeps = 4;

	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, SimWorld& Out, std::string* Error = nullptr);
};
} // namespace DeadIronSim
