// WATER'S MARKS ON A TRUCK: how wet her body is, up to where, and how much mud or grime the water has
// washed off or the wheels have caked on, by height. Plain C++17, no Unreal headers (Docs/Wet.md).
//
// The host steps one FBodyWet per truck from what her sim says about the water (Sim/Vehicle: the
// water standing over her ground line, her bow wave), the weather (rain, how fast things dry, a roof
// over her) and her wheels (slip in soft ground throws mud up her sides). Every player draws the same
// marks from the few bytes FBodyWetWire packs (about 12 a truck, sent when they change).
//
// Heights are metres above her own ground line, in her design frame (her up), so the line stays put
// on her body as she climbs out of a ford on a slope.
//
//   - WetLine: the highest the water (and its bow wave) reached since she was last dry. Below it the
//     paint is dark and glossy and drips; it dries back to nothing over a game hour or so.
//   - Wet: how wet she still is below the line (1 just out of the water, 0 dry).
//   - RainWet: wet all over from rain (beads on what faces up). None under a roof.
//   - Dirt: one value a band of `Band` m from her ground line up. Below 0 the water has washed her
//     cleaner than her paint's own grime (-MostClean at most: old grime never all comes off in a
//     ford); above 0 is fresh mud the wheels have thrown up, which water takes off quickly.
#pragma once

#include <array>
#include <cstdint>

namespace DeadIronSim
{
constexpr int WetBands = 8;

struct FBodyWetConfig
{
	double Band = 0.25;          // m a dirt band
	double SplashMost = 0.5;     // m the bow wave can carry the wet line above the water
	double DryHours = 1.2;       // game hours from soaked to dry in ordinary weather
	double RainWetHours = 0.15;  // game hours to be wet all over in full rain
	double MudWash = 0.08;       // fresh mud washed off a second by still water (and as much again per m/s of flow)
	                             // (0.35 until 0.11: a ford took a caked truck clean in three seconds)
	double GrimeWash = 0.012;    // the paint's own grime washed off a second, likewise
	double MostClean = 0.7;      // the most of a part's own grime a ford takes off
	double RainWash = 0.25;      // fresh mud full rain takes off a game hour (from the upper bands most)
	// Mud builds up slowly, so how muddy she is says how long she has been in it (the person, 0.11: "it should
	// build and build with time so that you can almost tell how long the vehicle has been in the mud"). Until
	// 0.11 these were 0.06 and 0.004: two seconds spinning caked her, so the mud was just "there".
	// (0.0008 and 0.00025 in 0.11: after a lot of mud "hardly any splattering", the person, 7 Dec 2026.)
	double Cake = 0.0013;        // fresh mud caked a second per (m/s of slip x softness) at the wheels' height:
	                             //   all four spinning hard in a bog, caked in about four minutes
	double CakeDrive = 0.0004;   // and per (m/s of speed x softness), from the tread throwing it: a soft field at
	                             //   a steady 30 km/h, half muddy in about six minutes and caked in twelve
	double CakeTop = 1.1;        // m: above this the wheels throw nothing
	double Settle = 0.03;        // a game hour: washed-clean paint dulls back toward its own grime
};
const FBodyWetConfig& BodyWetConfig();

struct FBodyWetIn
{
	double WaterNow = 0;   // m above her ground line the water stands now (0 or less: out of it): a burn, a loch
	double Puddle = 0;     // m above her ground line a rut's puddle stands at a wheel: muddy water, which wets
	                       //   her but washes nothing off (0.10: a waterlogged rut took her mud off as it went on)
	double Bow = 0;        // m: her bow wave's height over the water (Sim/Vehicle TruckState.Bow)
	double Flow = 0;       // m/s: the water going past her (the stream's flow less her own speed)
	double Rain = 0;       // 0..1 now
	bool bCovered = false; // a roof over her: no rain on her
	double DryRate = 1;    // how fast things dry now: 1 ordinary, more in sun and wind, less in fog
	double Slip = 0;       // sum over her wheels on the ground of |slip| (m/s) x softness
	double SoftSpeed = 0;  // her speed (m/s) x the softness under her (mean of her wheels on the ground)
};

struct FBodyWet
{
	double WetLine = 0;
	double Wet = 0;
	double RainWet = 0;
	std::array<double, WetBands> Dirt{};
};

// One step: Dt real seconds (the water's and the wheels' work), Dh game hours (drying and rain).
void StepBodyWet(FBodyWet& S, const FBodyWetIn& In, double Dt, double Dh, const FBodyWetConfig& C = BodyWetConfig());

// The dirt at a height (m above her ground line), as the material reads it: linear between band middles.
double DirtAt(const FBodyWet& S, double Height, const FBodyWetConfig& C = BodyWetConfig());

// What travels: WetLine in cm, Wet and RainWet a byte each, each band's dirt -127..127.
struct FBodyWetWire
{
	uint16_t LineCm = 0;
	uint8_t Wet = 0, RainWet = 0;
	std::array<int8_t, WetBands> Dirt{};

	bool operator==(const FBodyWetWire& O) const { return LineCm == O.LineCm && Wet == O.Wet && RainWet == O.RainWet && Dirt == O.Dirt; }
	bool operator!=(const FBodyWetWire& O) const { return !(*this == O); }
};
FBodyWetWire PackBodyWet(const FBodyWet& S);
FBodyWet UnpackBodyWet(const FBodyWetWire& W);
} // namespace DeadIronSim
