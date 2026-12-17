#include "TruckSound/FaultLayers.h"

#include <algorithm>
#include <cmath>

#include "TruckSound/Pieces.h"

namespace DeadIronSim
{
namespace FaultLayersDetail
{
constexpr double FlPi = 3.14159265358979323846;
// How loud each is at its worst (her own layers: the fan's roar 0.16, the idle rattle 0.05, a brake's squeal 0.045).
const double FlKnockGain = 0.22, FlTapGain = 0.09, FlWhineGain = 0.04, FlSlipGain = 0.05, FlHissGain = 0.035, FlPuffGain = 0.12;
// The recorded hints (the person's picks from the soundscape samples, 2 Dec 2026), as loud as each is at its worst
// against her pipes at tick-over: the nail about 21 dB under her, the gasket's tick 29 dB under (sample "Subtle C"),
// the exhaust's bang and the carb's spit standing out of her beat ("Clearer"), the burble 22 dB under.
const double FlNailGain = 0.075, FlTickGain = 0.03, FlPopGain = 0.3, FlSpitGain = 0.15, FlBurbleGain = 0.03;
// How often: of her misses with a weak spark, a share bang in the exhaust; a lean carb spits now and then at
// tick-over and often as she's revved; a rich one pops now and then on the overrun.
const double FlPopRest = 0.6;   // s at least between two bangs
const double FlPopShare = 0.5, FlRichPopShare = 0.25, FlSpitIdle = 0.004, FlSpitRevving = 0.02, FlOverrunPop = 0.012;
double FlEase(double Tau, double Sr) { return 1.0 - std::exp(-1.0 / (Tau * Sr)); }
double FlClamp01(double X) { return std::clamp(X, 0.0, 1.0); }
} // namespace FaultLayersDetail
using namespace FaultLayersDetail;

double FFaultLayers::FBiquad::Run(double X)
{
	const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2;
	X2 = X1, X1 = X, Y2 = Y1, Y1 = Y;
	return Y;
}

void FFaultLayers::FBiquad::Band(double Hz, double Q, double Sr)
{
	const double W = 2 * FlPi * std::min(Hz, Sr * 0.45) / Sr, Al = std::sin(W) / (2 * Q), A0 = 1 + Al;
	B0 = Al / A0, B1 = 0, B2 = -Al / A0, A1 = -2 * std::cos(W) / A0, A2 = (1 - Al) / A0;
}

void FFaultLayers::FBiquad::Low(double Hz, double Q, double Sr)
{
	const double W = 2 * FlPi * std::min(Hz, Sr * 0.45) / Sr, Al = std::sin(W) / (2 * Q), C = std::cos(W), A0 = 1 + Al;
	B0 = (1 - C) / 2 / A0, B1 = (1 - C) / A0, B2 = (1 - C) / 2 / A0, A1 = -2 * C / A0, A2 = (1 - Al) / A0;
}

bool LoadFaultGrains(const std::string& Dir, FFaultGrains& Out, std::string* Why)
{
	const std::pair<const char*, std::vector<float>*> Files[] = {
		{"nail", &Out.Nail}, {"gasket_tick", &Out.Tick}, {"exhaust_pop", &Out.Pop}, {"carb_spit", &Out.Spit}, {"rich_burble", &Out.Burble}};
	bool bAll = true;
	for (const auto& F : Files)
	{
		double R = 0;
		if (!ReadWav16(Dir + "/" + F.first + ".wav", *F.second, R) || F.second->empty())
		{
			F.second->clear();
			bAll = false;
			if (Why) *Why += std::string(Why->empty() ? "" : ", ") + F.first + ".wav unreadable";
			continue;
		}
		Out.Rate = R;
	}
	return bAll;
}

FFaultLayers::FFaultLayers(double InRate, uint32_t InSeed) : Rate(InRate), Seed(InSeed | 1u)
{
	KnockLp.Low(160, 0.9, Rate);
	TapBp.Band(3200, 3.0, Rate);
	HissBp.Band(2600, 0.7, Rate);
	PuffBp.Band(520, 1.2, Rate);
	SlipBp.Band(2400, 6.0, Rate);
}

double FFaultLayers::White()
{
	Seed ^= Seed << 13, Seed ^= Seed >> 17, Seed ^= Seed << 5;
	return (Seed / 4294967295.0) * 2 - 1;
}

void FFaultLayers::Set(const FFaultNoise& N, double InRpm, double InFuel, bool bInRunning, double InTemp, double Dt, int Cylinders)
{
	Want = N;
	Cyl = std::max(1, Cylinders);
	RpmWas = Rpm;
	Rpm = std::fabs(InRpm);
	Fuel = FlClamp01(InFuel);
	bRunning = bInRunning;
	Temp = InTemp;
	// Revving up (rpm a second), eased: what makes a slack belt squeal.
	const double Up = Dt > 0 ? std::max(0.0, (Rpm - RpmWas) / Dt) : 0.0;
	Rising += (Up - Rising) * std::min(1.0, Dt * 4);
}

void FFaultLayers::Missed()
{
	if (!bRunning || !Grains || PopIn > 0 || PopRest > 0) return;   // (a dead cylinder misses every cycle: not a bang each)
	// Unburnt fuel lighting in her exhaust on a later stroke: a weak spark's misses, and now and then a rich one's.
	if ((Want.Spark > 0 && Uni() < FlPopShare * FlClamp01(Want.Spark)) || (Want.Rich > 0 && Uni() < FlRichPopShare * FlClamp01(Want.Rich)))
		PopIn = 1 + int(Uni() * 2);
}

void FFaultLayers::Fire(const std::vector<float>& S, double Gain, double Pitch)
{
	if (S.empty() || Gain <= 0) return;
	FShot* Use = &Shots[0];
	for (FShot& Sh : Shots)
	{
		if (!Sh.S) { Use = &Sh; break; }
		if (Sh.Pos > Use->Pos) Use = &Sh;   // (all busy: the one furthest through gives way)
	}
	Use->S = &S, Use->Pos = 0, Use->Gain = Gain;
	Use->Step = Pitch * (Grains ? Grains->Rate : Rate) / Rate;
}

bool FFaultLayers::Sounding() const
{
	for (const FShot& Sh : Shots)
		if (Sh.S) return true;
	if (BurbleG > 1e-6) return true;
	return KnockG > 1e-6 || TapG > 1e-6 || WhineG > 1e-6 || SlipG > 1e-6 || HissG > 1e-6 || PuffG > 1e-6 || KnockEnv > 1e-6 || TapEnv > 1e-6 || PuffEnv > 1e-6;
}

void FFaultLayers::Render(float* Out, int N)
{
	const double Sr = Rate;
	const double Turning = bRunning ? 1.0 : 0.0;
	const double Spin = FlClamp01(Rpm / 600);   // (the pump and the belt turn while she's cranked too)
	// What each is heading for now.
	const double KnockT = Focus.Knock * Turning * FlKnockGain * FlClamp01(Want.Knock) * (0.45 + 0.55 * Fuel);
	const double Cold = FlClamp01((80 - Temp) / 60);
	const double TapT = Focus.Tap * Turning * FlTapGain * FlClamp01(Want.Tap) * (0.6 + 0.4 * Cold);
	const double WhineT = Focus.Whine * FlWhineGain * FlClamp01(Want.Whine) * Spin;
	const double SlipT = Focus.Slip * FlSlipGain * FlClamp01(Want.Slip) * Spin * FlClamp01(0.25 + Rising / 900 + 0.3 * Fuel);
	const double HissT = Focus.Hiss * Turning * FlHissGain * FlClamp01(Want.Hiss) * FlClamp01(0.3 + Rpm / 2500);
	const double PuffT = Focus.Puff * Turning * FlPuffGain * FlClamp01(Want.Puff);
	const bool bGrains = Grains && Grains->Any();
	const double BurbleT = bGrains ? Focus.Rich * Turning * FlBurbleGain * FlClamp01(Want.Rich) * (0.6 + 0.4 * Fuel) : 0.0;
	PopRest = std::max(0.0, PopRest - N / Sr);
	if (!Want.Any() && !Sounding()) return;   // (a sound truck: nothing added, not even a zero)
	const double K = FlEase(0.08, Sr);
	const double CrankHz = Rpm / 60, CamHz = CrankHz / 2;
	const double WhineHz = std::max(80.0, CrankHz * 1.3 * 21);
	const double DKnock = std::exp(-1.0 / (0.028 * Sr)), DTap = std::exp(-1.0 / (0.005 * Sr)), DPuff = std::exp(-1.0 / (0.035 * Sr));
	for (int i = 0; i < N; i++)
	{
		KnockG += (KnockT - KnockG) * K;
		TapG += (TapT - TapG) * K;
		WhineG += (WhineT - WhineG) * K;
		SlipG += (SlipT - SlipG) * K;
		HissG += (HissT - HissG) * K;
		PuffG += (PuffT - PuffG) * K;
		// The crank and the camshaft turning: a knock each turn of the crank, a tap and a puff each turn of the cam.
		Crank += CrankHz / Sr;
		if (Crank >= 1)
		{
			Crank -= 1;
			KnockEnv = 1;
		}
		Cam += CamHz / Sr;
		if (Cam >= 1)
		{
			Cam -= 1;
			TapEnv = 1;
			PuffEnv = 1;
		}
		// Her firings, Cyl to a turn of the cam: the recorded hints go on them.
		const int Now = std::min(Cyl - 1, int(Cam * Cyl));
		if (Now != Firing)
		{
			Firing = Now;
			if (bGrains && bRunning) OnFiring();
		}
		double Y = 0;
		if (KnockG > 1e-6) Y += KnockLp.Run(White()) * KnockEnv * KnockG * 4.0;
		if (TapG > 1e-6) Y += TapBp.Run(White()) * TapEnv * TapG * 3.0;
		if (PuffG > 1e-6) Y += PuffBp.Run(White()) * PuffEnv * PuffG * 3.0;
		KnockEnv *= DKnock, TapEnv *= DTap, PuffEnv *= DPuff;
		if (WhineG > 1e-6)
		{
			WhinePh += WhineHz * (1 + 0.004 * std::sin(2 * FlPi * Crank)) / Sr;
			WhinePh -= std::floor(WhinePh);
			Y += std::sin(2 * FlPi * WhinePh) * WhineG;
		}
		if (SlipG > 1e-6)
		{
			SlipWob += 7.0 / Sr;
			SlipWob -= std::floor(SlipWob);
			SlipPh += 2400 * (1 + 0.03 * std::sin(2 * FlPi * SlipWob)) / Sr;
			SlipPh -= std::floor(SlipPh);
			Y += (0.6 * std::sin(2 * FlPi * SlipPh) + 0.4 * SlipBp.Run(White())) * SlipG;
		}
		if (HissG > 1e-6) Y += HissBp.Run(White()) * HissG * 2.0;
		BurbleG += (BurbleT - BurbleG) * K;
		if (BurbleG > 1e-6 && bGrains && !Grains->Burble.empty())
		{
			const std::vector<float>& B = Grains->Burble;
			Y += B[size_t(BurblePos)] * BurbleG;
			BurblePos += Grains->Rate / Sr * (0.85 + 0.3 * FlClamp01(Rpm / 1500));
			while (BurblePos >= double(B.size())) BurblePos -= double(B.size());
		}
		for (FShot& Sh : Shots)
		{
			if (!Sh.S) continue;
			const size_t At = size_t(Sh.Pos);
			if (At + 1 >= Sh.S->size())
			{
				Sh.S = nullptr;
				continue;
			}
			const double U = Sh.Pos - double(At);
			Y += ((*Sh.S)[At] * (1 - U) + (*Sh.S)[At + 1] * U) * Sh.Gain;
			Sh.Pos += Sh.Step;
		}
		Out[i] += float(Y);
	}
}
void FFaultLayers::OnFiring()
{
	const FFaultGrains& G = *Grains;
	auto Wobble = [this]() { return 0.97 + 0.06 * Uni(); };
	// The dribbling injector's cylinder (the second to fire): its hard knock every cycle.
	if (Want.Nail > 0 && Firing == 1) Fire(G.Nail, Focus.Nail * FlNailGain * FlClamp01(Want.Nail) * (0.85 + 0.15 * Fuel) * Wobble(), Wobble());
	// The blown gasket's two cylinders: a faint tick of gas on each.
	if (Want.Gasket > 0 && Cyl > 1 && (Firing == 1 || Firing == 2)) Fire(G.Tick, Focus.Gasket * FlTickGain * FlClamp01(Want.Gasket) * Wobble(), Wobble());
	// A miss's unburnt fuel lighting in the exhaust a stroke or two on: never two bangs the same.
	if (PopIn > 0 && --PopIn == 0)
	{
		Fire(G.Pop, Focus.Spark * FlPopGain * (0.7 + 0.3 * Uni()), 0.93 + 0.14 * Uni());
		PopRest = FlPopRest * (1 + 2 * Uni());
	}
	// A lean carb spitting back, mostly as she's revved; a rich one popping on the overrun (off the throttle, revs up).
	if (Want.Lean > 0 && Uni() < FlClamp01(Want.Lean) * (FlSpitIdle + FlSpitRevving * FlClamp01(Rising / 1500)))
		Fire(G.Spit, Focus.Lean * FlSpitGain * (0.75 + 0.25 * Uni()), Wobble());
	if (Want.Rich > 0 && Fuel < 0.05 && Rpm > 1100 && Uni() < FlOverrunPop * FlClamp01(Want.Rich))
		Fire(G.Pop, Focus.Rich * FlPopGain * 0.5 * (0.7 + 0.3 * Uni()), 0.93 + 0.14 * Uni());
}
} // namespace DeadIronSim
