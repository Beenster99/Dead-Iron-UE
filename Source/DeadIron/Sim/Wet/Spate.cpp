#include "Wet/Spate.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace DeadIronSim
{
const FSpateConfig& SpateConfig()
{
	static const FSpateConfig C;
	return C;
}

EWaterClass WaterClassOf(const char* StreamKind)
{
	return (StreamKind && std::strcmp(StreamKind, "river") == 0) ? EWaterClass::River : EWaterClass::Burn;
}

void StepSpate(FSpate& S, double Rain, double WetOpen, double Dh, const FSpateConfig& C)
{
	if (!(Dh > 0)) return;
	Rain = std::min(1.0, std::max(0.0, Rain));
	WetOpen = std::min(1.0, std::max(0.0, WetOpen));
	const double Runoff = Rain * (C.RunoffDry + (1.0 - C.RunoffDry) * WetOpen);
	// Short substeps, each store stepped exactly with its inflow held at the mean over the substep,
	// so one long step and many short ones agree.
	const int N = std::max(1, int(std::ceil(Dh * 30.0)));
	const double H = Dh / N;
	for (int K = 0; K < (int)EWaterClass::Count; ++K)
	{
		const FSpateClass& P = C.Classes[K];
		const int Stores = std::min(SpateStores, std::max(1, P.Stores));
		const double A = std::exp(-H / P.Lag);
		for (int Step = 0; Step < N; ++Step)
		{
			double In = Runoff;
			for (int I = 0; I < Stores; ++I)
			{
				double& V = S.Store[K][I];
				const double Out0 = V / P.Lag;
				V = In * P.Lag + (V - In * P.Lag) * A;
				In = 0.5 * (Out0 + V / P.Lag);
			}
		}
	}
}

double RiseMetres(const FSpate& S, EWaterClass K, const FSpateConfig& C)
{
	const FSpateClass& P = C.Classes[(int)K];
	const int Last = std::min(SpateStores, std::max(1, P.Stores)) - 1;
	return P.Most * (1.0 - std::exp(-std::max(0.0, S.Store[(int)K][Last] / P.Lag) / P.Ease * 1.1));
}

double Flood01(const FSpate& S, EWaterClass K, const FSpateConfig& C)
{
	return RiseMetres(S, K, C) / C.Classes[(int)K].Most;
}

double FlowSpeed(const FSpate& S, EWaterClass K, const FSpateConfig& C)
{
	const FSpateClass& P = C.Classes[(int)K];
	return P.BaseFlow + (P.SpateFlow - P.BaseFlow) * RiseMetres(S, K, C) / P.Most;
}
} // namespace DeadIronSim
