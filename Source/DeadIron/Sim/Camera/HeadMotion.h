// How the player's head moves (Docs/Camera.md): the sums behind the camera's feel, on foot, in the cab
// and behind the truck. The quality audit (8 Dec 2026) found the camera "rigid: no head sway, no camera
// shake, fixed FOV"; the person said yes to bringing it up to the feel of a shipped game.
//
// Everything here is physical rather than drawn by hand:
//   - In the cab the head is a mass on a damped neck hung from the driver's eye point, stepped in the
//     world. It lags whatever the cab does: braking throws it forward, a bend leans it out, a bump lifts
//     and drops it, an idling engine's rock moves it a little. Nothing is keyed to the pedals.
//   - On foot the eyes rise and fall with each footfall and sway once a stride, as a person's do, eased
//     in and out with the pace; landing from a step down dips them on the same kind of spring.
//   - The engine's and the road's buzz are scales for Unreal's camera shakes (Game/DICameraFeel), by the
//     engine's revs against its idle and cylinders, and by how fast the springs are working.
//
// Every step gives the same motion whatever the frame rate (the lesson of Docs/Smooth.md): the springs
// are sub-stepped at no more than 1/240 s, with the anchor moved evenly through the frame.
//
// Plain C++17, no Unreal types: SimTest/Camera checks it; Game/DICharacter, Vehicle/DITruck and
// Game/DICameraFeel use it. Frame: x forward, y right, z up, metres (the caller turns its own axes).
#pragma once

#include "Vehicle/VecMath.h"

namespace DeadIronCamera
{
using DeadIronSim::V3;

struct HeadTune
{
	// --- The cab: the head on its neck (seated, braced on the wheel) ---
	double NeckHz = 1.5;          // fore-aft and side to side, natural frequency
	double NeckUpHz = 2.6;        // up and down (the spine and the seat are stiffer)
	double NeckDamping = 0.5;     // share of critical
	double MostFore = 0.08, MostSide = 0.07, MostUp = 0.05;   // m: how far the head goes before the belt and the neck stop it
	double NodPerMetre = 18.0;    // deg of pitch down per m the head is thrown forward
	double LeanPerMetre = 22.0;   // deg of roll per m it is thrown sideways (the head tips with it)

	// --- On foot ---
	double WalkBob = 0.016;       // m: the eyes' rise and fall at a walk (4.5 m/s, the game's walk)
	double RunBob = 0.030;        // m: at a run (7 m/s)
	double SwayShare = 0.55;      // side to side, a share of the rise and fall
	double RollDeg = 0.45;        // deg at a walk, once a stride
	double StepsAtWalk = 2.0;     // footfalls a second at the walk
	double StepsAtRun = 2.8;      // and at the run
	double WalkSpeed = 4.5, RunSpeed = 7.0;   // m/s (ADICharacter's)
	double EaseRate = 6.0;        // 1/s: how quickly the bob comes in and fades with the pace
	double LandHz = 3.5, LandDamping = 0.55;   // the knees taking a landing
	double LandGain = 0.020;      // s: about how deep the dip goes (m) per m/s of fall
	double MostDip = 0.12;        // m
	double CrouchRate = 12.0;     // 1/s: the eyes easing down or up into a crouch rather than jumping
	double RunFov = 4.0;          // deg wider at a run

	// --- Behind the truck ---
	double ChaseFovAtSpeed = 6.0;      // deg wider at ChaseFastSpeed
	double ChaseReachAtSpeed = 0.12;   // share further back at ChaseFastSpeed
	double ChaseFastSpeed = 25.0;      // m/s
	double ChaseEaseRate = 2.0;        // 1/s

	// --- The shakes ---
	double RoadFull = 0.5;        // m/s of mean spring travel speed that is full road buzz
	double RoadAttack = 12.0, RoadRelease = 3.0;   // 1/s
};

const HeadTune& DefaultTune();

// Steps a value toward a target at Rate (1/s), exactly for any frame (1 - e^-Rate*Dt of the gap).
double EaseTo(double Value, double Target, double Rate, double Dt);

// A mass on a damped spring along each axis of a frame that moves (the head on its neck).
class CabHead
{
public:
	void Reset();
	// Anchor: the eye point in the world this frame (m). Fwd, Right, Up: the cab's axes in the world
	// (unit). Dt: the frame (s).
	void Step(const V3& Anchor, const V3& Fwd, const V3& Right, const V3& Up, double Dt, const HeadTune& T = DefaultTune());
	// Where the head is from the eye point, in the cab's frame (x forward, y right, z up, m), held inside
	// the neck's reach (softly, so it never stops dead).
	V3 Offset() const { return Shown; }
	double NodDeg(const HeadTune& T = DefaultTune()) const;    // + looks down
	double LeanDeg(const HeadTune& T = DefaultTune()) const;   // + rolls to the right
	bool IsSet() const { return bSet; }

private:
	bool bSet = false;
	V3 Head, HeadVel, LastAnchor;
	V3 Shown;
};

// The eyes walking: one footfall each half turn of Phase (rad).
class WalkBob
{
public:
	// Speed: across the ground (m/s). bGround: feet on it. Dt: the frame (s).
	void Step(double Speed, bool bGround, double Dt, const HeadTune& T = DefaultTune());
	// A landing at DownSpeed (m/s, falling): the knees dip.
	void Land(double DownSpeed, const HeadTune& T = DefaultTune());
	// The crouch moved the eyes by Jump (m, + up) in one go: start there and ease back to nothing.
	void Crouched(double Jump) { CrouchOffset -= Jump; }
	V3 Offset(const HeadTune& T = DefaultTune()) const;   // m, x forward, y right, z up
	double RollDeg(const HeadTune& T = DefaultTune()) const;
	double FovAdd(const HeadTune& T = DefaultTune()) const;
	double GetPhase() const { return Phase; }
	double GetAmount() const { return Amount; }
	double GetDip() const { return Dip; }

private:
	double Phase = 0.0, Amount = 0.0, RunShare = 0.0;
	double Dip = 0.0, DipVel = 0.0;
	double CrouchOffset = 0.0;
};

// The chase camera's extra reach and width with her speed, eased.
struct ChaseFeel
{
	double Share = 0.0;   // 0 standing .. 1 at ChaseFastSpeed
	void Step(double Speed, double Dt, const HeadTune& T = DefaultTune());
	double FovAdd(const HeadTune& T = DefaultTune()) const { return Share * T.ChaseFovAtSpeed; }
	double ReachScale(const HeadTune& T = DefaultTune()) const { return 1.0 + Share * T.ChaseReachAtSpeed; }
};

// How hard the engine shakes the cab, 0 .. 1, by its revs: strongest cranking and at a lumpy idle (fewer
// cylinders shake more, a diesel more than a petrol), easing as the revs rise, a little more near the top.
double EngineShake(double Rpm, double IdleRpm, double MaxRpm, int Cylinders, bool bPetrol, bool bRunning, bool bCranking);

// The road's buzz, 0 .. 1, from how fast the springs are working (each wheel's length now and before).
struct RoadBuzz
{
	double Level = 0.0;
	void Step(double MeanSpringSpeed, double Dt, const HeadTune& T = DefaultTune());
};

// A one-off jolt's shake scale for the truck's events (a clunk, a knock, the winch slipping, a start).
double EventJolt(unsigned Events);

} // namespace DeadIronCamera
