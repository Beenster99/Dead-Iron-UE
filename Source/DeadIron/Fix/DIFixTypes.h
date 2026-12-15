// What every machine sees of a truck's batteries, fuel, oil and water (Fix/UDIFixComponent replicates it):
// only what can be seen, heard or read off her, never which fault she has. See Docs/Fix.md.
#pragma once

#include "CoreMinimal.h"
#include "DIFixTypes.generated.h"

// The places on her that hands and tools work at (Data/Fix/works.json, Dead Iron's works.ts).
UENUM()
enum class EDIServicePoint : uint8
{
	None,
	Locker,     // the battery locker's door (Fix/UDIBatteryLocker)
	Terminals,  // her battery terminals (the multimeter's probes, the booster's clamps, the charged pair), in the open locker
	FuelCap,    // the tank's filler cap
	RadCap,     // the radiator's cap (under the bonnet)
	OilCap,     // the engine's oil filler cap (under the bonnet)
	Dipstick,   // (under the bonnet)
	BleedScrew, // on the fuel filter's head (under the bonnet): the spanner
	Primer,     // the lift pump's hand primer (under the bonnet)
	StopLever,  // the injection pump's stop lever (under the bonnet): oil and hands
	Injectors,  // her injectors' pipe nuts (under the bonnet): the spanner cracks them, to blow a drowned engine clear
	DrainTap,   // the drain tap under the fuel filter's glass bowl (under the bonnet): hands
	Starter,    // her starter motor and dynamo (under the bonnet): water dispersant on them when damp
	RadTap,     // the drain tap at the bottom of her radiator (from outside, low at her front): hands (Docs/Fix.md "Oil changes and coolant flushes")
	Tyre0, Tyre1, Tyre2, Tyre3, Tyre4, Tyre5, // her tyres' valves: the foot pump
	// The running gear's fillers (Docs/RunningGear.md "Topping up and bleeding"), on her own parts' meshes:
	GearPlug,    // her gearbox's level plug, on its right side, from under her: hands take it out, gear oil goes in
	AxlePlug,    // her rear axle's filler plug, on the back of its casing: the same
	BrakeCap,    // her brake fluid reservoir's cap, on the master cylinder (under the bonnet): hands, brake fluid
	BleedNipple, // a rear brake's bleed nipple, behind the drum: the spanner held on it bleeds her brakes
	Count UMETA(Hidden)
};

// What came out at the bleed screw on the last stroke (Sim/Fix EBleed), as seen.
UENUM()
enum class EDIBleedSeen : uint8
{
	Hard,
	Nothing,
	Air,
	Froth,
	Fuel,
};

// What runs out of the bowl's drain tap, or spurts from cracked injectors (Sim/Fix EOut), as seen.
UENUM()
enum class EDIOutSeen : uint8
{
	Nothing,
	Water,
	Fuel,
	Air,
};

USTRUCT()
struct FDIFixView
{
	GENERATED_BODY()

