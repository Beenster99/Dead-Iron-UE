// Mud flung off the tyres (MudFling.h).
#include "Mud/MudFling.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
constexpr double G = 9.81;
double Smooth(double A, double B, double X)
{
	const double T = std::min(1.0, std::max(0.0, (X - A) / (B - A)));
	return T * T * (3 - 2 * T);
}
} // namespace

FMudFling::FMudFling(const FMudFlingConfig& InConfig, uint32_t Seed) : Cfg(InConfig), State(Seed ? Seed : 1)
{
	GlobPool.resize(size_t(std::max(1, Cfg.Globs)));
	SpeckPool.resize(size_t(std::max(1, Cfg.Specks)));
}

double FMudFling::Random()
{
	// xorshift32: the same mud on every run (tests), cheap.
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State >> 8) * (1.0 / 16777216.0);
}

double FMudFling::Load(int64_t Id) const
{
	const auto It = Treads.find(Id);
	return It == Treads.end() ? 0.0 : It->second.Load;
}

void FMudFling::ForgetUnseen()
{
	for (auto It = Treads.begin(); It != Treads.end();)
	{
		if (!It->second.bSeen)
			It = Treads.erase(It);
		else
		{
			It->second.bSeen = false;
			++It;
		}
	}
}

void FMudFling::Wheel(const FMudWheelIn& W, double Dt, int Body)
{
	if (Dt <= 0) return;
	FTread& T = Treads[W.Id];
	T.bSeen = true;
	const double Soft = Smooth(Cfg.SoftFrom, Cfg.SoftFull, W.Soft);
	const double Tread = W.Spin * W.Radius;
	const double Ground = W.HubVel.Dot(W.Forward);
	const double Slip = Tread - Ground;
	const bool bWater = W.Water > 0.02;
	const bool bWashed = W.Water >= Cfg.WashDepth;
	// How wet the mud is: a bog's is wetter than a soft track's; in water it is slurry.
	const double Wet = std::min(1.0, 0.35 + 0.5 * W.Soft + (bWater ? 0.35 : 0.0));

	// Picking up: rolling through it, and more spinning in it.
	if (bWashed)
		T.Load *= std::exp(-2.0 * Dt); // deep water takes it off the tread
	else if (W.bContact && Soft > 0)
	{
		const double Gain = (Cfg.PickUp * std::fabs(Tread) + Cfg.PickSlip * std::fabs(Slip)) * Soft * Dt;
		T.Load += Gain * (1 - T.Load);
	}

	// Letting go: when the turn pulls harder than the mud holds.
	const double Pull = W.Spin * W.Spin * W.Radius / G;
	const double Hold = Cfg.HoldG + (Cfg.HoldWetG - Cfg.HoldG) * Wet;
	const double Rate = std::min(Cfg.MostLetGo, std::max(0.0, Cfg.LetGo * (Pull / Hold - 1)));
	const double Gone = T.Load * (1 - std::exp(-Rate * Dt));
	T.Load -= Gone;
	// And torn straight up from the ground under a tyre spinning in it.
	const double Torn = W.bContact && !bWashed && Pull > 0.5 ? Cfg.Tear * std::max(0.0, std::fabs(Slip) - 0.3) * Soft * Dt : 0.0;
	const double Mud = Gone + Torn;
	if (Mud <= 0) return;

	// Mostly fine spray, more globs the deeper the bog; looser, wetter mud and water make spray. (Until 0.11 globs
	// were most of a bog's, and her back and sides came out in large globs rather than a fine spray.)
	const double GlobShare = std::min(0.5, std::max(0.03, 0.08 + 0.3 * W.Soft - (bWater ? 0.2 : 0.0)));
	T.OwedGlobs += Mud * Cfg.GlobsPerLoad * GlobShare * 2;
	T.OwedSpecks += Mud * Cfg.SpecksPerLoad * (1 - GlobShare) * 2;
	const double Early = Mud > 0 ? Torn / Mud : 0; // the share torn from the ground leaves at the ground
	for (int N = 0; T.OwedGlobs >= 1 && N < 40; ++N)
	{
		T.OwedGlobs -= 1;
		Throw(W, T, true, Wet, Early, Body);
	}
	for (int N = 0; T.OwedSpecks >= 1 && N < 240; ++N)
	{
		T.OwedSpecks -= 1;
		Throw(W, T, false, Wet, Early, Body);
	}
	T.OwedGlobs = std::min(T.OwedGlobs, 40.0);
	T.OwedSpecks = std::min(T.OwedSpecks, 240.0);
}

