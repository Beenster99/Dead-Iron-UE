#include "Gear/Gear.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronGear
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
}

const Kind* Table::Find(const std::string& Prop) const
{
	for (const Kind& K : Kinds)
		if (K.Prop == Prop) return &K;
	return nullptr;
}

bool ReadTable(const DeadIronSim::Json& J, Table& Out, std::string* Why)
{
	Out.Kinds.clear();
	const DeadIronSim::Json* Kinds = J.Get("kinds");
	if (!Kinds || !Kinds->IsObject() || Kinds->Size() == 0)
	{
		if (Why) *Why = "no \"kinds\"";
		return false;
	}
	for (const auto& It : Kinds->O)
	{
		Kind K;
		K.Prop = It.first;
		K.Name = It.second.Str("name");
		const std::string M = It.second.Str("move", "carry");
		if (K.Name.empty())
		{
			if (Why) *Why = K.Prop + ": no name";
			return false;
		}
		if (M == "carry") K.Move = EMove::Carry;
		else if (M == "push") K.Move = EMove::Push;
		else
		{
			if (Why) *Why = K.Prop + ": move is \"" + M + "\", not carry or push";
			return false;
		}
		K.Kg = It.second.Num("kg", K.Kg);
		K.Mat = It.second.Str("mat", K.Mat);
		K.bPhysics = It.second.Bool("physics", true);
		if (!(K.Kg > 0.0) || K.Kg > 5000.0)
		{
			if (Why) *Why = K.Prop + ": kg must be over 0 and under 5000";
			return false;
		}
		Out.Kinds.push_back(K);
	}
	return true;
}

double StepReach(double Now, int NotchesFurther) { return std::clamp(Now + NotchesFurther * ReachStep, ReachMin, ReachMax); }

double SquareAhead(double HalfDepth, double Reach) { return ArmCm + std::max(0.0, HalfDepth) + std::clamp(Reach, ReachMin, ReachMax); }

bool HostCanPutDown(double Dx, double Dy, double Dz, double HalfDepth)
{
	const double Far = SquareAhead(std::min(HalfDepth, 150.0), ReachMax) + 40.0;
	return std::sqrt(Dx * Dx + Dy * Dy) <= Far && std::fabs(Dz) <= 250.0;
}

bool CanReachShelf(double Dx, double Dy, double Dz) { return std::sqrt(Dx * Dx + Dy * Dy) <= ShelfReach && Dz >= -5.0 && Dz <= ShelfTop; }

GroundRest RestOnGround(const std::vector<double>& Heights)
{
	GroundRest R;
	if (Heights.empty()) return R;
	double Lo = Heights[0], Hi = Heights[0];
	for (const double H : Heights)
	{
		Lo = std::min(Lo, H);
		Hi = std::max(Hi, H);
	}
	R.Z = Hi;
	R.Spread = Hi - Lo;
	R.bOk = R.Spread <= RoughMostCm;
	return R;
}

ShelfSpot OnBoard(double Along, double Deep, double HalfWide, double HalfDeep, double HalfX, double HalfY, double YawToRack)
{
	ShelfSpot Out;
	const double Room = HalfWide - ShelfUpright;
	// The nearest quarter turn; lengthways along the rack (0, 180) its X runs along it.
	int Quarter = static_cast<int>(std::lround(YawToRack / 90.0));
	const auto HalfAlong = [&](int Q) { return (Q % 2 == 0) ? HalfX : HalfY; };
	const auto HalfAcross = [&](int Q) { return (Q % 2 == 0) ? HalfY : HalfX; };
	const auto Fits = [&](int Q) { return HalfAlong(Q) <= Room && HalfAcross(Q) <= HalfDeep + ShelfOverhang; };
	if (!Fits(Quarter) && Fits(Quarter + 1)) ++Quarter;
	Out.bFits = Fits(Quarter);
	Out.YawToRack = Quarter * 90.0;
	const double A = std::max(0.0, Room - HalfAlong(Quarter)), D = std::max(0.0, HalfDeep - HalfAcross(Quarter));
	Out.Along = std::clamp(Along, -A, A);
	Out.Deep = std::clamp(Deep, -D, D);
	return Out;
}

double Wrap(double Deg)
{
	double D = std::fmod(Deg + 180.0, 360.0);
	if (D < 0) D += 360.0;
	return D - 180.0;
}

Pose PushedAt(const Pose& Pusher, double HalfDepth, double Reach, double KeepYaw)
{
	const double A = Pusher.Yaw * Pi / 180.0;
	const double Ahead = ArmCm + std::max(0.0, HalfDepth) + std::clamp(Reach, PushReachMin, PushReachMax);
	return Pose{Pusher.X + Ahead * std::cos(A), Pusher.Y + Ahead * std::sin(A), Wrap(Pusher.Yaw + KeepYaw)};
}

Pose Follow(const Pose& Now, const Pose& Want, double Dt)
{
	const double K = std::clamp(Dt * 8.0, 0.0, 1.0);
	const double R = std::clamp(Dt * 6.0, 0.0, 1.0);
	return Pose{Now.X + (Want.X - Now.X) * K, Now.Y + (Want.Y - Now.Y) * K, Wrap(Now.Yaw + Wrap(Want.Yaw - Now.Yaw) * R)};
}

double StepPushReach(double Now, int NotchesFurther) { return std::clamp(Now + NotchesFurther * ReachStep, PushReachMin, PushReachMax); }

double StepStandRaise(double Now, int NotchesUp)
{
	const double Notch = std::round(Now / StandRaiseStep);
	return std::clamp((Notch + NotchesUp) * StandRaiseStep, 0.0, StandRaiseMax);
}

double StandRaiseUnder(double Gap)
{
	// (Half a centimetre under her: set just touching, never into her.)
	if (Gap < 0.5) return -1.0;
	return std::min(StandRaiseMax, std::floor((Gap - 0.5) / StandRaiseStep) * StandRaiseStep);
}
} // namespace DeadIronGear
