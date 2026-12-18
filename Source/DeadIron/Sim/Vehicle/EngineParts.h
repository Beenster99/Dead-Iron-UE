// THE ENGINE'S SMALLER PARTS AND WHAT THEIR FAULTS DO (Dead Iron UE, fault-finding stage D3: air, oil
// pressure, fuel, petrol ignition, engine health and cooling; Docs/EngineFaults.md). Plain C++17.
//
// Every fault here is a fault on a part (TruckState::FaultIn(slot, name)), so it travels with the part
// when it comes off and a new part in its place mends it (Docs/SparkPlugs.md "Faults travel with the
// part"). Nothing says "she has a clogged air filter": the filter's fault thins the air her cylinders
// get, and the black smoke, the lost power and what the board's tests read all follow from that.
//
// Engine.cpp reads these at a handful of places (one line each, marked "D3"); the definitions live in
// EngineParts.inl, included at the end of Engine.cpp, so every build that has the engine has these.
//
// Her new places (vehicle.json, Tools/vehicles/engine_parts.py) and the faults they carry:
//   airFilter            clogged          she chokes: less air, black smoke and no power under load
//   intakeHose           split            unfiltered air hisses in past the filter; dust wears her rings
//   oilFilter (D3L's)    blocked          the bypass opens: low oil pressure, dirty oil wears her bearings
//   oilPump              worn             low oil pressure everywhere, worst hot at tick-over
//   reliefValve          stuck            stuck open: pressure fine at tick-over, never rises with revs
//   engine               bearings         worn big ends: low pressure hot, a deep knock under load
//   fuelPump             weak             her lift pump can't keep up at full load: she splutters
//   tankGauze            blocked          the gauze in her tank's outlet: starves her at load, slow to prime
//   fuelLine             perished         air creeps in: she runs, then dies; bled, she goes again
//   injector<n> (diesel) dribble          that cylinder misses and smokes black; cut out, revs don't drop
//   carburettor (petrol) jet / float      blocked main jet (no power at load) / stuck float (floods)
//   coil (petrol)        weak             the spark fades as she warms: she cuts out hot
//   condenser (petrol)   failed           a weak spark, and her points burn
//   rotor (petrol)       cracked          no spark reaches any plug lead (the coil's lead still sparks)
//   lead<n> (petrol)     bad              that cylinder gets no spark
//   distributor (petrol) timing           her timing out (retarded): hard to start, gutless, runs hot
//   cylinderHead (D3L's) valve<n>         a burnt exhaust valve: that cylinder low on compression, misses
//   cylinderHead         sticking         a sticking valve: a tap from the top, misses cold
//   cylinderHead         gasket<k>        blown between cylinders k and k + 1: both low, bubbles in her water
//   thermostat           shut / open      stuck shut (boils, bottom hose cold) / stuck open (never warms)
//   waterPump            failed           her water barely moves: she runs hot, and it whines
//   fanBelt              slack / snapped  slips and squeals (poor charge, hot under load) / drives nothing
//   hoseTop, hoseBottom  perished         weeps water once she is hot and under pressure
// (The Morvern Gunner's, Docs/NewVehicles.md N2b; dealt only by name, like the V3 pilot's:)
//   fuelPump             dead             her electric pump has stopped: no fuel reaches her, she never fires
//   carburettor (petrol) diaphragm        the piston's diaphragm split: the piston stays down, gutless revved
//   engine               followers        worn cam followers: every valve lifts short, a clatter, gutless revved
//   cylinderHead         manifold         her exhaust manifold blows at the head: a chuff and soot at the joint
#pragma once

#include <string>

#include "Truck.h"

