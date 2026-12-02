// A truck in water (Docs/VehicleSim.md, "Water"): Dead Iron's wading (src/sim/vehicle.ts "IN WATER",
// W2) ported exactly, and Dead Iron UE's fuller model on top of it. Plain C++, no Unreal types.
//
// Dead Iron's model (TruckSim with no WaterTuning: what the wading traces check): her body is 18
// points, 2 across x 3 along x 3 up, between her bumpers' ends and `water.bottom..top` up her; each
// under the surface is buoyed by its share of `water.float` of her weight and dragged against the
// water's own motion (so a current pushes her). Her engine's air intake (or her snorkel's head) under
// the surface, or under the bow wave she pushes, is TruckState::Wading, which drowns her engine
// (Engine.cpp, Dead Iron engine.ts W2: hydraulic lock, a bent rod at speed, blown out with her
// injectors cracked).
//
// Dead Iron UE's model (TruckSim::SetWater with Data/Sim/Vehicles/_water.json), on top:
//   - her body's size is her own: buoyancy from the volume of her that keeps water out (a share per
//     kind, falling as her cab floods), drag from her frontal, side and underside areas (so a burn's
//     current pushes far harder on her side than on her nose, and drag builds with depth and speed);
//   - her tyres: the air in them floats them, and the water drags on them (a car goes light and
//     loses grip before her body is even wet, and with enough current and depth she floats off);
//   - wet brakes: a drum under water loses most of its bite, and dries as she drives and brakes;
//   - damp electrics: water over her starter and dynamo is a fault on her starter ("starter",
//     "damp"): a weak crank (0.8 of it added to the starter's `weak`, Engine.cpp), and the batteries
//     leak down; it dries out over minutes, faster with her engine running warm;
//   - water in her fuel: her tank's filler and vent under water lets it in ("fuelFilter", "water",
//     the fault Dead Iron already has: misfires, then she will not run until the bowl is drained).
//
// Per wheel and per truck it leaves what the water's looks need (ripples, spray, wet lines):
// WheelState::WaterDepth/WaterSurface, TruckState::Wading/WaterLine/Bow/Flooded.
#pragma once

#include <map>
#include <string>

#include "VecMath.h"

namespace DeadIronSim
{
struct Json;
struct VehicleSpec;

struct WaterTuning
{
	double Rho = 1000;                         // kg/m^3 (burn water)
	double CdFront = 0.9, CdSide = 1.1, CdUp = 1.2; // her body's drag coefficients
	double TyreCd = 0.9;
	double FlatTyreAir = 0.2;                  // a flat tyre's share of its air
	struct
	{
		double From = 0.4;     // the water over her tyre's foot, as a share of its radius, where the drum starts to wet
		double Soak = 1.5;     // how fast a drum under water wets (per s)
		double Fade = 0.65;    // a soaked brake's lost share of its bite
		double DryTime = 150;  // s to dry with no braking
		double DryBrake = 0.25; // more drying per s of full braking while turning
	} Brakes;
	struct
	{
		double Soak = 0.25;      // how fast her starter and dynamo damp when under (per s)
		double Full = 0.15;      // m over them for the fastest soaking
		double DryTime = 900;    // s to dry standing
		double DryRunning = 240; // s to dry with her engine running warm
		double Leak = 0.0004;    // her batteries' charge lost per s, fully damp
	} Electrics;
	struct
	{
		double Ingest = 0.02;    // water into her fuel per s, per m her filler is under (at most 0.5 m counted)
	} Fuel;
	// Her exhaust's outlet under water with her engine stopped (stalled or switched off): water runs back
	// up the pipe into her cylinders, this much (engine "water" fault) per s per m it is under, at most
	// 1 m counted. Running, her exhaust blows it clear. A stack exhaust (a vehicle upgrade) lifts it.
	struct
	{
		double Seep = 0.012;
	} Exhaust;
	double WadeShare = 0.8;      // Dead Iron CONFIG.access.wadeShare: the share of her intake's height that is a safe ford

	// Per kind (Data/Sim/Vehicles/_water.json "kinds"): her body's floating slab where it differs from
	// Dead Iron's, how much of it keeps water out, how fast her cab floods, where her starter and
	// dynamo are (design y) and her fuel filler (design frame).
	struct Kind
	{
		double Bottom = -1, Top = -1; // m up her design frame (-1: Dead Iron's)
		double Sealed = 0.1;          // share of her body's box that keeps water out
		double FloodRate = 0.05;      // per s: how fast her cab fills toward the water outside
		double DrainRate = 0.1;       // per s: and runs out again on dry land
		double Electrics = -1;        // her starter's and dynamo's height (-1: 0.55 of her intake's)
		bool HasFiller = false;
		V3 Filler;
	};
	std::map<std::string, Kind> Kinds;
	const Kind& KindOf(const std::string& Id) const;

	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, WaterTuning& Out, std::string* Error = nullptr);
};

// How deep a ford she can take safely at a walk (m): her intake's height (her snorkel's head with one on)
// times the safe share (Dead Iron access.ts: intake[1] * wadeShare).
double SafeWadeDepth(const VehicleSpec& T, bool Snorkel, double WadeShare = 0.8);

// The area of a circle of radius R below a line H up from its bottom (a tyre under H m of water).
double CircleSegment(double R, double H);
} // namespace DeadIronSim
