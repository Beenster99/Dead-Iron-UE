// RUNNING GEAR FAULTS (fault-finding board stage D4, Docs/RunningGear.md): her charging and lamps, clutch and
// gearbox, axles and propeller shafts, brakes, steering and suspension, and the two fluids that are new to the
// truck model, gear oil (her gearbox and each axle) and brake fluid. Plain C++17, no Unreal types.
//
// Every fault here is a fault of a PART (TruckState::FaultIn on the part's own place id), so it goes with the
// part when it comes off and a new part from the parts book mends it (Docs/SparkPlugs.md "Faults travel with
// the part"). The places (Tools/vehicles/running_parts.py writes them into each kind's vehicle.json):
//
//   charging            her dynamo or alternator (exists): "brushes" worn, no charge
//   regulator           the control box: "dead" (no charge) or "stuck" (overcharging, batteries boil)
//   fuse0, fuse1        in the fuse box: "blown" (fuse0: head and tail lamps; fuse1: work and extra lamps)
//   bulbL, bulbR        in each headlamp: "dead"
//   earthStrap          engine to frame: "corroded" (dim lamps, a slow crank, a poor charge)
//   clutch              the plate: "worn" (slips under load), "stuck" (rusted to the flywheel: never frees)
//   releaseBearing      "worn": a rumbling squeal while the clutch is out with her running
//   gearbox (exists)    "low" (gear oil missing, 0 full .. 1 dry), "synchro" (crunches, jumps out of gear)
//   gearbox: "linkage"  (V3 M7) the transfer box's range linkage bent: no low range, no front drive
//   shaft<n> (exists)   (V3 M7) "bent": out of true, it whirls (shakes with road speed) and drags
//   joint<n>            the universal joint at the axle end of shaft<n>: "worn" (a clunk as the drive takes up)
//   hub<i>              wheel i's bearing: "worn" (a rumble with road speed, a hot hub, a little drag)
//   axle<k> (exists)    "low": gear oil missing from that axle's case
//   axle1: "lock"       (Gunner, N2b) her rear diff lock stuck in: both rear wheels turn together, switch or no
//   halfShaft<i>        a driven wheel's half shaft: "broken" (that axle drives nothing on an open diff),
//                       "seal" (its oil seal leaks: gear oil out of the axle onto that wheel's shoes)
//   drum<i>             wheel i's brake drum (no fault of its own: the shoes and bearing are behind it)
//   shoes<i>            "worn" (a weak brake, it grinds), "seized" (binding on: drags, pulls, a hot drum),
//                       "oily" (oil from a leaking half shaft seal: that brake hardly bites)
//   brakeHose<i>        the flexible hose to wheel i's cylinder: "perished" (brake fluid weeps out)
//   masterCylinder      "low" (brake fluid missing, 0 full .. 1 dry), "air" (air in the system: a spongy pedal)
//   trackRodEnd0, 1     the steering's ball joints, left and right: "worn" (free play: she wanders, knocks)
//   steeringBox         "worn": a lot of free play at the wheel
//   spring<i> (exists)  "leaf": a broken leaf, that corner sits low
//   damper<i>           "leak": the shock absorber has lost its oil, that corner bounces on
//   shackle<i>          the spring's rear shackle: "worn" (a clunk over bumps)
//
// The truck sim calls the hooks marked "(Truck.cpp)" and "(Engine.cpp)" once each; every other function is
// for the fixing, the leaks, the sounds and the tests. A truck with none of these faults is exactly as before:
// every hook returns the healthy value (1, 0 or the input) and the sounds add nothing.
#pragma once

#include <string>

