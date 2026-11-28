// The blast room and the paint room, the two rooms joined to the shed (Docs/Rooms.md), plain C++17:
// where a part can hang in them (a taut wire on S-hooks across the room, a rail of hooks on the back
// wall), the air in them (the blast room fills with grit dust while you blast, the paint room's
// extraction fan pulls the overspray out), and how a job done in a room comes out.
//
// The rooms' models and their hooks are made by Tools/rooms/make_rooms.py, which writes the hooks and
// boxes into Data/Rooms/rooms.json in each room model's own frame (Unreal cm, from the prop's origin):
// what's read here. The Unreal side (Source/DeadIron/Rooms) finds each room by its prop's tag and puts
// these in the world with that prop's transform.
//
// How a job's coverage is scored is the workshop's (Sim/Workshop Coverage and Finish); the rooms only
// set the booth (no dust in the wet paint) and refuse what doesn't belong (grit in the paint room).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"
#include "Workshop/Finish.h"

namespace DeadIronRooms
{
using DeadIronSim::V3;

enum class ERoom : uint8_t { None, Blast, Paint };
enum class EHook : uint8_t { Wire, Wall };

struct Tuning
{
	double WireKg = 45;           // one S-hook on the wire
	double WireLoadKg = 160;      // the whole wire, all its hooks
	double WallKg = 30;           // one wall hook
	double Gap = 4;               // cm kept between two hung parts
	double Reach = 230;           // cm from the eye a hook can be used
	double HookWidth = 14;        // cm either side of the line of sight a hook is picked
	// The air: dust from blasting, overspray from spraying (0 clear .. 1 thick).
	double DustPerJet = 0.045;    // a second of one blaster in the blast room
	double DustSettle = 0.018;    // a second, with nobody blasting (the extractor's slow)
	double MistPerJet = 0.06;     // a second of one spray gun in the paint room
	double MistClear = 0.16;      // a second: the paint room's extraction fan
	double MistOpen = 0.025;      // a second: overspray in the open shed, or the blast room
	// Paint in dusty air: grit lands in the wet coat.
	double DirtyAir = 0.15;       // dust above this spoils a coat
	double DirtyLoss = 0.18;      // most it takes off the coat's score (at thick dust)
};

struct Hook
{
	EHook Kind = EHook::Wire;
	V3 At;                        // where a part's top hangs from (cm, the room's frame)
	V3 Out = V3(0, -1, 0);        // the way a part hung here faces (wall hooks: out of the wall)
	double MaxKg = 45;
};

struct Box
{
	V3 Lo, Hi;
	bool Has(const V3& P) const { return P.x >= Lo.x && P.x <= Hi.x && P.y >= Lo.y && P.y <= Hi.y && P.z >= Lo.z && P.z <= Hi.z; }
};

// One room as Data/Rooms/rooms.json says: its kind, its inside, its doorway and its hooks.
struct Room
{
	std::string Id;               // the prop's id (room_blast, room_paint)
	ERoom Kind = ERoom::None;
	Box Inside;
	Box Door;
	std::vector<Hook> Hooks;
	V3 Lamp;                      // where its light hangs
};

// Reads rooms.json (its text). Empty if it doesn't read.
std::vector<Room> ReadRooms(const std::string& Json, std::string* OutError = nullptr);
const char* RoomName(ERoom R);

// What hangs on a room's hooks: for each hook, the part on it (an id, or -1) and its half width
// along the wire (cm) and mass (kg). The host keeps one of these per room.
class Hangers
{
public:
	explicit Hangers(const Room& R, const Tuning& T = Tuning());
	int Count() const { return int(On.size()); }
	const Hook& HookAt(int I) const { return Of.Hooks[size_t(I)]; }
	int Occupant(int I) const { return I >= 0 && I < Count() ? On[size_t(I)] : -1; }
	// The hook nearest the line from Eye along unit Dir (room frame), within reach and its width:
	// -1 if none. bFree: only empty ones.
	int Nearest(const V3& Eye, const V3& Dir, bool bFree) const;
	// "" or why a part (Mass kg, HalfWidth cm along the hook's row) can't go on hook I: taken, too
	// heavy for the hook or the wire, or too close to what hangs next to it.
	std::string Refusal(int I, double Mass, double HalfWidth, const std::string& What) const;
	bool Hang(int I, int Part, double Mass, double HalfWidth);
	// Off whichever hook it's on; false if it wasn't on one.
	bool Unhang(int Part);
	int HookOf(int Part) const;
	double WireLoad() const;
	// How far the wire sags at its middle now (cm): taut, a little more under load.
	double Sag() const;

private:
	Room Of;
	Tuning T;
	std::vector<int> On;
	std::vector<double> Kg, Half;
};

// The air in a room, stepped on every machine from who's working in it (the host's is the one that
// counts for a coat; each machine draws its own).
struct Air
{
	double Dust = 0;              // grit dust in the air
	double Mist = 0;              // paint overspray
	void Step(double Dt, ERoom Kind, int Blasting, int Spraying, const Tuning& T = Tuning());
	// How thick the haze is to look through, 0 .. 1.
	double Haze() const { return std::fmin(1.0, Dust + Mist * 0.6); }
};

// Whether a job belongs in a room: "" or why not (grit in the paint room).
std::string Check(ERoom Room, DeadIronWorkshop::EAct Act);
// A job done in a room, as it comes out: in its own room it's a booth's (no dust in the wet coat);
// a coat sprayed in dusty air loses some of its score. Returns a few words on the room's part in it
// ("in the paint booth", "grit in the wet paint"), or "".
std::string Adjust(ERoom Room, const Air& InAir, DeadIronWorkshop::Job& J, const Tuning& T = Tuning());

// How a part hangs from a hook, from its bounds in its own frame (cm): which local axis is thinnest
// (it faces out, across the wire or off the wall), which goes up, and the point on top that the hook
// takes (the middle of its top face). A part with a lifting eye hangs by that instead (the caller's).
struct HangPose
{
	int Thin = 1, Up = 2, Along = 0;   // local axes 0 x, 1 y, 2 z
	V3 Top;                            // local point at the hook
	double HalfAlong = 0;              // half its width along the hook's row
	double Drop = 0;                   // how far it hangs below the hook (its height)
};
HangPose PoseOf(const V3& Lo, const V3& Hi);
} // namespace DeadIronRooms
