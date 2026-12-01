#include "Fix/Dipstick.h"

#include <algorithm>
#include <cmath>

namespace DeadIronFix
{
using DeadIronSim::Clamp;

double WetLength(double OilMark) { return Clamp(OilMark, 0.0, 1.15) * Dip::Full; }

const char* MarkWords(double OilMark)
{
	const double W = WetLength(OilMark);
	if (W < 0.2) return "Dry: no oil on the stick";
	if (W < Dip::Low) return "Under the low mark";
	if (W < Dip::Full - 0.6) return "Between the marks";
	if (W <= Dip::Full + 0.6) return "At the full mark";
	return "Over the full mark";
}

void OilColour(double Dirt, double& R, double& G, double& B)
{
	// Dead Iron's FRESH 0x9a6a1c to OLD 0x120d07, by the square root of its age.
	const double T = std::sqrt(Clamp(Dirt, 0.0, 1.0));
	R = DeadIronSim::Lerp(0x9a / 255.0, 0x12 / 255.0, T);
	G = DeadIronSim::Lerp(0x6a / 255.0, 0x0d / 255.0, T);
	B = DeadIronSim::Lerp(0x1c / 255.0, 0x07 / 255.0, T);
}

double StepOut(double Out, bool bWantOut, double Dt)
{
	const double Step = std::max(0.0, Dt) / Dip::PullTime;
	return Clamp(bWantOut ? Out + Step : Out - Step, 0.0, 1.0);
}

namespace
{
double Smooth(double T)
{
	T = Clamp(T, 0.0, 1.0);
	return T * T * (3.0 - 2.0 * T);
}
} // namespace

DipPose PoseAt(double Out, const V3& Top, const V3& InUp, const V3& ToViewer)
{
	const V3 Up = InUp.Normalized();
	// Toward the viewer, level (across Up); no viewer, any level way.
	V3 To = ToViewer - Up * ToViewer.Dot(Up);
	if (To.LengthSq() < 1e-6) To = std::fabs(Up.x) < 0.9 ? V3(1, 0, 0) - Up * Up.x : V3(0, 1, 0) - Up * Up.y;
	To = To.Normalized();
	const V3 Side = Up.Cross(To).Normalized();
	Out = Clamp(Out, 0.0, 1.0);
	// Home: the ring sits on the tube's mouth, the blade down it.
	DipPose P;
	const double Pull = Smooth(Out / Dip::PullShare);
	const V3 Lifted = Top + Up * ((Dip::Length + Dip::Clear) * Pull);
	P.Root = Lifted;
	P.Along = Up;
	P.Face = To;
	if (Out <= Dip::PullShare) return P;
	// Then turned side on and tipped, foot down, held toward the viewer: the blade's foot (where the oil
	// is) swings out to the side so its whole length shows.
	const double Turn = Smooth((Out - Dip::PullShare) / (1.0 - Dip::PullShare));
	const V3 Held = Lifted + To * (Dip::Toward * Turn) - Up * (Dip::Length * 0.35 * Turn);
	// Along (foot to ring) when held: up a little and across, so the foot is lower and to the side.
	const V3 AlongHeld = (Side * -std::cos(Dip::Tip) + Up * std::sin(Dip::Tip)).Normalized();
	const V3 A = (Up * (1.0 - Turn) + AlongHeld * Turn).Normalized();
	// The flat side keeps facing the viewer, square to Along.
	V3 F = To - A * To.Dot(A);
	F = F.LengthSq() > 1e-9 ? F.Normalized() : To;
	// (The ring is what's held: the blade turns about it.)
	P.Root = Held;
	P.Along = A;
	P.Face = F;
	return P;
}
} // namespace DeadIronFix