namespace DeadIronSim
{
struct VehicleSpec;
struct TruckState;

namespace RunningGear
{
// ---- places ----
std::string HubPlace(int Wheel);
std::string DrumPlace(int Wheel);
std::string ShoesPlace(int Wheel);
std::string HosePlace(int Wheel);
std::string DamperPlace(int Wheel);
std::string ShacklePlace(int Wheel);
std::string SpringPlace(int Wheel);       // her own spring<i> at wheel i
std::string HalfShaftPlace(int Wheel);    // only her driven (rear) wheels have one
std::string JointPlace(int Shaft);
std::string AxlePlace(int Wheel);         // axle<k> the wheel hangs on (wheel i: axle i/2)
std::string TrackRodEndPlace(int Side);
// Whether wheel i is a rear, driven wheel (with a half shaft).
bool HasHalfShaft(const VehicleSpec& T, int Wheel);

// ---- the fluids (litres when full) ----
double GearboxLitres(const VehicleSpec& T);
double AxleLitres(const VehicleSpec& T);
double BrakeFluidLitres(const VehicleSpec& T);
// How full, 0..1 (1 full: these are stored as what is MISSING, the part's "low" fault).
double GearboxLevel(const TruckState& t);
double AxleLevel(const TruckState& t, int Axle);
double BrakeFluidLevel(const TruckState& t);
// Top up with gear oil or brake fluid: litres poured in; returns the litres taken (the rest runs over).
double TopUpGearbox(const VehicleSpec& T, TruckState& t, double Litres);
double TopUpAxle(const VehicleSpec& T, TruckState& t, int Axle, double Litres);
double TopUpBrakeFluid(const VehicleSpec& T, TruckState& t, double Litres);
// Bleeding the brakes at a wheel's bleed nipple (the spanner, someone on the pedal, fluid in the reservoir):
// Share 0..1 of a full bleed; air comes out with fluid, which is taken from the reservoir. Returns litres used.
double BleedBrakes(const VehicleSpec& T, TruckState& t, double Share);

// ---- electrics ----
// How well her dynamo charges, 0 (not at all) .. 1 (as it should).
double ChargeShare(const TruckState& t);
bool Overcharging(const TruckState& t);
// The volts she shows while charging, from her ChargeVolts as the dynamo makes it (an overcharge reads high).
double ChargingVolts(const VehicleSpec& T, const TruckState& t, double ChargeVolts);
// (Engine.cpp StepSystems, after the dynamo has charged) Takes back what a faulty dynamo, regulator or earth
// did not give, boils the batteries on an overcharge, and shows the volts as they are.
void AfterCharging(const VehicleSpec& T, TruckState& t, bool bCharging, double dt);
// The extra resistance a corroded earth strap puts in the starter's circuit (added to a worn starter's).
double EarthDrag(const TruckState& t);
// Whether her headlamp on that side (0 left, 1 right) lights with her lamps switched on, and how bright
// her lamps are 0..1 (her volts and earth). Work lamps: fuse1.
bool LampLit(const TruckState& t, int Side);
// Whether that headlamp would light when switched on: its fuse, bulb and lamp (the game's lamps, Vehicle/DITruckLamps).
bool LampWorks(const TruckState& t, int Side);
bool WorkLampsLit(const TruckState& t);
double LampBright(const VehicleSpec& T, const TruckState& t);

// ---- clutch and gearbox ----
// (Engine.cpp StepClutch) The clutch's grip as a share of its capacity (a worn plate slips).
double ClutchGrip(const TruckState& t);
// (Engine.cpp StepClutch) How far in a stuck plate holds the clutch (0: it frees).
double ClutchHeld(const TruckState& t);
// The release bearing turning against the clutch's springs: running with the clutch out (0 none .. 1).
double ReleaseNoise(const TruckState& t);

// ---- the driveline ----
// (Truck.cpp) Whether wheel i is driven: not on a broken half shaft, nor its partner's on an open diff.
bool WheelDriven(const TruckState& t, int Wheel);
// (Truck.cpp) A worn hub bearing's drag on its wheel, N m.
double BearingDrag(const VehicleSpec& T, const TruckState& t, int Wheel);
// (V3 M7, Docs/V3.md) Her transfer box's range linkage bent ("linkage" on her gearbox, which carries the
// transfer box in this model): the range and front drive levers stop short, so low range and the front drive
// never go in. RangeIn and FrontDriveIn are what she actually has as her levers ask (Truck.cpp).
bool LinkageBent(const TruckState& t);
// (Gunner, Docs/NewVehicles.md N2b) Whether her rear diff is locked: the cab's switch, or its lock stuck in
// ("lock" on her rear axle, axle1), whatever the switch says. Truck.cpp couples the wheels by this.
bool DiffLockIn(const TruckState& t);
int RangeIn(const TruckState& t);
bool FrontDriveIn(const TruckState& t);
// (V3 M7) A propeller shaft bent out of true ("bent" on shaft0 / shaft1): it whirls, shaking her harder the
// faster she goes, and drags. ShaftPlace(0) is her front shaft, 1 her rear. ShaftShake is how hard, 0..1, at
// her wheels' speed (rad/s): for the sounds and the feel. ShaftDrag (Truck.cpp): its drag on a wheel it
// drives, N m.
std::string ShaftPlace(int Shaft);
double ShaftBent(const TruckState& t, int Shaft);
double ShaftShake(const TruckState& t, double WheelOmega);
double ShaftDrag(const VehicleSpec& T, const TruckState& t, int Wheel);

// ---- brakes ----
// (Truck.cpp) The foot brake's bite at wheel i as a share of a sound one's (shoes worn or oily, air, fluid).
double BrakeShare(const TruckState& t, int Wheel);
// (Truck.cpp) A seized shoe's drag on its wheel, N m (it does not wear free, unlike a brake rusted on).
double SeizedShoeDrag(const VehicleSpec& T, const TruckState& t, int Wheel);
// How the pedal feels, 0 firm .. 1 to the floor (air makes it spongy, no fluid lets it go down).
double PedalTravel(const TruckState& t);

// ---- (V3 M7b) air-assisted brakes ----
// An air-over-hydraulic kit: an engine-driven compressor (`airCompressor`: "worn", a tired one that pumps little),
// the reservoir (`airTank`) and the air line (`airLine`: "leak", it hisses and the tank won't hold). Her kind has
// it when her truck sim takes the airTank slot (the Surveyor), and it works only on brakes plumbed for air
// (TruckState::AirKit: the Surveyor III) with all three on her; every other truck brakes exactly as before. With it, the
// pedal's push is helped by the air: full help above AssistBar, only the hydraulics' own share with none.
bool HasAirBrakes(const VehicleSpec& T, const TruckState& t);
// The reservoir's pressure (bar; 0 for none) and the gauge's reading (lb/sq in, as the gauge on her dash).
double AirBar(const TruckState& t);
double AirGaugePsi(const VehicleSpec& T, const TruckState& t);
// The governor's cut-out and cut-in (bar), the help's full pressure and the low air warning's.
double AirCutOut();
double AirCutIn();
double AirLowWarn();
// (Truck.cpp through BrakeShare) The share of the foot brake's bite the air leaves her (1 with no kit).
double AirAssist(const VehicleSpec& T, const TruckState& t);
// The air hissing out of her line, 0 .. 1 (for the sounds and the listening rod).
double AirHiss(const VehicleSpec& T, const TruckState& t);
// (V3 M8) The compressor's pumping for its sound, 0 .. 1: full while it fills the tank, a little while the governor has
// it unloaded (it still turns with her engine), none with her engine stopped or it off her.
double AirPump(const VehicleSpec& T, const TruckState& t);
// (V3 M8) The cab's low-air buzzer: her tank under the warning pressure with her master switch on.
bool AirLowBuzzer(const VehicleSpec& T, const TruckState& t, bool bMaster);

// ---- steering and suspension ----
// The free play at her steering wheel, a share of full lock.
double SteerPlay(const TruckState& t);
// (Truck.cpp) Where her road wheels are steered to, through the play: they follow the steering wheel only
// once it has taken up the slack, and wander within it on the move.
double SteerThroughPlay(TruckState& t, double dt);
// (Truck.cpp) Her spring and damper at wheel i as a share of a sound one's.
double SpringShare(const TruckState& t, int Wheel);
double DamperShare(const TruckState& t, int Wheel);

// ---- each step ----
// (Truck.cpp, end of the step) Hub and drum heat, fluids leaking, a worn synchro jumping out, a stuck clutch
// freed by driving against the brakes, the clunks. Speed: along her, m/s; ClutchTorque: N m through it.
void Step(const VehicleSpec& T, TruckState& t, double ClutchTorque, double dt);

// ---- what leaks where (the leaks' drips and puddles: Leak/DILeakSubsystem HostSpill) ----
// Litres a second of gear oil leaving her at wheel i (a half shaft seal, a damper), and of brake fluid.
double GearOilLeakAt(const VehicleSpec& T, const TruckState& t, int Wheel);
double BrakeFluidLeakAt(const VehicleSpec& T, const TruckState& t, int Wheel);

// The hottest her hub and drum at wheel i are, deg C over the air (a feel or a thermometer after a run).
double HubHeat(const TruckState& t, int Wheel);
double DrumHeat(const TruckState& t, int Wheel);
} // namespace RunningGear
} // namespace DeadIronSim