namespace DeadIronSim
{
// ---- air ----
// The share of her air she still gets through her air filter (1 a clean one, or none fitted).
double AirShare(const VehicleSpec& T, const TruckState& t);
// Whether air reaches her cylinders without going through a filter (the filter out, the hose split or off).
double Unfiltered(const VehicleSpec& T, const TruckState& t);

// ---- oil ----
// Her oil pressure (bar) as her pump would make it, `bar` as the healthy sum gives it, at these revs.
double OilPressureFaults(const VehicleSpec& T, const TruckState& t, double bar, double rpm);
// Worn big ends (the engine's fault "bearings") 0..1.
double BearingWear(const TruckState& t);

// ---- fuel ----
// The most fuel her supply keeps up with, as a share of full fuel at her top revs (1: all she wants).
double FuelSupply(const VehicleSpec& T, const TruckState& t);
// The part of it that reaches her final filter (the lift pump through the gauze and the line): what a pipe cracked at
// the filter shows. (V3: a blocked final filter cuts what goes on past it, not this.)
double FuelToFilter(const VehicleSpec& T, const TruckState& t);
// (Gunner) Her fuel pump dead: nothing reaches her, primed or not (FuelToFilter 0).
bool FuelPumpDead(const TruckState& t);
// (V3) A diesel's injection pump that has failed: fuel reaches it, none leaves it, so she never fires.
bool InjectionFailed(const VehicleSpec& T, const TruckState& t);
// What she asks of it now (her rack times her revs over her top revs).
double FuelDemand(const VehicleSpec& T, const TruckState& t, double rpm, double fuel);
// Air drawn into her fuel line through a perished pipe, a share of the line a second (diesel); a petrol
// engine's carburettor bowl drains back by as much.
double FuelLineAir(const VehicleSpec& T, const TruckState& t);
std::string InjectorPlace(int Cyl);
// A diesel's injector in cylinder Cyl: how badly it dribbles (0 a good one).
double InjectorDribble(const VehicleSpec& T, const TruckState& t, int Cyl);

// ---- a petrol engine's ignition ----
std::string LeadPlace(int Cyl);
// How strong a spark the coil gives at its own lead, 0..1 (the spark tester clipped on the coil's king lead).
double SparkAtCoil(const VehicleSpec& T, const TruckState& t, double Volts);
// Whether cylinder Cyl's plug lead carries the spark (in her, not broken down).
bool LeadSparks(const VehicleSpec& T, const TruckState& t, int Cyl);
// How far her timing is out, degrees retarded (0 right; her distributor's "timing" fault).
double TimingRetard(const VehicleSpec& T, const TruckState& t);

// ---- engine health ----
// What cylinder Cyl has lost of its compression to a burnt valve or a blown head gasket, 0..1.
double CylinderLeak(const VehicleSpec& T, const TruckState& t, int Cyl);
// The pair of cylinders a blown head gasket joins (-1 if it isn't blown).
int GasketBetween(const VehicleSpec& T, const TruckState& t);

// ---- cooling ----
// How well her fan belt drives her fan, water pump and dynamo at these revs, 0..1 (1 tight, 0 snapped or off).
double BeltDrive(const VehicleSpec& T, const TruckState& t, double rpm);
// How freely her water goes round (her pump and belt), 0..1.
double WaterFlow(const VehicleSpec& T, const TruckState& t, double rpm);
// (V3) How much of her radiator's core the air gets through: fins packed with mud and chaff pass less, 0..1.
double FinsShare(const TruckState& t);
// Her thermostat's opening, given what a good one would be at her temperature.
double ThermostatOpen(const VehicleSpec& T, const TruckState& t, double open);
// Her hoses' and water pump's weeps, as shares of full a second (added to her radiator's).
double HoseLeakShare(const VehicleSpec& T, const TruckState& t);

// ---- what the faults add to each firing ----
// (Gunner) Her exhaust manifold blowing at the head, 0..1 (a chuff at the joint, for her sound).
double ManifoldBlow(const TruckState& t);

// How likely cylinder Cyl misses on this stroke beyond her usual misses, at these revs and rack (0..1).
double ExtraMiss(const VehicleSpec& T, const TruckState& t, int Cyl, double rpm, double fuel);
// How much faster she must turn to catch (1: as she is): a retarded timing, a flooded carburettor.
double FireRise(const VehicleSpec& T, const TruckState& t);
// The share of her power she keeps (timing, a blocked jet), 0..1.
double PowerShare(const VehicleSpec& T, const TruckState& t, double rpm, double fuel);

// What the D3 faults do in a systems step that isn't the pressure or the heat: air into a perished line,
// dust past a split hose wearing her rings, a blocked oil filter's dirty oil wearing her bearings.
void StepEngineParts(const VehicleSpec& T, TruckState& t, double dt, double rpm);

// The numbers (the same for every kind; tuned so each fault shows on its test inside a minute).
namespace EngineFaultTuning
{
constexpr double CloggedAir = 0.6;        // a fully clogged filter passes this much less air
constexpr double DustWear = 0.000012;     // compression lost a second at idle revs with unfiltered air
constexpr double PumpWorn = 0.65;         // a worn pump makes this much less pressure, hot
constexpr double ReliefStuckBar = 0.55;   // a relief valve stuck open holds her pressure to this share of her idle bar
constexpr double FilterBypass = 0.35;     // a blocked filter's bypass loses this much pressure at revs
constexpr double BearingBar = 0.6;        // worn big ends lose this much pressure hot
constexpr double BearingFromDirt = 0.00002; // bearing wear a second from a blocked filter's dirty oil
constexpr double WeakPump = 0.75;         // a weak lift pump keeps up with this much less
constexpr double BlockedGauze = 0.8;      // a blocked gauze passes this much less
constexpr double BlockedJet = 0.7;        // a blocked main jet passes this much less
constexpr double StarveMiss = 1.6;        // misses per share of demand over supply
constexpr double LineAir = 0.02;          // a perished line lets in this share of the line a second
constexpr double DribbleMiss = 0.75;      // a dribbling injector's cylinder misses this often
constexpr double LeadMiss = 1.0;          // a bad lead's cylinder never fires
constexpr double WeakCoilHot = 0.85;      // a weak coil loses this much spark when hot
constexpr double CondenserSpark = 0.55;   // a failed condenser's spark is this much weaker
constexpr double CondenserBurn = 0.004;   // and burns her points this fast a second while she runs
constexpr double TimingMost = 18;         // a fully out timing, degrees retarded
constexpr double TimingFire = 1.4;        // and she must turn this much faster to catch
constexpr double TimingPower = 0.35;      // and loses this much power
constexpr double TimingHeat = 0.5;        // and this much more of her work goes into her water
constexpr double FloatRich = 0.45;        // a flooding carburettor misses this often
constexpr double FloatFire = 1.6;         // and wants this much more cranking hot
constexpr double ValveLeak = 0.8;         // a burnt valve's cylinder loses this much compression
constexpr double ValveMiss = 0.8;         // and misses this often
constexpr double StickMiss = 0.35;        // a sticking valve's cylinder misses this often cold
constexpr double GasketLeak = 0.6;        // a blown gasket's pair lose this much compression
constexpr double GasketMiss = 0.4;        // and miss this often
constexpr double GasketHeat = 0.35;       // and this much more of her work heats her water (gas in it)
constexpr double GasketPush = 0.00025;    // and push this share of her water out a second running
constexpr double ShutOpen = 0.08;         // a thermostat stuck shut opens no more than this
constexpr double OpenOpen = 0.95;         // one stuck open is always this far open
constexpr double PumpFlow = 0.85;         // a failed water pump moves this much less water
constexpr double PumpWeep = 0.00015;      // and weeps this share of full a second running
constexpr double BeltSlip = 0.6;          // a slack belt slips this much at the top of her revs
constexpr double HoseWeep = 0.0012;       // a perished hose weeps this share a second, hot
// (V3 pilot, Docs/V3.md M3b: the research workbook's faults the game didn't have; dealt only by name.)
constexpr double CrushedLine = 0.85;      // a crushed fuel line passes this much less
constexpr double BlockedFinal = 0.8;      // a blocked final fuel filter passes this much less
constexpr double SealWeep = 0.0005;       // a water pump's weeping seal loses this share a second, running hot
constexpr double FinsBlock = 0.6;         // radiator fins packed solid pass this much less air
constexpr double PickupStarve = 0.6;      // a sludged pickup screen loses this much oil pressure, hot and revved
// (The Morvern Gunner's, Docs/NewVehicles.md N2b; dealt only by name.)
constexpr double DiaphragmPower = 0.6;    // a split diaphragm's piston stays down: this much power lost at her top revs
constexpr double FollowerPower = 0.4;     // worn cam followers lift every valve short: this much power lost at her top revs
constexpr double ManifoldPower = 0.06;    // a blowing manifold loses a little of her exhaust's scavenge
} // namespace EngineFaultTuning
} // namespace DeadIronSim
