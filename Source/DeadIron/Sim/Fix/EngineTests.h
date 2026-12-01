// WHAT THE ENGINE TESTS READ (fault-finding stage D3, Docs/EngineFaults.md): the new test tools and the
// checks done by hand, eye and ear, as plain numbers off the truck, and the small classifiers that turn a
// reading into the board's answer (Data/Diagnosis/engine.json). Nothing here knows which fault she has:
// each reading comes from the quantities the truck sim keeps, so a test can only see what the fault does.
//
// The game calls these when a player really does the test (the tool in hand, aimed at the part); the
// board's solver calls the same classifiers on a bench copy (Sim/Diagnosis/ObserveEngine.cpp), so the
// board and the solver can't disagree. Definitions: EngineTests.inl, included by Service.cpp.
#pragma once

#include <string>

#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "TruckSound/FaultLayers.h"
#include "Vehicle/Truck.h"

namespace DeadIronFix
{
// ---- oil ----
// The test gauge screwed into her oil gallery's test port: her pressure now (bar). Mechanical: it reads
// with the master off. Classified against her own idle pressure: good, low or none.
double OilGaugeBar(const TruckState& T);
const char* OilGaugeAnswer(const FixSpec& S, double Bar, bool bRevved);

// ---- listening rod (a mechanic's stethoscope) on a part of her running engine ----
enum class EListen : uint8_t
{
	Quiet,   // the even whirr of a sound engine
	Knock,   // a deep knock from the bottom end, with her revs and worse under load (big ends)
	Tap,     // a sharp light tapping from the top (a sticking valve)
	Whine,   // a whine and grind (a water pump's bearing)
	Hiss,    // air hissing in (a split intake hose)
	Puff,    // a puff at the exhaust on one cylinder (a burnt valve)
	Nothing, // she isn't running
};
// Where: "bottom" (low on the block), "top" (the rocker cover, the head), "waterPump", "intake" (the
// air filter and hose), "exhaust". Running, the loudest fault there.
EListen ListenAt(const FixSpec& S, const TruckState& T, const std::string& Where);
const char* ListenName(EListen L);

// ---- a part looked at in the hand or in place ----
// What a part's own record shows when it's looked at (its fault, if it is one that shows): "clogged"
// (an air filter black with dust), "split" (a hose), "perished" (a hose), "blocked" (an oil filter's or a
// gauze's muck), "cracked" (a cap, a rotor), "burnt" (points, a valve seen with the head off), "worn"
// (a pump's gears), "dribble" (an injector on the bench: it dribbles), "bad" (a lead's insulation), "slack"
// / "snapped" (a belt), "stuck" (a relief valve), "shut" / "open" (a thermostat in hot water), or "good".
std::string LookAtPart(const TruckState& T, const std::string& Place);

// ---- fuel ----
// A fuel pipe cracked at her filter (diesel) or her carburettor's inlet (petrol) while she turns at Rpm
// with her rack at Fuel: how strongly fuel comes, 0 nothing .. 1 a strong steady flow; under 0.5 weak.
double CrackFlow(const FixSpec& S, const TruckState& T, double Rpm, double Fuel);
// A perished line's air: froth in the fuel at the cracked pipe.
bool CrackFroth(const TruckState& T);
// Bleeding from dry: the primer strokes before solid fuel comes (a blocked gauze makes it many).
int PrimeStrokes(const FixSpec& S, const TruckState& T);
// Cutting one cylinder out (her injector's pipe nut cracked, or a petrol engine's plug lead pulled off)
// at tick-over: how many revs she drops (a dead cylinder: next to none).
double CutOutDrop(const FixSpec& S, const TruckState& T, int Cyl);
// The carburettor wet with petrol (a flooding float).
bool CarbWet(const TruckState& T);

// ---- a petrol engine's ignition ----
enum class ESpark : uint8_t
{
	None,
	Weak,   // a thin yellow thread
	Strong, // a fat blue crack
};
// The spark tester clipped on the coil's own lead, cranking at these volts (Hot: her temperature now).
ESpark SparkTesterCoil(const FixSpec& S, const TruckState& T, double Volts);
// The spark tester on cylinder Cyl's plug lead, cranking.
ESpark SparkTesterLead(const FixSpec& S, const TruckState& T, double Volts, int Cyl);
const char* SparkName(ESpark Sp);
// The timing light on her crank pulley's marks, running: degrees late of the mark (0 on it).
double TimingLightLate(const TruckState& T);
// Feeler gauges in her points' gap: thousandths of an inch (15 a good gap) and whether the faces are pitted.
double PointsGapThou(const TruckState& T);
bool PointsPitted(const TruckState& T);

// ---- cooling ----
// Her top and bottom hoses felt by hand or read with the thermometer (deg C).
double HoseTemp(const FixSpec& S, const TruckState& T, bool bTop);
// The fan belt pressed midway between its pulleys: how far it gives (mm; about 12 a good one, more slack;
// below 0 there isn't one to press).
double BeltGiveMm(const TruckState& T);
// Bubbles rising in her radiator's neck with the cap off and her running (a blown head gasket).
bool RadiatorBubbles(const TruckState& T);
// A hose wet with water (a perished one, once she has been hot).
bool HoseWet(const FixSpec& S, const TruckState& T, bool bTop);

// ---- fixing by hand ----
// The distributor's clamp slackened and the body turned back with the timing light on her marks, for
// Seconds: her timing comes back to the mark. True when it reaches it.
bool SetTiming(TruckState& T, double Seconds);
// Penetrating oil on her valve stems with her rocker cover off: a sticking valve frees. False if refused
// (the cover still on) or nothing to free.
bool OilValveStems(TruckState& T);
// ---- what her faults sound like (TruckSound/FaultLayers.h: layers over her own sounds) ----
// How present each fault's noise is on her now, off her parts: worn big ends knock, a sticking valve taps, a
// failed water pump whines, a slack belt slips, a split intake hose hisses, a burnt valve puffs. All nought on a
// sound truck.
DeadIronSim::FFaultNoise FaultNoises(const DeadIronSim::VehicleSpec& Spec, const TruckState& T);

} // namespace DeadIronFix
