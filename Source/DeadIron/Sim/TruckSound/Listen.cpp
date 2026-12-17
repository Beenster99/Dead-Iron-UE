#include "TruckSound/Listen.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
// Her engine down the rod: a third of its level, everything above 700 Hz gone (a steel rod carries the low thump and
// takes off the air's hiss). The spot's own faults: about four times as loud as in the air; the rest, a third.
const double RodEngine = 0.35, RodTone = 700.0, RodNear = 4.0, RodClose = 2.5, RodFar = 0.35;
const double RodEase = 0.25;
} // namespace

EListen ListenAt(const std::string& Place)
{
	if (Place == "listen-bottom") return EListen::Bottom;
	if (Place == "listen-top") return EListen::Top;
	if (Place == "listen-pump") return EListen::Pump;
	if (Place == "exhaust" || Place == "listen-exhaust") return EListen::Exhaust;
	if (Place == "check:clutch-listen") return EListen::Clutch;
	if (Place == "check:air-listen") return EListen::Air;
	return EListen::None;
}

const char* ListenName(EListen L)
{
	switch (L)
	{
	case EListen::Bottom: return "bottom";
	case EListen::Top: return "top";
	case EListen::Pump: return "pump";
	case EListen::Exhaust: return "exhaust";
	case EListen::Clutch: return "clutch";
	case EListen::Air: return "air";
	default: return "none";
	}
}

FListenMix ListenMix(EListen L)
{
	FListenMix M;
	if (L == EListen::None) return M;
	M.Engine = M.Layers = RodEngine;
	M.Tone = M.LayersTone = RodTone;
	FFaultFocus& F = M.Faults;
	F.Knock = F.Tap = F.Whine = F.Slip = F.Hiss = F.Puff = F.Nail = F.Gasket = F.Spark = F.Lean = F.Rich = RodFar;
	M.Release = M.GearWhine = M.AirLeak = M.AirPump = RodFar;
	switch (L)
	{
	case EListen::Bottom:
		F.Knock = RodNear;
		F.Nail = RodClose;
		break;
	case EListen::Top:
		F.Tap = RodNear;
		F.Gasket = RodNear;
		F.Nail = RodClose;
		break;
	case EListen::Pump:
		F.Whine = RodNear;
		F.Slip = RodClose;
		break;
	case EListen::Exhaust:
		F.Puff = RodNear;
		F.Spark = RodClose;
		F.Rich = RodClose;
		F.Gasket = RodClose;
		break;
	case EListen::Clutch:
		M.Layers = 1.0, M.LayersTone = 0.0;
		M.Release = RodNear;
		M.GearWhine = RodNear;
		break;
	case EListen::Air:
		M.Layers = 1.0, M.LayersTone = 0.0;
		M.AirLeak = RodNear;
		M.AirPump = RodClose;
		break;
	default: break;
	}
	return M;
}

FListenMix ListenToward(const FListenMix& From, const FListenMix& To, double Dt)
{
	const double K = 1.0 - std::exp(-std::max(Dt, 0.0) / RodEase);
	auto E = [K](double A, double B) { return A + (B - A) * K; };
	FListenMix M;
	M.Engine = E(From.Engine, To.Engine);
	M.Layers = E(From.Layers, To.Layers);
	// (The filters: from none, start at the top of hearing; a rod taken off opens it back up and then lets it go.)
	auto Tone = [&E](double Was, double Now)
	{
		const double A = Was > 0 ? Was : 20000.0, B = Now > 0 ? Now : 20000.0;
		const double T = std::exp(E(std::log(A), std::log(B)));
		return Now <= 0 && T > 19000.0 ? 0.0 : T;
	};
	M.Tone = Tone(From.Tone, To.Tone);
	M.LayersTone = Tone(From.LayersTone, To.LayersTone);
	const FFaultFocus &X = From.Faults, &Y = To.Faults;
	FFaultFocus& F = M.Faults;
	F.Knock = E(X.Knock, Y.Knock), F.Tap = E(X.Tap, Y.Tap), F.Whine = E(X.Whine, Y.Whine), F.Slip = E(X.Slip, Y.Slip);
	F.Hiss = E(X.Hiss, Y.Hiss), F.Puff = E(X.Puff, Y.Puff), F.Nail = E(X.Nail, Y.Nail), F.Gasket = E(X.Gasket, Y.Gasket);
	F.Spark = E(X.Spark, Y.Spark), F.Lean = E(X.Lean, Y.Lean), F.Rich = E(X.Rich, Y.Rich);
	M.Release = E(From.Release, To.Release), M.GearWhine = E(From.GearWhine, To.GearWhine);
	M.AirLeak = E(From.AirLeak, To.AirLeak), M.AirPump = E(From.AirPump, To.AirPump);
	return M;
}

void FRodMuffle::Run(float* Buf, int N)
{
	if (Hz <= 0)
	{
		if (G != 1.0)
			for (int i = 0; i < N; i++) Buf[i] = float(Buf[i] * G);
		Y1 = Y2 = 0;
		return;
	}
	// Two one-pole low-passes in a row: a soft 12 dB an octave, no ringing.
	const double A = 1.0 - std::exp(-2.0 * 3.14159265358979 * std::min(Hz, Rate * 0.45) / Rate);
	for (int i = 0; i < N; i++)
	{
		Y1 += (Buf[i] - Y1) * A;
		Y2 += (Y1 - Y2) * A;
		Buf[i] = float(Y2 * G);
	}
}
} // namespace DeadIronSim
