#include "TruckSound/Pipes.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace DeadIronSim
{
namespace
{
const double Pi2 = 6.283185307179586;

// config.audio.engine.pipes.exhaust: her pipe as drawn (down to the silencer, the whole run, the bore, the silencer's
// radius and length, where it comes out, a vee's banks, how hard her block rings).
struct FDrawnPipe
{
	double Down, Run, Bore, SilR, SilL;
	bool bTail;
	double Banks, Clatter;
};
const std::map<std::string, FDrawnPipe>& Drawn()
{
	static const std::map<std::string, FDrawnPipe> M = {
		{"ranger", {1.56, 3.23, 0.045, 0.105, 0.76, false, 0, 1}},
		{"gunner", {1.56, 3.23, 0.045, 0.105, 0.76, false, 0, 1}},  // STAND-IN: ranger's, until N2/N3
		{"surveyor", {1.56, 3.23, 0.045, 0.105, 0.76, false, 0, 1}},
		{"carrier", {1.56, 3.23, 0.045, 0.105, 0.76, false, 0, 1}},
		{"drover", {1.21, 2.73, 0.045, 0.11, 0.8, false, 0, 1}},
		{"scout", {1.59, 2.73, 0.024, 0.07, 0.45, true, 0, 0.45}},
		{"wayfarer", {1.72, 3.97, 0.026, 0.08, 0.6, true, 0.2, 0.9}},
		{"colossus", {1.4, 2.6, 0.06, 0.13, 0.7, false, 0, 1}},
		{"thane", {1.0, 1.6, 0.07, 0.15, 0.6, true, 0, 1}},
	};
	return M;
}
const double PipeLen = 1.7;   // config.audio.engine.pipes.pipe
} // namespace

double PipesSize(const std::string& Kind)
{
	static const std::map<std::string, double> M = {{"ranger", 1.1}, {"surveyor", 1.2}, {"carrier", 1.2}, {"drover", 1.25}, {"scout", 0.85},
		{"wayfarer", 0.95}, {"thane", 1.5}, {"sixty", 1}, {"colossus", 1.35}, {"kelso", 0.5}};
	const auto It = M.find(Kind);
	return It == M.end() ? 1.0 : It->second;
}

FExhaustVoice ExhaustVoice(const std::string& Kind)
{
	const FDrawnPipe& Ref = Drawn().at("ranger");
	const auto It = Drawn().find(Kind);
	const FDrawnPipe& X = It == Drawn().end() ? Ref : It->second;
	const double StackLen = PipeLen * PipesSize("ranger");
	FExhaustVoice V;
	V.Pipe = StackLen * (X.Run / Ref.Run);
	V.Manifold = StackLen * 0.31 * (X.Down / Ref.Down);
	const double Narrow = X.Bore / Ref.Bore;
	V.Reflect = 0.62 * std::pow(Narrow, 0.3);
	V.Damp = std::min(0.75, 0.42 + 0.3 * (1 - Narrow));
	auto Vol = [](double R, double L) { return 3.141592653589793 * R * R * L; };
	V.Muffle = std::pow(Vol(Ref.SilR, Ref.SilL) / Vol(X.SilR, X.SilL), 0.2) * (X.bTail ? 0.8 : 1.0);
	V.Chuff = X.bTail ? 0.6 : 1.0;
	V.BankLag = X.Banks / 343.0;
	V.Clatter = X.Clatter;
	return V;
}

FPipesVoice::FBand FPipesVoice::Bp(double F, double Q, double G) const
{
	const double W = Pi2 * std::min(F, Rate * 0.45) / Rate, A = std::sin(W) / (2 * Q), A0 = 1 + A;
	FBand R;
	R.B0 = A / A0;
	R.A1 = -2 * std::cos(W) / A0;
	R.A2 = (1 - A) / A0;
	R.G = G;
	return R;
}

double FPipesVoice::Run(FBand& R, double X)
{
	const double Y = R.B0 * (X - R.X2) - R.A1 * R.Y1 - R.A2 * R.Y2;
	R.X2 = R.X1;
	R.X1 = X;
	R.Y2 = R.Y1;
	R.Y1 = Y;
	return Y;
}

double FPipesVoice::Noise()
{
	uint32_t S = Seed;
	S ^= S << 13;
	S ^= S >> 17;
	S ^= S << 5;
	Seed = S;
	return double(S) / 2147483648.0 - 1.0;
}

double FPipesVoice::PipeRun(FPipe& P, double X)
{
	const double Back = P.Buf[P.I];
	P.Lp += (Back - P.Lp) * (1 - P.Damp);
	const double Y = X - P.G * P.Lp;
	P.Buf[P.I] = float(Y);
	if (++P.I >= P.N) P.I = 0;
	return Y;
}

FPipesVoice::FPipesVoice(double InRate, int Cylinders, double InMaxRpm, double Size, const FExhaustVoice& X, uint32_t InSeed)
	: Rate(InRate), Cyl(std::max(1, Cylinders)), MaxRpm(InMaxRpm > 0 ? InMaxRpm : 2200), Seed(InSeed ? InSeed : 22222u)
{
	if (Cyl == 8) Order = {0, 4, 3, 2, 5, 6, 1, 7};
	else if (Cyl == 6) Order = {0, 4, 1, 5, 2, 3};
	else if (Cyl == 4) Order = {0, 2, 3, 1};
	else
		for (int i = 0; i < Cyl; i++) Order.push_back(i);
	for (int i = 0; i < Cyl; i++)
	{
		CylGain.push_back(0.82 + 0.36 * (double((i * 7919 + 13) % 17) / 16.0));
		Lag.push_back(int(std::min(250.0, double((i * 5 + 2) % Cyl) / Cyl * 0.0016 * Rate + (i >= Cyl / 2.0 ? X.BankLag * Rate : 0.0))));
	}
	auto Pipe = [this](double Len, double G, double Damp) {
		FPipe P;
		P.Buf.assign(4096, 0.f);
		P.N = int(std::max(8.0, std::min(4000.0, std::round(2 * Len / 343.0 * Rate))));
		P.G = G;
		P.Damp = Damp;
		return P;
	};
	Stack = Pipe(X.Pipe, X.Reflect, X.Damp);
	Manifold = Pipe(X.Manifold, 0.5 * X.Reflect / 0.62, 0.3 + (X.Damp - 0.42));
	Muffle = X.Muffle;
	Chuff = X.Chuff;
	Clatter = X.Clatter;
	Pending.assign(256, 0.f);
	const double Modes[5][3] = {{430, 7, 1.0}, {790, 8, 0.8}, {1340, 9, 0.7}, {2150, 8, 0.5}, {3300, 6, 0.3}};
	for (const auto& Md : Modes) BlockModes.push_back(Bp(Md[0] / Size, Md[1], Md[2]));
	IntakeRes = Bp(175 / Size, 2.2, 1);
	IntakeAir = Bp(900, 0.7, 1);
	FanBand = Bp(520, 0.6, 1);
	TurboAir = Bp(5200, 1.2, 1);
}

void FPipesVoice::Set(double Rpm, double Load, double Boost, double Fire)
{
	RpmT = std::isfinite(Rpm) ? std::min(4000.0, std::max(0.0, std::fabs(Rpm))) : 0;
	LoadT = std::min(1.0, std::max(0.0, Load));
	BoostT = std::min(1.0, std::max(0.0, Boost));
	FireT = std::min(1.0, std::max(0.0, Fire));
}

void FPipesVoice::Render(float* Out, int N)
{
	// (In Web Audio's blocks of 128, as Dead Iron's processor: its slow controls are eased a block at a time.)
	for (int At = 0; At < N; At += 128) Block(Out + At, std::min(128, N - At));
}

void FPipesVoice::Block(float* Out, int N)
{
	const double Sr = Rate;
	if (RpmT < 20 && RpmNow < 20)
	{
		if (Silent < 4)
		{
			Silent++;
			E1 = E2 = Knock = 0;
		}
		std::fill(Out, Out + N, 0.f);
		return;
	}
	Silent = 0;
	const double Kb = 1 - std::exp(-N / (0.025 * Sr));
	LoadNow += (LoadT - LoadNow) * Kb;
	BoostNow += (BoostT - BoostNow) * Kb;
	FireNow += (FireT - FireNow) * Kb;
	const double Load = LoadNow, Boost = BoostNow, Fire = FireNow;
	const double X = std::min(1.3, RpmNow / MaxRpm);
	{
		const double Fc = std::min(5200.0, (210 + 2900 * std::pow(Load, 1.4) + 420 * X) * Muffle), W = Pi2 * Fc / Sr, Q = 0.8, Al = std::sin(W) / (2 * Q),
					 C = std::cos(W), A0 = 1 + Al;
		M[4] = (1 - C) / 2 / A0;
		M[5] = (1 - C) / A0;
		M[6] = M[4];
		M[7] = -2 * C / A0;
		M[8] = (1 - Al) / A0;
	}
	const double Period = 120 / std::max(RpmNow, 60.0) / Cyl;
	const double D1 = std::exp(-1 / (std::max(0.0018, Period * 0.42) * Sr)), K2 = 1 - std::exp(-1 / (std::max(0.0004, Period * 0.03) * Sr));
	const double DKnock = std::exp(-1 / (0.0013 * Sr)), DTick = std::exp(-1 / (0.0003 * Sr));
	const double Kr = 1 - std::exp(-1 / (0.02 * Sr));
	const double GEx = (0.42 + 0.9 * Load) * (0.55 + 0.75 * X), GKnock = (0.5 + 2.2 * Load) * (1.5 - 0.5 * X), Jitter = 0.07 + 0.2 * (1 - X) * (1 - Load);
	const double GFan = X * X, GTurbo = std::pow(Boost, 1.5), TurboHz = 1500 + 6800 * std::pow(Boost, 0.8) + 600 * X;
	for (int i = 0; i < N; i++)
	{
		RpmNow += (RpmT - RpmNow) * Kr;
		const double Nz = Noise();
		NLp += (Nz - NLp) * 0.12;
		NLp2 += (Nz - NLp2) * 0.02;
		CycleAt += RpmNow / 120 / Sr;
		if (CycleAt >= 1) CycleAt -= 1;
		const double Due = double(Next) / Cyl;
		if (CycleAt >= Due && (Next > 0 || CycleAt < 0.5))
		{
			const int C = Order[Next];
			Next = (Next + 1) % Cyl;
			Rough += (Noise() - Rough) * 0.5;
			const double A = CylGain[C] * (1 + Jitter * (Rough * 1.6 + 0.4 * Noise()));
			const double Comb = A * Fire, Comp = 0.16 * (1 - Fire) + 0.05;
			Pending[(Pi + Lag[C]) & 255] += float(Comb * GEx + Comp);
			Knock += Comb * GKnock * Clatter;
			Tick += Comb * 0.5 * Clatter;
		}
		E1 = E1 * D1 + Pending[Pi];
		Pending[Pi] = 0;
		Pi = (Pi + 1) & 255;
		E2 += (E1 - E2) * K2;
		const double Gas = E2 * (1 + 0.55 * NLp * (0.4 + Load));
		const double Man = PipeRun(Manifold, Gas), Stk = PipeRun(Stack, Gas + 0.35 * Man);
		const double Pre = Stk * 0.7 + Man * 0.45;
		double Ex = M[4] * Pre + M[5] * M[0] + M[6] * M[1] - M[7] * M[2] - M[8] * M[3];
		M[1] = M[0];
		M[0] = Pre;
		M[3] = M[2];
		M[2] = Ex;
		Ex += E2 * Nz * 0.05 * Load * Chuff;
		const double Hit = Knock * (0.55 + 0.45 * Nz) + Tick * Nz * 0.3;
		Knock *= DKnock;
		Tick *= DTick;
		double Blk = 0;
		for (FBand& B : BlockModes) Blk += Run(B, Hit) * B.G;
		const double Intake = Run(IntakeRes, -E2) * 0.5 + Run(IntakeAir, Nz) * (0.02 + 0.1 * Boost) * X;
		TurboPh += (TurboHz * (1 + 0.012 * NLp2 * 8)) / Sr;
		if (TurboPh >= 1) TurboPh -= 1;
		const double Turbo = (std::sin(Pi2 * TurboPh) * 0.035 + Run(TurboAir, Nz) * 0.11) * GTurbo;
		FanPh += RpmNow / 60 * 1.15 * 7 / Sr;
		if (FanPh >= 1) FanPh -= 1;
		const double Fs = std::sin(Pi2 * FanPh), Fan = (Fs * 0.02 + Run(FanBand, Nz) * 0.2 * (1 + 0.45 * Fs)) * GFan;
		double Y = Ex + Blk * 0.55 + Intake * 0.6 + Turbo + Fan;
		Dc += (Y - Dc) * 0.0028;
		Y -= Dc;
		Out[i] = float(std::tanh(Y * 1.25) * 0.72);
	}
}
} // namespace DeadIronSim