	// Caps and lids open, things on her (as seen).
	UPROPERTY() bool bFuelCap = false;
	UPROPERTY() bool bRadCap = false;
	UPROPERTY() bool bOilCap = false;
	UPROPERTY() bool bLocker = false;
	UPROPERTY() bool bDipstick = false;
	UPROPERTY() bool bBooster = false;
	UPROPERTY() bool bBatteriesOut = false;   // her pair lifted out of the locker
	UPROPERTY() bool bBleedOpen = false;
	UPROPERTY() bool bStopWet = false;
	UPROPERTY() bool bBonnetOpen = false;
	// The stop lever on the pump: 0 at run .. 1 at stop.
	UPROPERTY() float StopLever = 0.f;
	// Seized there, how far it has been freed (0..1), and a count of the times it has been worked by hand
	// (each a quarter second's work): what its drawn arm rocks by (Fix/DIHandLevers).
	UPROPERTY() bool bStopSeized = false;
	UPROPERTY() float StopFree = 0.f;
	UPROPERTY() uint8 StopWorks = 0;
	// What the multimeter would read across her batteries (V).
	UPROPERTY() float Volts = 0.f;
	// The dials (as the cab shows them: Sim/Fix GaugeReadings).
	UPROPERTY() float GaugeOil = 0.f;
	UPROPERTY() float GaugeWater = 40.f;
	UPROPERTY() float GaugeVolts = 0.f;
	UPROPERTY() float GaugeFuel = 0.f;
	// (V4 vehicle upgrades) Her oil's temperature, C, for an oil temperature gauge fitted to her.
	UPROPERTY() float GaugeOilTemp = 12.f;
	// (V3 M7b) The Surveyor III's brake air, lb/sq in, for her cab's air gauge.
	UPROPERTY() float GaugeAir = 0.f;
	UPROPERTY() uint8 Lamps = 0; // 1 oil, 2 water, 4 charge
	// The engine, for her sound and smoke: revs, the rack (0..1), turning over, firing.
	UPROPERTY() float Rpm = 0.f;
	UPROPERTY() float Rack = 0.f;
	UPROPERTY() bool bRunning = false;
	UPROPERTY() bool bCranking = false;
	UPROPERTY() float Rough = 0.f;
	UPROPERTY() float Temp = 12.f;
	// What her engine's faults sound like (fault-finding stage D3, Sim/TruckSound/FaultLayers.h: layers over her
	// own sounds), each 0 none .. 1 worst, in twentieths: big ends knocking, a valve tapping, the water pump's
	// whine, the fan belt slipping, the intake hose hissing, a burnt valve's puff.
	UPROPERTY() float NoiseKnock = 0.f;
	UPROPERTY() float NoiseTap = 0.f;
	UPROPERTY() float NoiseWhine = 0.f;
	UPROPERTY() float NoiseSlip = 0.f;
	UPROPERTY() float NoiseHiss = 0.f;
	UPROPERTY() float NoisePuff = 0.f;
	// The soundscape's recorded hints (FaultLayers.h): a dribbling injector's nail, a blown gasket's tick, a weak
	// spark's exhaust bangs, a lean carb's spitting, a rich mixture's burble.
	UPROPERTY() float NoiseNail = 0.f;
	UPROPERTY() float NoiseGasket = 0.f;
	UPROPERTY() float NoiseSpark = 0.f;
	UPROPERTY() float NoiseLean = 0.f;
	UPROPERTY() float NoiseRich = 0.f;
	// Smoke at the stack (0..1 each).
	UPROPERTY() float SmokeWhite = 0.f;
	UPROPERTY() float SmokeBlack = 0.f;
	// Oil burnt in her cylinders (0..1: blue smoke; Sim/Exhaust OilBurn).
	UPROPERTY() float SmokeOil = 0.f;
	// What can be seen under the bonnet: oil on the dipstick (0..1), the water in the radiator (0..1).
	UPROPERTY() float OilMark = 0.f;
	UPROPERTY() float Water = 0.f;
	// Her tyres' pressures (0 flat .. 1 right).
	UPROPERTY() TArray<float> Tyres;
	// Each tyre's tread worn, 0 new .. 1 bald, in steps of 5 % (Sim/Bench/Tyres.h).
	UPROPERTY() TArray<float> Treads;
	// The bleed screw: what came out on the last stroke of the primer, and a count of strokes (each
	// new one is a stroke to show and hear).
	UPROPERTY() EDIBleedSeen Bleed = EDIBleedSeen::Hard;
	UPROPERTY() uint16 Strokes = 0;
	// After a ford: her injectors cracked, the bowl's drain tap open, what runs out of each, how much of
	// the glass bowl is water (0..1), how wet her starter and dynamo look (0..1).
	UPROPERTY() bool bCracked = false;
	UPROPERTY() bool bDrainOpen = false;
	UPROPERTY() EDIOutSeen DrainOut = EDIOutSeen::Nothing;
	UPROPERTY() EDIOutSeen Spit = EDIOutSeen::Nothing;
	UPROPERTY() float BowlWater = 0.f;
	UPROPERTY() float StarterDamp = 0.f;
	// Oil changes and coolant flushes (Sim/Fix/Drain.h): her radiator's drain tap open, her sump plug undone
	// or out, what is running out of each now (litres a second, in twentieths), and how worn her oil and
	// coolant look (0 clean .. 1 spent, in twentieths: the dipstick's and the radiator neck's colour).
	UPROPERTY() bool bRadTap = false;
	UPROPERTY() bool bSumpOpen = false;
	UPROPERTY() float OilRun = 0.f;
	UPROPERTY() float WaterRun = 0.f;
	UPROPERTY() float OilDirt = 0.f;
	UPROPERTY() float WaterDirt = 0.f;
	// The running gear's fillers (Docs/RunningGear.md "Topping up and bleeding"): plugs out and the reservoir's
	// cap off; how full each is as seen at it (0..1, in twentieths: oil up to a plug's lip at 1); and what
	// ran out of the bleed nipple last (0 nothing, 1 bubbles, 2 clean fluid) with a count of beats bled.
	UPROPERTY() bool bGearPlug = false;
	UPROPERTY() bool bAxlePlug = false;
	UPROPERTY() bool bBrakeCap = false;
	UPROPERTY() float GearLevel = 0.f;
	UPROPERTY() float AxleLevel = 0.f;
	UPROPERTY() float BrakeLevel = 0.f;
	UPROPERTY() uint8 BrakeBleed = 0;
	UPROPERTY() uint16 BrakeBeats = 0;
	// What is wrong with her, by Dead Iron's fault ids (Sim/Fix FaultsOf): only the help's "What's wrong with
	// her?" page reads it (Sim/Fix/Diagnosis), so a guest's page is the host's. Docs/Diagnosis.md.
	UPROPERTY() TArray<FName> Faults;
};
