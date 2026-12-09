// Power for the work lights, plain C++ (Docs/Lights.md "Power"). The person (2026-11-29): "Can we use the
// generator in the game to plug a light into for working in the field at night?"; (2026-11-30, 0.5.2): "The
// lights shouldn't switch on or off unless they have power. Please allow them to be plugged into the wall in
// the shed or the generator with a 3 pin plug".
//
// Each work light has a lead with a 3-pin plug on its end. The plug is coiled at the light's foot, in
// someone's hand, in a wall socket in the shed (double sockets on its walls, Data/Lights/placed.json
// "sockets") or in one of the generator's outlets. In a wall socket it has mains power; in the generator,
// power while the generator runs. A light only switches with power, and shines while it has it. Pushed (or
// the generator carried) further than its lead reaches, the plug is pulled out and the lead springs back
// to the light. The generators (the shed's small_generator and field_generator, bought as upgrades) work as
// real ones do (the person, 2026-12-03): petrol in the tank and oil in the sump, an engine switch and an
// electric start button, the odd start that doesn't catch (more often cold); they burn petrol faster the
// more they power, and stop when the tank runs dry, the oil falls under the cut-out's level, they are
// overloaded or switched off. The numbers are Data/Lights/lights.json's "power"
// block. The Unreal side is Source/DeadIron/Lights (ADIWorkPower); SimTest/Lights tests this.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLights
{
// A kind of generator (the person, 2026-11-30: the welder "can be plugged into the mains at the yard and also
// into the bigger generator in the field (it shorts out the small generator)"). Kind 0 is the small one, the
// "generator" upgrade (the flat numbers of the "power" block); the others are the block's "generators".
// A point on a generator's model (Tools/upgrades/make_upgrade_models.py; metres in the model's frame: x its
// right, y up from the floor, z out of its front). The game turns it to the actor's (x, z, y) in cm.
struct GenPoint
{
	double X = 0, Y = 0, Z = 0;
};

// Where a generator's controls are on its model (the person, 2026-12-03: "They have a power button and an
// electric starter button ... They have a couple of plugs on them which can be plugged in to"). Empty
// Outlets: a model with no points (a trailer fit-out's generator, inside the fit-out's own model).
struct GenPoints
{
	GenPoint Switch;               // the engine switch (on/off)
	GenPoint Start;                // the electric start button
	GenPoint Fuel;                 // the petrol filler cap
	GenPoint Oil;                  // the oil filler cap
	std::vector<GenPoint> Outlets; // each 3-pin outlet's face
};

struct GenKind
{
	std::string Id;            // "small", "field"
	std::string Prop;          // the shed prop that is one ("" for one made at run time: a trailer fit-out's)
	std::string Name;          // what the prompt calls it
	double RatedW = 2000;      // what it gives before it trips
	double TankL = 6;          // its tank (petrol)
	double IdleLph = 0.3;      // petrol burnt an hour powering nothing
	double FullLph = 0.9;      // ... at its rated load (in between: a straight line)
	int Outlets = 2;           // its 3-pin outlets: what it powers at once
	double OilL = 0.6;         // its sump, full
	double OilMinL = 0.35;     // under this its low-oil cut-out stops it (and it won't turn over)
	double OilLph = 0.01;      // engine oil burnt an hour running
	double CatchCold = 0.6;    // the chance it catches on a press of the start button, cold ...
	double CatchWarm = 0.95;   // ... and warm (run in the last few minutes)
	double CatchTry = 0.25;    // each failed try before adds this much (it always goes in the end)
	GenPoints Points;
	// Its filler caps' radii (m; lights.json "caps"): drawn by the game, which takes them off and puts them on.
	double FuelCapR = 0.033, OilCapR = 0.018;
};

struct Power
{
	std::string GeneratorProp = "small_generator";   // the shed prop that is the small generator
	std::string GeneratorName = "small generator";
	double RatedW = 2000;      // the small generator: what it gives before it trips
	double TankL = 6;          // its tank
	double IdleLph = 0.3;      // diesel burnt an hour powering nothing
	double FullLph = 0.9;      // ... at its rated load (in between: a straight line)
	// Every kind: [0] the small one (the numbers above), then the "generators" block's (the field generator).
	std::vector<GenKind> Kinds;
	// The kind whose prop this is, or whose id (-1: none).
	int KindOfProp(const std::string& Prop) const;
	int KindById(const std::string& Id) const;
	// Kind I (the small one for any I out of range).
	const GenKind& Kind(int I) const;
	double CableCm = 2500;     // each light's lead: how far its plug reaches from the light
	int Outlets = 4;           // the generator's outlets: lights it powers at once
	int SocketOutlets = 2;     // a wall socket's (a double socket)
	double PourLps = 0.5;      // a can poured into its tank or its sump, litres a second
	double StartSeconds = 1.2; // the starter turning it over before it catches (or doesn't)
	std::string Fuel = "petrol";      // the kit kind that goes in its tank (Data/Kit/items.json)
	std::string OilKind = "engineOil"; // and in its sump
	double WarmSeconds = 180;  // running this long it is warm ...
	double CoolSeconds = 900;  // ... and stopped this long, cold again
};

// Reads the "power" block of lights.json; false (and why) if it is missing or out of range.
bool ReadPower(const DeadIronSim::Json& Root, Power& Out, std::string* Why = nullptr);

// Diesel burnt an hour powering LoadW (to its rated load; idling when 0): the small generator's, or kind K's.
double BurnLph(const Power& P, double LoadW);
double BurnLph(const GenKind& K, double LoadW);

// A generator as its host keeps it.
struct Generator
{
	double X = 0, Y = 0, Z = 0;   // cm, where it stands
	bool bRunning = false;
	double FuelL = 0;
	int Kind = 0;                 // Power::Kinds
	double OilL = 2.0;            // its sump (more than any kind's full: one made here has oil enough)
	bool bSwitchOn = true;        // its engine switch (off: it stops, and the starter does nothing)
	double Warm = 0;              // 0 cold to 1 warm
	int Tries = 0;                // presses of the start button since it last ran that didn't catch
};

// What happened to a generator in a step.
enum class EGenEvent
{
	None,
	RanDry,      // it was running and its tank emptied: it stops
	Overloaded,  // it was asked for more than its rated load: it trips and stops
	LowOil,      // its sump fell under the cut-out's level: it stops
};

// One step of a generator powering LoadW for Dt seconds: running, it burns its petrol and oil and warms up, and
// stops when dry, overloaded (more than its kind's rated load: the welder's arc trips the small one), low on
// oil or switched off; stopped, it cools.
EGenEvent Run(const Power& P, Generator& G, double LoadW, double Dt);

// Whether the start button turns it over now (and why not): its switch is on, it has oil over the cut-out's
// level, and it isn't running.
bool CanCrank(const Power& P, const Generator& G, std::string* Why = nullptr);
// Whether it can be started now: it turns over and has petrol (and why not).
bool CanStart(const Power& P, const Generator& G, std::string* Why = nullptr);
bool CanStart(const Generator& G, std::string* Why = nullptr);
// The chance a turn of the starter makes it catch: none dry; more warm; more each failed try.
double CatchChance(const Power& P, const Generator& G);
// The starter has turned it over: it catches (runs) if Roll (0 to 1) is under its chance; otherwise one more
// failed try. Returns whether it runs.
bool Crank(const Power& P, Generator& G, double Roll);

// Pours from a can holding CanL into its tank for Dt seconds; returns the litres moved (to its kind's full tank).
double Pour(const Power& P, Generator& G, double CanL, double Dt);
// The same into its sump (to its kind's full sump).
double PourOil(const Power& P, Generator& G, double CanL, double Dt);

// Where a light's plug is.
enum class EPlugAt : int
{
	Coiled = 0,      // at the light's foot, its lead wound up
	Hand = 1,        // someone holds it, paying the lead out
	Wall = 2,        // in a wall socket (Index: which)
	Generator = 3,   // in one of a generator's outlets (Index: which generator)
};
struct Plug
{
	EPlugAt At = EPlugAt::Coiled;
	int Index = -1;
};

// A double socket on a shed wall: where its face is (cm).
struct WallSocket
{
	double X = 0, Y = 0, Z = 0;
};

// A light wanting power: where it stands, what it draws, whether it is switched on, where its plug is.
struct Lamp
{
	double X = 0, Y = 0, Z = 0;
	double Watts = 0;
	bool bOn = false;
	Plug P;
};

// Whether a light's lead reaches from the light (L) to a point (To): straight, with no slack, at most CableCm.
bool Reaches(const Power& P, double LX, double LY, double LZ, double TX, double TY, double TZ);

// Whether Lights[Which]'s plug can go into a wall socket (EPlugAt::Wall, Index) or a generator (EPlugAt::Generator,
// Index) at the point To: its lead reaches it, and it has a free outlet (the light's own plug doesn't count).
// False, and why, if not.
// GenOutlets: the generator's outlets (its kind's; -1: the small one's).
bool CanPlug(const Power& P, const std::vector<Lamp>& Lights, size_t Which, EPlugAt At, int Index, double TX, double TY, double TZ,
	std::string* Why = nullptr, int GenOutlets = -1);

// Each light's power now.
struct Fed
{
	bool bPowered = false;   // it has power (it shines if switched on, and it can be switched)
	int Generator = -1;      // the generator it is plugged into (-1: none)
	bool bPulledOut = false; // its plug was further than its lead reaches: pulled out (it is coiled again)
};
// From where each plug is: a wall socket is mains; a generator's outlet has power while it runs. A plug
// whose socket or generator is out of its lead's reach (Sockets, Gens: where they are) is pulled out.
std::vector<Fed> Feed(const Power& P, const std::vector<Lamp>& Lights, const std::vector<WallSocket>& Sockets, const std::vector<Generator>& Gens);
// What each generator powers (W): the lights switched on in its outlets.
std::vector<double> Loads(const std::vector<Lamp>& Lights, const std::vector<Fed>& F, size_t Gens);
// How many plugs are in each generator's outlets.
std::vector<int> Plugged(const std::vector<Fed>& F, size_t Gens);

// A shed's walls in its level: its frame's origin and heading, and the inside box in that frame (x0, y0, x1,
// y1, cm; z from the floor to the roof). FloorX, FloorY: a place in that frame always clear to the floor (the
// middle of the players' starts), where the game finds the floor's real height.
struct ShedBox
{
	double OX = 0, OY = 0, OZ = 0, Yaw = 0;
	double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0, Floor = 0, Roof = 0;
	double FloorX = 0, FloorY = 0;
	bool Inside(double X, double Y, double Z) const;
	// A point in the shed's frame (cm) to the level's.
	void ToLevel(double LX, double LY, double LZ, double& X, double& Y, double& Z) const;
};
} // namespace DeadIronLights
