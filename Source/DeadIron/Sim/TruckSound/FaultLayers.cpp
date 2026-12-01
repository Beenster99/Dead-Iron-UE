#include "TruckSound/FaultLayers.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace FaultLayersDetail
{
constexpr double FlPi = 3.14159265358979323846;
// How loud each is at its worst (her own layers: the fan's roar 0.16, the idle rattle 0.05, a brake's squeal 0.045).
const double FlKnockGain = 0.22, FlTapGain = 0.09, FlWhineGain = 0.04, FlSlipGain = 0.05, FlHissGain = 0.035, FlPuffGain = 0.12;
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

void FFaultLayers::Set(const FFaultNoise& N, double InRpm, double InFuel, bool bInRunning, double InTemp, double Dt)
{
	Want = N;
	RpmWas = Rpm;
	Rpm = std::fabs(InRpm);
	Fuel = FlClamp01(InFuel);
	bRunning = bInRunning;
	Temp = InTemp;
	// Revving up (rpm a second), eased: what makes a slack belt squeal.
	const double Up = Dt > 0 ? std::max(0.0, (Rpm - RpmWas) / Dt) : 0.0;
	Rising += (Up - Rising) * std::min(1.0, Dt * 4);
}

bool FFaultLayers::Sounding() const
{
	return KnockG > 1e-6 || TapG > 1e-6 || WhineG > 1e-6 || SlipG > 1e-6 || HissG > 1e-6 || PuffG > 1e-6 || KnockEnv > 1e-6 || TapEnv > 1e-6 || PuffEnv > 1e-6;
}

void FFaultLayers::Render(float* Out, int N)
{
	const double Sr = Rate;
	const double Turning = bRunning ? 1.0 : 0.0;
	const double Spin = FlClamp01(Rpm / 600);   // (the pump and the belt turn while she's cranked too)
	// What each is heading for now.
	const double KnockT = Turning * FlKnockGain * FlClamp01(Want.Knock) * (0.45 + 0.55 * Fuel);
	const double Cold = FlClamp01((80 - Temp) / 60);
	const double TapT = Turning * FlTapGain * FlClamp01(Want.Tap) * (0.6 + 0.4 * Cold);
	const double WhineT = FlWhineGain * FlClamp01(Want.Whine) * Spin;
	const double SlipT = FlSlipGain * FlClamp01(Want.Slip) * Spin * FlClamp01(0.25 + Rising / 900 + 0.3 * Fuel);
	const double HissT = Turning * FlHissGain * FlClamp01(Want.Hiss) * FlClamp01(0.3 + Rpm / 2500);
	const double PuffT = Turning * FlPuffGain * FlClamp01(Want.Puff);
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
		Out[i] += float(Y);
	}
}
} // namespace DeadIronSim