void FMudFling::Throw(const FMudWheelIn& W, FTread& T, bool bGlob, double Wet, double Early, int Body)
{
	std::vector<FMudBit>& Pool = bGlob ? GlobPool : SpeckPool;
	int& Next = bGlob ? NextGlob : NextSpeck;
	int& Live = bGlob ? GlobLive : SpeckLive;
	FMudBit& B = Pool[size_t(Next)];
	Next = (Next + 1) % int(Pool.size());
	if (B.Life <= 0) ++Live;

	const double S = W.Spin >= 0 ? 1.0 : -1.0;
	const V3 Up = W.Up.Normalized(), Fwd = W.Forward.Normalized();
	const V3 Axle = Up.Cross(Fwd).Normalized();
	// Where it lets go: an angle round the tread from the ground, the way the tread turns. The harder the
	// turn pulls over the mud's hold the sooner; globs hold on longer than slurry; torn mud leaves at once.
	const double Pull = W.Spin * W.Spin * W.Radius / G;
	const double Over = std::max(0.3, Pull / (Cfg.HoldG + (Cfg.HoldWetG - Cfg.HoldG) * Wet));
	double Theta;
	if (Random() < Early)
		Theta = 0.12 + 0.5 * Random();
	else
	{
		const double Mean = (bGlob ? 1.3 : 0.9) * std::min(1.4, std::max(0.6, 2.0 / Over));
		Theta = 0.15 - Mean * std::log(std::max(1e-6, 1 - Random()));
	}
	T.Angle = Theta;
	Theta = std::min(Theta, 3.6);
	// The tread's place (from the hub) and its velocity there: w x r, w = spin about Up x Forward.
	const V3 R = (Up * -std::cos(Theta) - Fwd * (S * std::sin(Theta))) * W.Radius;
	const V3 Omega = Axle * W.Spin;
	const V3 Tangent = Omega.Cross(R);
	const V3 Out = R * (1.0 / std::max(1e-6, W.Radius));
	const double Across = (Random() - 0.5) * W.Width;
	B.Pos = W.Hub + R * 1.03 + Axle * Across;
	const double Kick = bGlob ? 0.3 + 0.6 * Random() : 0.4 + 1.4 * Random();
	// The tyre's shoulders throw outward too (the tread's lugs run round onto its walls): a fan.
	const double Edge = Across / std::max(1e-3, W.Width * 0.5);
	const double Fan = Edge * Edge * Edge * Tangent.Length() * Cfg.Shoulder;
	B.Vel = W.HubVel + Tangent * (0.85 + 0.25 * Random()) + Out * Kick + Axle * ((Random() - 0.5) * (bGlob ? 0.8 : 2.0) + Fan) +
		V3(Random() - 0.5, Random() - 0.5, Random() - 0.5) * 0.4;
	const double U = Random();
	B.Size = bGlob ? Cfg.GlobMin + (Cfg.GlobMax - Cfg.GlobMin) * U * U : Cfg.SpeckMin + (Cfg.SpeckMax - Cfg.SpeckMin) * U * U;
	B.Life = Cfg.Life;
	B.Wet = float(Wet);
	B.Body = Body;
	++Stats.Thrown;
}

void FMudFling::Shed(const V3& Pos, const V3& Vel, bool bGlob, double Wet)
{
	std::vector<FMudBit>& Pool = bGlob ? GlobPool : SpeckPool;
	int& Next = bGlob ? NextGlob : NextSpeck;
	int& Live = bGlob ? GlobLive : SpeckLive;
	FMudBit& B = Pool[size_t(Next)];
	Next = (Next + 1) % int(Pool.size());
	if (B.Life <= 0) ++Live;
	B.Pos = Pos;
	B.Vel = Vel;
	const double U = Random();
	// (Washed off, it comes away smaller than a tyre throws it: the jet breaks it up.)
	B.Size = bGlob ? Cfg.GlobMin + (Cfg.GlobMax - Cfg.GlobMin) * 0.4 * U * U : Cfg.SpeckMin + (Cfg.SpeckMax - Cfg.SpeckMin) * U * U;
	B.Life = Cfg.Life;
	B.Wet = float(Wet);
	B.Body = -3;
	++Stats.Thrown;
}

