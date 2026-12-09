// How the player's head moves (HeadMotion.h, Docs/Camera.md).
#include "Camera/HeadMotion.h"

#include <algorithm>
#include <cmath>

namespace DeadIronCamera
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double LongestSub = 1.0 / 240.0;   // s: the springs' longest sub-step
constexpr double LongestFrame = 0.25;        // s: a hitch longer than this is let go, not caught up
constexpr double JumpReset = 5.0;            // m: a move further than this in a frame is a teleport (righted, fetched)

double Clamp(double V, double Lo, double Hi) { return std::min(std::max(V, Lo), Hi); }
double Lerp(double A, double B, double S) { return A + (B - A) * S; }
// Held softly inside +-Most: nearly 1:1 when small, never past Most.
double Soft(double V, double Most) { return Most > 0.0 ? Most * std::tanh(V / Most) : 0.0; }
} // namespace

const HeadTune& DefaultTune()
{
	static const HeadTune T;
	return T;
}

double EaseTo(double Value, double Target, double Rate, double Dt)
{
	if (Dt <= 0.0) return Value;
	return Target + (Value - Target) * std::exp(-Rate * Dt);
}

// ---- the cab ----

void CabHead::Reset()
{
	bSet = false;
	Head = HeadVel = LastAnchor = Shown = V3();
}

void CabHead::Step(const V3& Anchor, const V3& Fwd, const V3& Right, const V3& Up, double Dt, const HeadTune& T)
{
	if (!bSet || Dt > LongestFrame || (Anchor - LastAnchor).Length() > JumpReset)
	{
		// (First frame, a hitch or a teleport: the head where the eyes are, moving with them.)
		const bool bHadOne = bSet && Dt > 0.0 && Dt <= LongestFrame;
		Head = Anchor;
		HeadVel = bHadOne ? (Anchor - LastAnchor) * (1.0 / Dt) : V3();
		LastAnchor = Anchor;
		Shown = V3();
		bSet = true;
		return;
	}
	if (Dt <= 0.0) return;
	const V3 AnchorVel = (Anchor - LastAnchor) * (1.0 / Dt);
	const int N = std::max(1, int(std::ceil(Dt / LongestSub)));
	const double H = Dt / N;
	const double Wf = 2.0 * Pi * T.NeckHz, Wu = 2.0 * Pi * T.NeckUpHz;
	const V3 Axes[3] = {Fwd, Right, Up};
	const double W[3] = {Wf, Wf, Wu};
	for (int i = 0; i < N; i++)
	{
		// The anchor moved evenly through the frame (the frame's own path is all there is to go on).
		const V3 A = LastAnchor + (Anchor - LastAnchor) * (double(i + 1) / N);
		const V3 R = Head - A, RV = HeadVel - AnchorVel;
		V3 Acc;
		for (int k = 0; k < 3; k++)
			Acc.AddScaled(Axes[k], -W[k] * W[k] * R.Dot(Axes[k]) - 2.0 * T.NeckDamping * W[k] * RV.Dot(Axes[k]));
		HeadVel.AddScaled(Acc, H);
		Head.AddScaled(HeadVel, H);
	}
	LastAnchor = Anchor;

	// Never far past the neck's reach (a crash would otherwise leave it hanging out of the cab).
	const double Most[3] = {T.MostFore, T.MostSide, T.MostUp};
	V3 R = Head - Anchor;
	double L[3] = {R.Dot(Fwd), R.Dot(Right), R.Dot(Up)};
	for (int k = 0; k < 3; k++)
	{
		const double Hard = 3.0 * Most[k];
		if (std::abs(L[k]) > Hard)
		{
			const double Back = L[k] - Clamp(L[k], -Hard, Hard);
			Head.AddScaled(Axes[k], -Back);
			const double Out = (HeadVel - AnchorVel).Dot(Axes[k]);
			if (Out * L[k] > 0.0) HeadVel.AddScaled(Axes[k], -Out);
			L[k] -= Back;
		}
	}
	Shown = V3(Soft(L[0], Most[0]), Soft(L[1], Most[1]), Soft(L[2], Most[2]));
}

double CabHead::NodDeg(const HeadTune& T) const { return Shown.x * T.NodPerMetre; }
double CabHead::LeanDeg(const HeadTune& T) const { return Shown.y * T.LeanPerMetre; }

// ---- on foot ----

