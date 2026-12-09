// A part held up to work on (the person, 1 Dec 2026, with a clip of a restoration game: "can you create this
// sort of experience for sandblasting, priming and painting? ... We should be able to do this from anywhere
// in the shed"). Carry a part, take out the sandblaster, primer gun or spray gun, and the part comes up in
// front of you at eye level; hold the right mouse and move the mouse to turn it any way, so every face
// can be got at; the mouse wheel brings it nearer or further.
//
// The maths of where it is held, in the holder's own frame (Unreal's: +x ahead, +y right, +z up; cm),
// plain C++17 so it is tested in SimTest/Workshop. The Unreal side (Workshop/DIWorkshopHands) puts the
// part there on every machine.
#pragma once

#include <algorithm>
#include <cmath>

#include "Vehicle/VecMath.h"

namespace DeadIronWorkshop
{
using DeadIronSim::Quat;
using DeadIronSim::V3;

namespace HoldPose
{
constexpr double Pi = 3.14159265358979323846;
// (0.11.0, the person: "I could not move the object far away from me to spray". It went out to 1.5 m; now
// 2.4 m, the blaster and guns reaching 2.8 m; the wheel moves it twice as far a notch.)
constexpr double MinDist = 55.0;     // cm from the eye to the part's middle, at the least
constexpr double MaxDist = 240.0;    // and at the most (inside the blaster's and guns' reach)
constexpr double Gap = 38.0;         // its near face this far in front of the eye
constexpr double Below = 10.0;       // its middle this far under the eye, so it sits just under the line of sight
constexpr double WheelStep = 15.0;   // a notch of the mouse wheel, nearer or further
// Turning it (0.13.0, the person: "The spinning of the object ... needs to be quicker"): twice as fast as 0.13.0's.
constexpr double KeyTurn = 240.0;    // degrees a second an arrow key turns it (was 120)
constexpr double MouseTurn = 0.7;    // degrees a count of the mouse, the right mouse held (was 0.35)
constexpr double MouseTurnMost = 50.0;   // the most a frame's mouse turns it (degrees; was 25)
constexpr double StickTurn = 320.0;  // degrees a second, the pad's right stick at full (was 160)
constexpr double MaxPitch = 360.0;   // (no limit: it turns right over)

// How far off it is held to start with: its near face a short way in front of the eye, a big part further.
inline double DistFor(const V3& Size)
{
	const double Radius = 0.5 * Size.Length();
	return DeadIronSim::Clamp(Radius + Gap, MinDist, MaxDist);
}

// Which way up it comes: its broadest face towards you (its thinnest side along +x, away from you), so a
// door or a bonnet lying flat comes up like a page held to read.
inline Quat StartTurn(const V3& Size)
{
	if (Size.x <= Size.y && Size.x <= Size.z) return Quat();
	if (Size.y <= Size.z) return Quat::FromAxisAngle(V3(0, 0, 1), Pi / 2.0);   // y to x
	return Quat::FromAxisAngle(V3(0, 1, 0), Pi / 2.0);                        // z to x
}

// Turned by Yaw about the up (the mouse across) and Pitch about the right (the mouse up and down), both
// in degrees and about the holder's own axes, so it turns the way the mouse goes however it is turned now.
inline Quat Turned(const Quat& Q, double YawDeg, double PitchDeg)
{
	const Quat Yaw = Quat::FromAxisAngle(V3(0, 0, 1), YawDeg * Pi / 180.0);
	const Quat Pitch = Quat::FromAxisAngle(V3(0, 1, 0), PitchDeg * Pi / 180.0);
	return Quat::Mul(Quat::Mul(Yaw, Pitch), Q).Normalized();
}

// The wheel: a notch nearer (-1) or further (+1), kept within reach.
inline double Nearer(double Dist, int Notches) { return DeadIronSim::Clamp(Dist + WheelStep * Notches, MinDist, MaxDist); }

// Which way the hold faces (a yaw, degrees, in the world): where you faced when you held it up. Looking about
// moves the aim over the part, not the part with it; turn further than Slack either way and it comes round
// with you (you have turned to face somewhere else).
constexpr double Slack = 40.0;
inline double DragYaw(double HoldYaw, double ViewYaw, double InSlack = Slack)
{
	double D = std::fmod(ViewYaw - HoldYaw, 360.0);
	if (D > 180.0) D -= 360.0;
	if (D < -180.0) D += 360.0;
	if (D > InSlack) return HoldYaw + (D - InSlack);
	if (D < -InSlack) return HoldYaw + (D + InSlack);
	return HoldYaw;
}

// Where the held point is (the part's box middle goes there): ahead at Dist, just under the eye (EyeZ: the
// eye's height over the holder's origin).
inline V3 HeldAt(double Dist, double EyeZ) { return V3(Dist, 0.0, EyeZ - Below); }

// Where the part's own origin goes, so that its box middle (Mid, in its own frame) is at the held point
// with it turned Turn.
inline V3 OriginFor(const V3& Mid, const Quat& Turn, double Dist, double EyeZ) { return HeldAt(Dist, EyeZ) - Mid.Rotated(Turn); }

// Framed close while it is held up (the clip's: the part filling the view, the shed soft behind it):
// the view narrows a little and focuses on the part, a shallow depth of field blurring what is beyond.
// Eased in and out over a third of a second. W 0 .. 1 how far in.
constexpr double FrameFovScale = 0.78;   // 90 degrees to 70
constexpr double FrameFstop = 2.0;       // shallow: the part sharp, the bays behind it soft
constexpr double FrameEase = 3.0;        // W a second
inline double FrameFov(double BaseFov, double W) { return BaseFov * (1.0 + (FrameFovScale - 1.0) * DeadIronSim::Clamp(W, 0.0, 1.0)); }
// The focus: the part's near face, a little in from its middle (the eye to its middle is Dist).
inline double FocusAt(double Dist) { return std::fmax(Gap, Dist - 6.0); }

// The work cursor (the clip's: the view stays on the part and the mouse moves the spray over it, the
// person, 2 Dec 2026, after build 21's pictures wandered off the wing onto the floor and the wall). Held up
// with a gun in hand, the mouse moves a reticle about the screen instead of turning the view; the jet goes
// where it points. Pushed past the screen's edge, what goes past turns the view (and, turned far enough,
// the part with it: DragYaw), so you can still look round. Yaw and Pitch are degrees off the view's middle.
constexpr double CursorRate = 0.12;    // degrees a count of the mouse
constexpr double CursorStick = 70.0;   // degrees a second, the pad's right stick at full
constexpr double CursorEdge = 0.8;     // as far as this share of the way to the screen's edge
constexpr double SettleRate = 8.0;     // the view eased onto the part when it comes up (a second's worth)
constexpr double SettleFor = 0.6;      // s

// How far off the middle the cursor goes, from the view's horizontal field of view (degrees) and the
// screen's aspect (width over height).
inline void CursorLimits(double HFovDeg, double Aspect, double& OutYaw, double& OutPitch)
{
	const double T = std::tan(DeadIronSim::Clamp(HFovDeg, 10.0, 170.0) * 0.5 * Pi / 180.0);
	OutYaw = std::atan(T * CursorEdge) * 180.0 / Pi;
	OutPitch = std::atan(T / std::fmax(Aspect, 0.2) * CursorEdge) * 180.0 / Pi;
}

// Moved by DYaw and DPitch and kept within the limits; what went past them comes back in OverYaw and
// OverPitch, for the view to turn by.
inline void MoveCursor(double& Yaw, double& Pitch, double DYaw, double DPitch, double LimYaw, double LimPitch, double& OverYaw, double& OverPitch)
{
	const double Y = Yaw + DYaw, P = Pitch + DPitch;
	Yaw = DeadIronSim::Clamp(Y, -LimYaw, LimYaw);
	Pitch = DeadIronSim::Clamp(P, -LimPitch, LimPitch);
	OverYaw = Y - Yaw;
	OverPitch = P - Pitch;
}

// The view's pitch onto the held part's middle (Below the eye, Dist ahead): where the view settles.
inline double ViewPitch(double Dist) { return -std::atan2(Below, std::fmax(Dist, 1.0)) * 180.0 / Pi; }

// The gun in hand while framed: nudged down and right, out of the middle of the view (build 21's blaster
// filled a quarter of the screen), in the view's own frame (cm: +x ahead, +y right, +z up), and turned
// this share of the cursor's way, so it points where the jet goes.
constexpr double GunAside = 7.0, GunDown = 7.0, GunBack = -3.0;
constexpr double GunFollow = 0.8;
// With nothing found under the reticle (another player's machine), the jet from the nozzle aims at the point this
// far along the look (cm): its middle's distance for a part held up, else a working arm's length.
constexpr double Converge = 150.0;
} // namespace HoldPose
} // namespace DeadIronWorkshop
