#include "Dash/CabGrip.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Cab.h"

namespace DeadIronDash
{
EGrip GripOf(const std::string& Id)
{
	if (Id == "master" || Id == "stop" || Id == "lamps" || Id == "workLights" || Id == "heater" || Id == "blade" || Id == "spade" || Id == "cabLight" || Id == "wipers") return EGrip::Click;
	if (Id == "starter") return EGrip::Held;
	if (Id == "gear" || Id == "range" || Id == "fourWD" || Id == "diffLock" || Id == "handbrake" || Id == "handThrottle" || Id == "winch" ||
		Id == "ctis" || Id == "leverL" || Id == "leverR")
		return EGrip::Lever;
	if (Id == "wheel") return EGrip::Wheel;
	return EGrip::None;
}

LeverGrip TakeLever(int Notch, int Last, int Home)
{
	LeverGrip G;
	G.Last = std::max(0, Last);
	G.Start = std::clamp(Notch, 0, G.Last);
	G.Home = Home;
	return G;
}

int DragLever(LeverGrip& G, double Back, const GripTuning& T)
{
	G.Pulled += Back;
	if (std::fabs(G.Pulled) > T.Still) G.bMoved = true;
	const int Steps = int(std::lround(G.Pulled / std::max(1e-6, T.Notch)));
	return std::clamp(G.Start + Steps, 0, G.Last);
}

int LetGoLever(const LeverGrip& G, bool bBackClick, const GripTuning& T)
{
	if (G.Home >= 0) return std::clamp(G.Home, 0, G.Last);
	if (G.bMoved)
	{
		const int Steps = int(std::lround(G.Pulled / std::max(1e-6, T.Notch)));
		return std::clamp(G.Start + Steps, 0, G.Last);
	}
	// A click: a two-place lever goes over; a longer one a notch (back with the back click).
	if (G.Last == 1) return 1 - G.Start;
	return std::clamp(G.Start + (bBackClick ? 1 : -1), 0, G.Last);
}

double SteerDrag(double Steer, double Across, const GripTuning& T)
{
	return std::clamp(Steer + Across * T.Steer, -1.0, 1.0);
}

bool PickWheel(const DeadIronSim::CabSeat& Seat, const V3& From, const V3& Dir, double& Along)
{
	const DeadIronSim::CabWheel& W = Seat.Wheel;
	if (!W.bHas) return false;
	const V3 N = W.Face();
	const double Facing = Dir.Dot(N);
	if (std::fabs(Facing) < 1e-6) return false;
	const double T = (W.Centre - From).Dot(N) / Facing;
	if (T <= 0.0 || T > 1.6) return false;
	const V3 Hit = From + Dir * T;
	const double R = (Hit - W.Centre).Length();
	// Its rim and spokes, and a hand's width round the rim (the boss in the middle is the horn's).
	if (R < W.Radius * 0.3 || R > W.Radius + 0.06) return false;
	Along = T;
	return true;
}

double ChaseZoom(double Zoom, double Notches, const ChaseTuning& T)
{
	return std::clamp(Zoom * std::pow(T.Step, Notches), T.Near, T.Far);
}

double ChaseZoomHeld(double Zoom, int Dir, double Dt, const ChaseTuning& T)
{
	return std::clamp(Zoom * std::exp(double(Dir) * T.HeldRate * Dt), T.Near, T.Far);
}

double SettleAngle(double Now, double Want, double Idle, double Dt, const ChaseTuning& T)
{
	if (Idle < T.Wait || Dt <= 0.0) return Now;
	double D = std::fmod(Want - Now, 360.0);
	if (D > 180.0) D -= 360.0;
	if (D < -180.0) D += 360.0;
	return Now + D * (1.0 - std::exp(-T.Rate * Dt));
}
} // namespace DeadIronDash