void WalkBob::Step(double Speed, bool bGround, double Dt, const HeadTune& T)
{
	if (Dt <= 0.0) return;
	Dt = std::min(Dt, LongestFrame);
	Speed = std::max(0.0, Speed);
	const double Walking = bGround ? Clamp((Speed - 0.3) / std::max(0.1, T.WalkSpeed - 0.3), 0.0, 1.0) : 0.0;
	const double Running = bGround ? Clamp((Speed - T.WalkSpeed) / std::max(0.1, T.RunSpeed - T.WalkSpeed), 0.0, 1.0) : 0.0;
	Amount = EaseTo(Amount, Walking, T.EaseRate, Dt);
	RunShare = EaseTo(RunShare, Running, T.EaseRate, Dt);
	// Footfalls: slower when creeping, quicker at a run; one each half turn of the phase.
	if (bGround && Speed > 0.1)
	{
		const double Pace = Clamp(std::sqrt(Speed / std::max(0.1, T.WalkSpeed)), 0.55, 1.0);
		const double Steps = Lerp(T.StepsAtWalk, T.StepsAtRun, RunShare) * Pace;
		Phase = std::fmod(Phase + Pi * Steps * Dt, 2.0 * Pi);
	}
	// The knees' spring after a landing.
	const int N = std::max(1, int(std::ceil(Dt / LongestSub)));
	const double H = Dt / N, Wl = 2.0 * Pi * T.LandHz;
	for (int i = 0; i < N; i++)
	{
		DipVel += (-Wl * Wl * Dip - 2.0 * T.LandDamping * Wl * DipVel) * H;
		Dip += DipVel * H;
	}
	Dip = Clamp(Dip, -T.MostDip, T.MostDip);
	CrouchOffset = EaseTo(CrouchOffset, 0.0, T.CrouchRate, Dt);
}

void WalkBob::Land(double DownSpeed, const HeadTune& T)
{
	if (DownSpeed <= 0.5) return;   // (a step off a kerb is taken without a dip)
	DipVel -= std::min(DownSpeed, 10.0) * T.LandGain * 2.0 * Pi * T.LandHz;
}

V3 WalkBob::Offset(const HeadTune& T) const
{
	const double Amp = Lerp(T.WalkBob, T.RunBob, RunShare) * Amount;
	// Lowest as a foot comes down (Phase 0, Pi), highest over the standing leg; a sway each stride.
	const double Up = -0.5 * Amp * std::cos(2.0 * Phase);
	const double Side = Amp * T.SwayShare * std::sin(Phase);
	return V3(0.0, Side, Up + Dip + CrouchOffset);
}

double WalkBob::RollDeg(const HeadTune& T) const { return T.RollDeg * Amount * (1.0 + 0.5 * RunShare) * std::sin(Phase); }
double WalkBob::FovAdd(const HeadTune& T) const { return T.RunFov * RunShare * Amount; }

// ---- behind the truck ----

void ChaseFeel::Step(double Speed, double Dt, const HeadTune& T)
{
	const double Want = Clamp(std::abs(Speed) / std::max(1.0, T.ChaseFastSpeed), 0.0, 1.0);
	Share = EaseTo(Share, Want, T.ChaseEaseRate, std::min(Dt, LongestFrame));
}

// ---- the shakes ----

double EngineShake(double Rpm, double IdleRpm, double MaxRpm, int Cylinders, bool bPetrol, bool bRunning, bool bCranking)
{
	const double Body = std::sqrt(6.0 / Clamp(double(Cylinders), 1.0, 12.0)) * (bPetrol ? 0.6 : 1.0);
	if (bCranking && !bRunning) return Clamp(0.8 * Body, 0.0, 1.0);
	if (!bRunning || IdleRpm <= 0.0) return 0.0;
	const double R = Rpm / IdleRpm;
	const double Lump = Clamp(1.6 - R, 0.0, 1.0) * 0.9;   // 0.54 at idle, more below it, gone by 1.6x idle
	const double Top = 0.22 + 0.25 * Clamp((Rpm - IdleRpm) / std::max(1.0, MaxRpm - IdleRpm), 0.0, 1.0);
	return Clamp(std::max(Lump, Top) * Body, 0.0, 1.0);
}

void RoadBuzz::Step(double MeanSpringSpeed, double Dt, const HeadTune& T)
{
	const double Want = Clamp(MeanSpringSpeed / std::max(0.01, T.RoadFull), 0.0, 1.0);
	Level = EaseTo(Level, Want, Want > Level ? T.RoadAttack : T.RoadRelease, std::min(Dt, LongestFrame));
}

double EventJolt(unsigned Events)
{
	// (Sim/Vehicle/Truck.h ETruckEvent's bits; SimTest/Camera checks they still match.)
	struct FJolt { unsigned Bit; double Scale; };
	static const FJolt Jolts[] = {
		{1u << 0, 0.5},   // EvStart: she catches
		{1u << 1, 0.6},   // EvStall: she shudders to a stop
		{1u << 4, 0.6},   // EvClunk
		{1u << 5, 0.25},  // EvKnock
		{1u << 7, 0.8},   // EvWinchSlip: the drum lets go a turn
		{1u << 8, 0.5},   // EvDriveClunk: a worn joint taking up
		{1u << 9, 0.5},   // EvJumpOut: out of gear
	};
	double Most = 0.0;
	for (const FJolt& J : Jolts)
		if (Events & J.Bit) Most = std::max(Most, J.Scale);
	return Most;
}

} // namespace DeadIronCamera
