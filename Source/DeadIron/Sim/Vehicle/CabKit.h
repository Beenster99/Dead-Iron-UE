// Docs/CabLightsWipers.md. A truck's cab light, windscreen wipers and the rain on her screen, as plain C++ for
// Vehicle/DITruckCab and SimTest/CabLights: the wipers each kind carries (Data/Vehicles/_wipers/wipers.json,
// written by Tools/vehicles/wipers.py), where her cab light hangs (Data/Vehicles/cab_lights.json, from
// Tools/vehicles/cab_lights.py), the wiper motor's stroke, how long ago a blade went over a spot of the glass
// (the windscreen's material works the same out for every pixel: Tools/vehicle_look/screen_rain.hlsl), and how
// wet her screen is.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;

// One wiper (vehicle.json's glTF frame: metres, +x her left, +y up, +z forward).
struct WiperDef
{
	std::string Part;    // wiperL / wiperR (her part: it works only while it is on her)
	std::string Pane;    // the screen part whose glass it wipes
	V3 Pivot, Axis, Park;   // its spindle, the spindle's axis out of the glass, the way it lies parked (unit)
	double Reach = 0.0;     // m from the spindle to the blade's far end
	double BladeFrom = 0.0; // m from the spindle to the blade's near end
	double SweepDeg = 0.0;  // how far it swings from parked, signed: + right-handed about Axis
	double Cycle = 1.4;     // s for one stroke up and back
	// The way it lies SweepDeg from parked.
	V3 At(double Deg) const;
};

// Each kind's wipers (none for a kind without a windscreen).
bool ReadWipers(const Json& File, std::map<std::string, std::vector<WiperDef>>& Out);
bool ReadWipersFile(const std::string& Path, std::map<std::string, std::vector<WiperDef>>& Out, std::string* Error = nullptr);

// Each kind's cab light, in cabs.json's design frame (x right, y up, -z forward).
bool ReadCabLightsFile(const std::string& Path, std::map<std::string, V3>& Out, std::string* Error = nullptr);

namespace CabKit
{
// How far through its swing a wiper is (0 parked .. 1 at the top), Phase s into a stroke of Period s: a crank
// drives it, so it slows at each end.
double Swing(double Phase, double Period);
// Seconds since the blade went over the spot F of its swing (0..1), Phase s into the stroke; it goes over each
// spot twice a stroke, going up and coming back.
double SinceWiped(double F, double Phase, double Period);

// The wiper motor: runs while switched on (with her master switch on); switched off, it finishes its stroke
// and parks the blades (self-parking, as real ones do).
struct Motor
{
	double Phase = 0.0;       // s into the stroke
	bool bRunning = false;
	double SinceStop = 1e5;   // s since it last parked (the blades last went over the glass then)
	void Step(bool bOn, double Dt, double Period);
};

// Water on her screen (0 dry .. 1 streaming): rain where the sky is over her (not under the shed's roof)
// lands on it in seconds; it dries off in a couple of minutes once it stops.
double StepScreenWet(double Wet, double Rain, bool bCovered, double Dt);
// Seconds for drops to cover a wiped patch again: quicker the harder it rains and the faster she goes.
double RefillSeconds(double Rain, double SpeedMs);
// (Snow, Docs/Weather.md) How warm her glass is kept, 0..1: the heater (fitted, switched on, the engine
// running) blows it warm; a warm engine alone a little.
double ScreenWarmth(bool bHeaterBlowing, double EngineWarm);
// Mist on the inside of her glass (0..1): cold damp air on cold glass forms it over a few minutes; the
// heater clears it in under a minute, a warm engine alone slowly.
double StepScreenMist(double Mist, double Air, double Rain, double Warmth, double Dt);
// Snow on her screen (0..1, where the wipers have not been): settles while snow falls on her (not under a
// roof), melts off warm glass or in air over 1 C.
double StepScreenSnow(double Snow, double SnowFall, bool bCovered, double Air, double Warmth, double Dt);
} // namespace CabKit
} // namespace DeadIronSim
