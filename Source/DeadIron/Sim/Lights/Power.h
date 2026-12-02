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
// to the light. The generator (the shed's portable_generator, bought as the "generator" upgrade) is started
// and stopped by hand, burns diesel from its tank faster the more it powers, stops when the tank runs dry
// or it is overloaded, and is filled from a jerry can. The numbers are Data/Lights/lights.json's "power"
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
struct GenKind
{
	std::string Id;            // "small", "field"
	std::string Prop;          // the shed prop that is one ("" for one made at run time: a trailer fit-out's)
	std::string Name;          // what the prompt calls it
	double RatedW = 2000;      // what it gives before it trips
	double TankL = 6;          // its tank
	double IdleLph = 0.3;      // diesel burnt an hour powering nothing
	double FullLph = 0.9;      // ... at its rated load (in between: a straight line)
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
	double PourLps = 0.5;      // a jerry can poured into its tank, litres a second
	double StartSeconds = 1.2; // pulling it over until it runs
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
};

// What happened to a generator in a step.
enum class EGenEvent
{
	None,
	RanDry,      // it was running and its tank emptied: it stops
	Overloaded,  // it was asked for more than its rated load: it trips and stops
};

// One step of a running generator powering LoadW for Dt seconds: burns its fuel, stops it when dry or overloaded
// (more than its kind's rated load: the welder's arc trips the small one).
EGenEvent Run(const Power& P, Generator& G, double LoadW, double Dt);

// Whether it can be started now (and why not).
bool CanStart(const Generator& G, std::string* Why = nullptr);

// Pours from a can holding CanL into its tank for Dt seconds; returns the litres moved (to its kind's full tank).
double Pour(const Power& P, Generator& G, double CanL, double Dt);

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
bool CanPlug(const Power& P, const std::vector<Lamp>& Lights, size_t Which, EPlugAt At, int Index, double TX, double TY, double TZ,
	std::string* Why = nullptr);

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
