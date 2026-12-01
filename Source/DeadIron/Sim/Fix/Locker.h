// Her battery locker as it is drawn (the person, 1 Dec 2026: "make the battery locker door open and shut so
// that I can see the battery and the terminals"), plain C++17, drawn by Fix/UDIBatteryLocker.
//
// Every kind's locker is a box in her design frame (Data/Fix/works.json "locker", Dead Iron's works.ts:
// metres, x right, y up, -z forward), on one side of her. Drawn: a steel box open on its outboard face, a
// door on that face hinged along its bottom edge that drops open outward and down (a left click), and her
// pair of 12 V batteries in series (24 V) standing on its floor, long side along her, the free terminals
// (the outboard battery's plus, the inboard one's minus) toward the door so they can be seen and probed.
// The models are Blender's (Tools/fix/blender_battery_locker.py, written into Data/Tools/tools.json as
// "fitted" pieces): the box and door are made at the Ranger's size and stretched to each kind's box; the
// batteries are scaled evenly (smaller lockers hold smaller batteries) to fit with room round them.
#pragma once

#include "Vehicle/VecMath.h"

#include <string>

namespace DeadIronFix
{
using DeadIronSim::V3;

namespace LockerModel
{
// The box and door as modelled (m): across (x), up (y), along her (z). Stretched to her box.
constexpr double BoxX = 0.60, BoxY = 0.40, BoxZ = 0.60;
// The battery pair as modelled (m, origin the middle of its foot): across (with its leads down its inboard
// side and the hold-down's nuts), up to the posts' tops, along.
constexpr double PairX = 0.51, PairY = 0.264, PairZ = 0.514;
// The free posts' tops in the pair's frame (x outboard, y up, z along her, m): the outboard battery's plus
// (under its red cover) and the inboard one's minus.
constexpr double PlusX = 0.176, MinusX = -0.056, PostY = 0.264, PostZ = 0.215;
// Room left round the pair, across/along and over it (m), before it is scaled down to fit.
constexpr double Room = 0.03, Over = 0.05;
// The door: fully open (degrees from shut, down and out) and how long it takes.
constexpr double OpenDeg = 100.0, SwingTime = 0.6;
}

struct LockerLayout
{
	double Side = 1.0;       // +1 her right (the outboard face at max x), -1 her left
	double Scale = 1.0;      // the battery pair's even scale
	V3 BoxMin, BoxMax;       // her box (design frame, m)
	V3 Hinge;                // the middle of the door's hinge line: on the outboard face, at the bottom
	V3 PairFoot;             // the middle of the battery pair's foot, on the box's floor
	V3 Plus, Minus;          // the free posts' tops (design frame, m)
	V3 Terminals;            // where the hands go to them: midway between the posts, a little over them
};

// Her locker's pieces placed in her box (design frame, m).
LockerLayout LayoutOf(const V3& BoxMin, const V3& BoxMax);

// A post in the pair's frame (x outboard, y up, z along her, m) to her design frame.
V3 PairToDesign(const LockerLayout& L, const V3& InPair);

// The door's swing: how far open it is drawn (0 shut .. 1 open) a step on, toward bOpen.
double StepDoor(double Open, bool bOpen, double Dt);
// Its angle from shut (degrees), eased at both ends.
double DoorDegrees(double Open);

// What the multimeter's screen reads (set to DC volts): her batteries' volts while its probes are on her
// terminals, to a tenth ("24.6"); off them, nothing across its probes: "0.0". Drawn live on the meter in hand
// (Fix/UDIFixHands); its model had "12.6" baked into its glass until 1 Dec 2026 (the person: "the meter
// seems to show 12.6 v all the time and doesnt respond").
std::string MultimeterLcd(bool bOnTerminals, double Volts);
}
