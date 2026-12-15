// What hands and tools do to a truck's batteries, fuel, oil and water, and what the player can
// read off her: Dead Iron's src/sim/systems.ts (primerStroke, workStopLever, exhaustSmoke),
// items.ts (pourItem, the booster pack, the charged pair, the foot pump, the compression gauge),
// gauges.ts and the bodies of simulation.ts's intents. Plain C++17, no Unreal types.
//
// Nothing here knows which fault she has. The rules only change the quantities the truck sim reads
// (TruckState::Systems, her wheels' pressures, her parts' faults) and these few of Dead Iron's that
// only the fixing needs (FixState). The host runs them; the machines draw what comes of them.
#pragma once

#include <cstdint>
#include <string>

#include "Fix/FixSpec.h"
#include "Vehicle/Truck.h"

namespace DeadIronFix
{
using DeadIronSim::TruckState;

// What she has open and what is on her, and the parts of the fuel system's state that Dead Iron
// keeps besides the drive's (SystemsState): one per truck, beside her TruckState.
struct FixState
{
	// The bleed screw on the fuel filter's head: how many strokes of the primer since it was
	// opened, and what came out at it on the last one (0 nothing or air .. 1 solid fuel).
	int BleedStrokes = 0;
	double BleedFlow = 0;
	// The injection pump's stop lever: wetted with penetrating oil; how far it has been worked free (0..1).
	bool bStopOiled = false;
	double StopFree = 0;
	// The fuel gauge's sender stuck on an old truck (share of full it shows, whatever is in the
	// tank), or below 0 for a sender that works.
	double FuelSender = -1;
	// Her caps and lids (Dead Iron t.parts): the tank's filler cap, the radiator's, the oil filler's,
	// the battery locker's lid; the dipstick drawn out.
	bool bFuelCap = false, bRadCap = false, bOilCap = false, bLocker = false, bDipstick = false;
	// The booster pack's leads on her batteries (TruckState::Systems.Boost follows this).
	bool bBooster = false;
	// (Dead Iron UE) Her batteries lifted out of the locker (the person, 0.11.0: "How do you remove a battery?"):
	// nothing electrical works until a pair goes back in.
	bool bBatteriesOut = false;
	// Her bonnet open on either side (the teardown's hinged panels: the Unreal side sets this).
	bool bBonnetOpen = false;
	// (Dead Iron UE) The drain tap at the bottom of her radiator, open (Sim/Fix/Drain.h).
	bool bRadTap = false;
	// (Dead Iron UE) The running gear's fillers (Docs/RunningGear.md "Topping up and bleeding"): her gearbox's
	// level plug and her rear axle's filler plug out, her brake fluid reservoir's cap off (under the bonnet).
	bool bGearPlug = false, bAxlePlug = false, bBrakeCap = false;
};

// What came out at the bleed screw on a stroke of the primer, or how the primer felt.
enum class EBleed : uint8_t
{
	Hard,    // screw shut and the line full: the primer goes hard after a few strokes
	Nothing, // tank dry: the primer sucks nothing up
	Air,     // screw open: air hisses out
	Froth,   // spitting froth, fuel and air
	Fuel,    // solid fuel, no bubbles: bled
};

// What runs out of a brake bleed nipple held open (Docs/RunningGear.md "Topping up and bleeding").
enum class EBrakeBleed : uint8_t
{
	Nothing, // the reservoir is dry (or her master cylinder is off): nothing to push through
	Air,     // fluid with bubbles in it: air still in her pipes
	Fluid,   // clean fluid, no bubbles: bled
};
// The spanner held on a rear wheel's bleed nipple for Seconds (her pedal pumped as it is held: a one-man
// bleed). Pushes fluid through from the reservoir and air out with it.
EBrakeBleed BleedNipple(const FixSpec& S, TruckState& T, double Seconds);
// What a gear oil level plug shows: 1 oil up to the plug's lip, less below it (0..1).
double GearPlugLevel(const TruckState& T);
double AxlePlugLevel(const TruckState& T);
double ReservoirLevel(const TruckState& T);

// One stroke of the hand primer on the lift pump (Amount: of a full stroke). Dead Iron primerStroke.
EBleed PrimerStroke(const FixSpec& S, TruckState& T, FixState& F, double Amount = 1);
// The bleed screw opened or shut with the spanner (her bonnet open). False if nothing changed.
bool SetBleed(TruckState& T, FixState& F, bool bOpen);
// Penetrating oil on the stop lever (bonnet open).
bool OilStopLever(FixState& F);
// The stop lever worked by hand (Amount: of a full push or pull; it only gives with oil on it).
// True on the stroke it comes free.
bool WorkStopLever(const FixSpec& S, TruckState& T, FixState& F, double Amount);

// Whether a can of fuel is the kind her engine burns ("jerry" is diesel, "petrol" petrol; anything else: true).
bool RightFuel(const TruckState& T, const std::string& Kind);
// A can of `Kind` ("jerry" diesel, "petrol", "water", "engineOil") poured into its own filler, if it is open:
// at most `Litres`, and no more than there is room for. Returns the litres that went in.
double Pour(const FixSpec& S, TruckState& T, FixState& F, const std::string& Kind, double Litres);
// Room left for a can's contents at its filler (litres), 0 if the cap is on or there is no filler.
// Her tank's litres: her own sim's (a long-range tank or reserve cans on her, Docs/VehicleUpgrades.md),
// else her kind's.
double TankLitres(const FixSpec& S, const TruckState& T);
double RoomFor(const FixSpec& S, const TruckState& T, const FixState& F, const std::string& Kind);

// The booster pack's leads put on her batteries (the locker open), or taken off. False if refused.
bool SetBooster(TruckState& T, FixState& F, bool bOn);
// The charged pair from the bench fitted in place of hers (the locker open). Dead Iron dropItem.
bool FitBatteries(TruckState& T, FixState& F);
// Her pair lifted out (locker open, booster off): her charge goes to nothing. Returns the pair's charge (0..1)
// as it came out, or -1 if it can't come out.
double TakeBatteriesOut(TruckState& T, FixState& F);
// A pair put back in her empty locker at its own charge (0..1).
bool PutBatteriesIn(TruckState& T, FixState& F, double Charge);
// ---- after a ford (Dead Iron W2 and Dead Iron UE's water model: Sim/Vehicle/Wading.h) ----
// A diesel's injector pipe nuts cracked open with the spanner, or done up (her bonnet open): cracked,
// nothing holds compression and nothing fires, and each turn of the engine blows the water out of a
// drowned one (Engine.cpp). False if refused (a petrol engine, the bonnet shut) or no change.
bool SetInjectors(const FixSpec& S, TruckState& T, FixState& F, bool bOpen);
// The drain tap under the fuel filter's glass bowl opened or shut by hand (her bonnet open): the
// water runs out first, then fuel, and air gets into the line (bleed her after). False if no change.
bool SetDrain(TruckState& T, FixState& F, bool bOpen);
// Water dispersant sprayed over her starter and dynamo for `Seconds` (bonnet open): dries their damp.
// True if there was damp to dry.
bool DryStarter(const FixSpec& S, TruckState& T, FixState& F, double Seconds);

// The foot pump on a tyre for `Seconds`: its pressure rises (nothing on a wheel with no tyre, a
// broken one, or one taken off).
bool Inflate(const FixSpec& S, TruckState& T, int Wheel, double Seconds);
// The foot pump's release button held on a tyre's valve for `Seconds`: its air hisses out, down to flat
// (soft ground, then pumped back for the road). Nothing on a wheel with no tyre, a broken one, one taken
// off, or one already flat.
bool Deflate(const FixSpec& S, TruckState& T, int Wheel, double Seconds);
// A cap or lid opened or shut ("fuelCap", "radCap", "oilCap", "locker", "dipstick"). The radiator's
// cap and the dipstick want the bonnet open; no radiator, no cap. False if refused or no change.
bool SetCap(TruckState& T, FixState& F, const std::string& Which, bool bOpen);

// Each tick on the host, after her steps: the booster's leads pull off if she is driven away
// with them on (true when they did), and Systems.Boost follows the leads. Her bonnet shut, her dipstick
// is home.
bool StepFix(const FixSpec& S, TruckState& T, FixState& F);

// ---- what can be read off her ----

// The multimeter's probes on her battery terminals: what it reads (V). It reads the batteries
// themselves, so the master switch makes no difference; cranking, it reads them under load.
double MultimeterVolts(const TruckState& T);

// The cab's dials (Dead Iron gauges.ts). Oil pressure is a mechanical gauge (it reads with the
// master off); the others are electric and dead with it off. The rev counter is cable-driven.
struct Gauges
{
	double Oil = 0;      // bar
	double Coolant = 40; // deg C (the dial's floor is 40)
	double Volts = 0;    // V
	double Fuel = 0;     // share of full
	double Rpm = 0;
	bool LampOil = false, LampTemp = false, LampCharge = false;
};
Gauges GaugeReadings(const FixSpec& S, const TruckState& T, const FixState& F);

// The dipstick drawn out: where the oil comes to on it, 0 (dry tip) .. 1 (the top mark). Its two
// marks are at Low (0.3: under it the pressure falls) and Full (0.9: a sound sump).
double DipstickMark(const TruckState& T);
// The radiator's neck with its cap off: how full of water she is (0..1; the water shows in the
// neck above about 0.85, under it you see down the tubes).
double CoolantLevel(const TruckState& T);

// Smoke at the stack, from what is going into the cylinders (Dead Iron exhaustSmoke), each 0..1.
// No fuel injected: no smoke at all, however well she cranks.
struct Smoke
{
	double White = 0, Black = 0;
};
Smoke ExhaustSmoke(const FixSpec& S, const TruckState& T);

// What runs out somewhere (the bowl's open drain tap, her cracked injectors as she turns).
enum class EOut : uint8_t
{
	Nothing,
	Water,
	Fuel,
	Air,
};
// The bowl's drain tap, open: water while there is any in the bowl, then fuel; nothing once the tank is dry.
EOut DrainOut(const TruckState& T);
// How much of the filter's glass bowl is water, as seen through it (0..1).
double BowlWater(const TruckState& T);
// Her cracked injectors as she turns over at Rpm: water spurting while her cylinders have it, then
// fuel if it reaches the pump, else air; nothing if she isn't turning or they're done up.
EOut InjectorSpit(const FixSpec& S, const TruckState& T, double Rpm);
// How wet her starter and dynamo are (0..1: beads of water on them, as seen with the bonnet open).
double StarterDamp(const TruckState& T);

// What a cylinder squeezes to with her turning at Rpm (bar), for a compression gauge.
double CompressionAt(const FixSpec& S, const TruckState& T, int Cylinder, double Rpm);
} // namespace DeadIronFix
