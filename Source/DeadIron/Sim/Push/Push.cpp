#include "Push/Push.h"

#include <algorithm>
#include <cmath>

namespace DeadIronPush
{
double MassOf(const TruckState& S)
{
	const double Kind = S.Spec ? S.Spec->Mass : 0.0;
	return std::max(1.0, Kind - S.MassOff + S.Cargo);
}

int Needed(const VehicleSpec& Spec, double MassKg)
{
	if (Spec.Tracked || Spec.Trailer || MassKg > MostKg) return 0;
	return MassKg <= SmallKg ? 1 : 2;
}

EPlace PlaceAt(bool bInShed, double Soft)
{
	if (bInShed) return EPlace::Shed;
	return Soft >= SoftFrom ? EPlace::Soft : EPlace::Yard;
}

double SoftUnder(const TruckState& S)
{
	double Sum = 0;
	int N = 0;
	for (const DeadIronSim::WheelState& W : S.Wheels)
		if (W.Contact)
		{
			Sum += W.Soft;
			++N;
		}
	return N ? Sum / N : 0.0;
}

double DigIn(double Soft) { return 1.0 + Dig * std::clamp(std::isfinite(Soft) ? Soft : 0.0, 0.0, 1.0); }

// Her handbrake as it holds her: a truck's lever is all or nothing, a car's holds once it is past half way
// (Sim/Vehicle/Hitch.cpp reads it the same way).
static bool HandbrakeHolds(const TruckState& S) { return S.Handbrake && (S.HandPull < 0 || S.HandPull > 0.5); }

EWhy Check(const TruckState& S, int Pushing)
{
	if (!S.Spec) return EWhy::Never;
	const int Want = Needed(*S.Spec, MassOf(S));
	if (Want == 0) return EWhy::Never;
	if (HandbrakeHolds(S)) return EWhy::Handbrake;
	if (Pushing < Want) return EWhy::TooHeavy;
	return EWhy::Ok;
}

double ShoveN(const TruckState& S, double Soft)
{
	if (!S.Spec) return 0.0;
	const double M = MassOf(S);
	const int Want = Needed(*S.Spec, M);
	return Want > 0 ? M * G * Share * DigIn(Soft) / Want : 0.0;
}

EWhy Forces(const TruckState& S, const std::vector<Pusher>& Ps, double Soft, std::vector<OutsideForce>& Out)
{
	const EWhy Why = Check(S, int(Ps.size()));
	if (Why != EWhy::Ok) return Why;
	const double N = ShoveN(S, Soft);
	for (const Pusher& P : Ps)
	{
		V3 D(P.Dir.x, 0.0, P.Dir.z);
		const double L = D.Length();
		const double E = std::clamp(P.Effort, 0.0, 1.0);
		if (L < 1e-6 || E <= 0.0) continue;
		D = D * (1.0 / L);
		// Less as she goes their way: they can't shove harder than they walk.
		const double Along = S.Vel.x * D.x + S.Vel.z * D.z;
		const double Fade = std::clamp(1.0 - Along / Pace, 0.0, 1.0);
		if (Fade <= 0.0) continue;
		Out.push_back({D * (N * E * Fade), P.At});
	}
	return EWhy::Ok;
}
} // namespace DeadIronPush
