// The portable work lights, plain C++ (Docs/Lights.md): what each kind is (Data/Lights/lights.json), where
// they start in each shed (Data/Lights/placed.json, written by Tools/lights/make_spots.py), the 60 fps
// budget they must keep, and the rules of pushing, sliding and tilting one. The Unreal side is
// Source/DeadIron/Lights (ADIWorkLight, UDIWorkLightHands, UDIWorkLightSubsystem); SimTest/Lights tests this.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "Lights/Power.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLights
{
struct Kind
{
	std::string Id, Name, About;
	double Lumens = 0, TemperatureK = 5000, InnerCone = 30, OuterCone = 55;
	double RadiusCm = 1000, SourceRadiusCm = 5, SourceLengthCm = 0;
	bool bShadows = true;
	double TiltMin = -60, TiltMax = 30, TiltStart = 0, TiltStep = 5;   // degrees, beam level at 0, up +
	double HoldCm = 90, SlideMinCm = 90, SlideMaxCm = 90;              // cm in front of whoever pushes it
	bool bUnderTrucks = false;
	double HeightCm = 0;
	double Watts = 0;   // what it draws from the shed's sockets or a generator (Lights/Power.h)

	bool Slides() const { return SlideMaxCm > SlideMinCm + 0.5; }
};

struct Table
{
	std::vector<Kind> Kinds;
	const Kind* Find(const std::string& Id) const;
};

// Reads {"kinds": {"<id>": {...}}}; false (and why) if it isn't that shape or a kind is out of range.
bool ReadTable(const DeadIronSim::Json& J, Table& Out, std::string* Why = nullptr);

// The 60 fps budget: what's wrong with the table (empty when it keeps it). Each shadow-casting movable
// light costs a shadow pass over what it reaches, so: at most MostShadowed of them, none reaching
// further than MostRadiusCm, none brighter than MostLumens (brighter would also blow the shed's
// exposure out, the 0.2.0 white-out).
constexpr int MostShadowed = 3;
constexpr double MostRadiusCm = 2000.0;
constexpr double MostLumens = 12000.0;
std::vector<std::string> Budget(const Table& T);

// A place on the floor: x, y (cm), facing yaw (degrees).
struct Pose
{
	double X = 0, Y = 0, Yaw = 0;
};

// Where a light pushed by someone at Pusher wants to be: Reach cm in front of them, facing their way.
Pose HeldAt(const Pose& Pusher, double Reach);
// One step of following: from Now towards Want over Dt seconds (it rolls after you, a few tenths of a
// second behind, and turns the short way round).
Pose Follow(const Pose& Now, const Pose& Want, double Dt);
// The head's tilt after Notches of the mouse wheel (up positive), kept to the kind's range.
double Tilt(const Kind& K, double Now, int Notches);
// How far out a sliding light goes after Notches (20 cm each), kept to its range.
constexpr double SlideStepCm = 20.0;
double Slide(const Kind& K, double Now, int Notches);
// Whether a light of this kind fits under a truck whose lowest point over it is ClearanceCm off the
// ground (with 2 cm to spare).
bool FitsUnder(const Kind& K, double ClearanceCm);
// A tap of Interact switches a light; holding it this long takes hold to push it.
constexpr double HoldSeconds = 0.35;
// Whether a left click on a light switches it (else it picks it up). Only on its lamp head, only with power
// to switch, and never on a light that is all lamp (the under light, which goes under trucks): 0.7.1's under light
// couldn't be picked up, every click on it trying to switch it and saying it had no power (the person,
// 2026-12-01: "this light need to be able to be picked up").
bool ClickSwitches(const Kind& K, bool bPower, bool bOnHead);

// Where the lights start, per level (its package path, "/Game/Maps/Yard"), in the level's frame.
struct Spot
{
	std::string Kind;
	double X = 0, Y = 0, Z = 0, Yaw = 0;   // cm, degrees; Z is the floor's height there
};
// A double socket on a shed's wall, in the level's frame: its face's middle (cm), and Yaw, the way its face
// looks (degrees: into the shed).
struct SocketSpot
{
	double X = 0, Y = 0, Z = 0, Yaw = 0;
};
struct Placed
{
	std::map<std::string, std::vector<Spot>> Maps;
	// Each level's shed walls, and the double sockets on them (the lights plug in there).
	std::map<std::string, ShedBox> Sheds;
	std::map<std::string, std::vector<SocketSpot>> Sockets;
	const std::vector<Spot>* Of(const std::string& Map) const;
	const ShedBox* ShedOf(const std::string& Map) const;
	const std::vector<SocketSpot>* SocketsOf(const std::string& Map) const;
};
bool ReadPlaced(const DeadIronSim::Json& J, Placed& Out, std::string* Why = nullptr);
} // namespace DeadIronLights
