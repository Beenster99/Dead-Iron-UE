// Smooth driving on screen (Docs/Smooth.md): the sums that keep a truck and the camera following her
// moving evenly from frame to frame, whatever the frame rate, while her sim steps at its own fixed 60 Hz.
//
// The person (1 Dec 2026, 0.7.1): "the fps stays solid but when I am driving it feels like its
// stuttering, more noticeable at higher speeds". Steady fps but uneven motion is judder: something
// on screen moved by an amount that followed the frame's length rather than the time that passed.
// Every piece here moves a thing by what the time asks, exactly, so a short frame and a long one each
// show her where she really is.
//
// Plain C++17, no Unreal types: SimTest/Smooth checks it, and Vehicle/ and Vehicle/DISmoothTest use it.
#pragma once

#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSmooth
{
using DeadIronSim::V3;

// The fixed tick against the frames: how many ticks this frame steps, and how far into the next one
// the frame is drawn (Alpha, 0..1: her pose drawn between her last two ticks by it).
struct TickClock
{
	double Accum = 0.0;   // s of game time not yet stepped
	// A frame of FrameDt s: the ticks (of TickDt s) to step now, at most MostTicks (a long hitch is let
	// go rather than caught up, so a slow frame never snowballs); a frame over Longest s counts as Longest.
	int Advance(double FrameDt, double TickDt, int MostTicks, double Longest = 0.25);
	double Alpha(double TickDt) const;
};

// The chase camera's lag behind her (it trails as she pulls away and catches up as she slows): a
// first-order follow at Rate (1/s), worked out exactly for a target that moved steadily over the frame.
// Unreal's spring arm lag (FMath::VInterpTo) moves a share Rate*Dt of the gap each frame, which leaves
// the camera trailing her by Speed/Rate - Speed*Dt: one frame's travel that changes with every frame's
// length, so at speed she shook in front of it. This trails her by Speed/Rate whatever the frames.
struct ChaseLag
{
	bool bSet = false;
	V3 At;        // the camera's pivot now
	V3 Target;    // where she was last frame
	// Her pivot this frame, Dt s on: the camera's pivot. A jump over Snap (m, or units in use) is a move
	// (got in, righted, ordered): it goes straight there.
	V3 Step(const V3& Now, double Dt, double Rate, double Snap);
	void Reset(const V3& Now) { bSet = true; At = Target = Now; }
};

// Unreal's FMath::VInterpTo, as the spring arm's lag used it (kept for SimTest's before-and-after).
V3 VInterpTo(const V3& Current, const V3& Target, double Dt, double Speed);

// ---- judging a run of frames (SimTest and the in-game check, Vehicle/DISmoothTest) ----
struct Frame
{
	double Dt = 0.0;   // s: the game time this frame moved on by
	V3 Truck;          // her drawn place (world)
	V3 InView;         // her drawn place as the camera saw it (the camera's own frame)
};

struct Judgement
{
	int Frames = 0;
	double StepErrMax = 0.0;   // the worst frame's |her move - Velocity*Dt| (how far off even motion)
	double ViewJumpMax = 0.0;  // the worst frame's move of her in the camera's view
	double ViewJumpRms = 0.0;
	double DtMin = 0.0, DtMax = 0.0, DtMean = 0.0;
};

// Frames of her going steadily at Velocity (units/s): skips the first.
Judgement Judge(const std::vector<Frame>& Frames, const V3& Velocity);
} // namespace DeadIronSmooth