void FMudFling::StepPool(std::vector<FMudBit>& Pool, int& Live, bool bGlob, double Dt, const std::function<double(double, double)>& Ground,
	const std::vector<FMudBody*>& Bodies)
{
	if (Live == 0) return;
	int Still = 0;
	for (FMudBit& B : Pool)
	{
		if (B.Life <= 0) continue;
		B.Life -= Dt;
		const double Speed = B.Vel.Length();
		B.Vel = B.Vel * (1.0 / (1.0 + Cfg.Drag * Speed * Dt / B.Size));
		B.Vel.y -= G * Dt;
		const V3 To = B.Pos + B.Vel * Dt;
		bool bGone = B.Life <= 0;
		for (size_t I = 0; I < Bodies.size() && !bGone && B.Body != -3; ++I)
		{
			FMudBody* Body = Bodies[I];
			if (!Body || Body->Shape.Empty()) continue;
			const V3 D = To - Body->Middle;
			if (D.LengthSq() > Body->Radius * Body->Radius) continue;
			FMudShape::FStrike Hit;
			if (!Body->Shape.Trace(Body->ToLocal(B.Pos), Body->ToLocal(To), Hit)) continue;
			const V3 Rel = Body->DirToLocal(B.Vel - Body->Vel);
			Body->Coat.Strike(Hit.At, Hit.Normal, Rel, B.Size, bGlob, B.Wet);
			// On an edge of her side it wraps round onto the side, smeared on along it.
			if (Hit.Wrap.x != 0) Body->Coat.Strike(Hit.WrapAt, Hit.Wrap, Rel, B.Size * Cfg.WrapShare, bGlob, B.Wet);
			bGone = true;
			++Stats.Struck;
		}
		B.Pos = To;
		if (!bGone && B.Vel.y < 0 && B.Pos.y <= Ground(B.Pos.x, B.Pos.z))
		{
			bGone = true;
			++Stats.Landed;
			// Mud landing hard on mud splashes: a few flecks thrown back up and on, low and wide, which
			// spatter her sides low down (thickest at the sills, thinning up the panels).
			const double Hit = B.Vel.Length();
			if (Hit > Cfg.SplashFrom && B.Wet > 0.4f && B.Body != -2 && B.Body != -3)
			{
				const int N = bGlob ? int(Cfg.SplashGlob + Random()) : (Random() < Cfg.SplashSpeck ? 1 : 0);
				for (int K = 0; K < N; ++K) Splashes.push_back({B.Pos, B.Vel, B.Wet});
			}
		}
		if (bGone)
			B.Life = 0;
		else
			++Still;
	}
	Live = Still;
}

void FMudFling::Step(double Dt, const std::function<double(double, double)>& Ground, const std::vector<FMudBody*>& Bodies)
{
	if (Dt <= 0) return;
	Splashes.clear();
	StepPool(GlobPool, GlobLive, true, Dt, Ground, Bodies);
	StepPool(SpeckPool, SpeckLive, false, Dt, Ground, Bodies);
	for (const FSplash& Sp : Splashes)
	{
		FMudBit& B = SpeckPool[size_t(NextSpeck)];
		NextSpeck = (NextSpeck + 1) % int(SpeckPool.size());
		if (B.Life <= 0) ++SpeckLive;
		const double Sp0 = Sp.Vel.Length();
		const double Ang = Random() * 6.2831853;
		const double Out = Sp0 * (0.12 + 0.3 * Random());
		B.Pos = Sp.Pos + V3(0, 0.02, 0);
		B.Vel = V3(Sp.Vel.x * 0.25 + std::cos(Ang) * Out, 0.8 + Sp0 * (0.1 + 0.25 * Random()), Sp.Vel.z * 0.25 + std::sin(Ang) * Out);
		const double U = Random();
		B.Size = Cfg.SpeckMin + (Cfg.SpeckMax - Cfg.SpeckMin) * U * U;
		B.Life = 1.0;
		B.Wet = Sp.Wet;
		B.Body = -2; // (a splash doesn't splash again)
		++Stats.Thrown;
	}
}
} // namespace DeadIronSim
