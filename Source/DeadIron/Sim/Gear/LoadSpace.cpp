#include "Gear/LoadSpace.h"

#include <algorithm>
#include <cmath>

namespace DeadIronGear
{
LoadAim AimOnRect(const LoadRect& R, const double Eye[3], const double Dir[3], double HX, double HY, double MaxAlong, double Slack)
{
	LoadAim Out;
	const double Len = std::sqrt(Dir[0] * Dir[0] + Dir[1] * Dir[1] + Dir[2] * Dir[2]);
	if (Len < 1e-9 || R.X1 <= R.X0 || R.Y1 <= R.Y0) return Out;
	const double Dz = Dir[2] / Len;
	if (std::fabs(Dz) < 1e-4) return Out;
	const double T = (R.Z - Eye[2]) / Dz;
	if (T <= 0.0 || T > MaxAlong) return Out;
	const double X = Eye[0] + Dir[0] / Len * T, Y = Eye[1] + Dir[1] / Len * T;
	if (X < R.X0 - Slack || X > R.X1 + Slack || Y < R.Y0 - Slack || Y > R.Y1 + Slack) return Out;
	Out.Hit = true;
	Out.Along = T;
	HX = std::max(0.0, HX);
	HY = std::max(0.0, HY);
	const bool FitsX = R.X1 - R.X0 >= 2.0 * HX, FitsY = R.Y1 - R.Y0 >= 2.0 * HY;
	Out.Fits = FitsX && FitsY;
	Out.X = FitsX ? std::clamp(X, R.X0 + HX, R.X1 - HX) : 0.5 * (R.X0 + R.X1);
	Out.Y = FitsY ? std::clamp(Y, R.Y0 + HY, R.Y1 - HY) : 0.5 * (R.Y0 + R.Y1);
	return Out;
}

double SquareToHer(double RelYaw) { return std::round(RelYaw / 90.0) * 90.0; }

void HalvesOnHer(double Ex, double Ey, double RelYaw, double& HX, double& HY)
{
	const double A = RelYaw * 3.14159265358979323846 / 180.0;
	const double C = std::fabs(std::cos(A)), S = std::fabs(std::sin(A));
	HX = C * Ex + S * Ey;
	HY = S * Ex + C * Ey;
}

double DistToRect(const LoadRect& R, double X, double Y)
{
	const double Dx = std::max({R.X0 - X, 0.0, X - R.X1});
	const double Dy = std::max({R.Y0 - Y, 0.0, Y - R.Y1});
	return std::sqrt(Dx * Dx + Dy * Dy);
}

bool CanReachFloor(double Dist) { return Dist <= FloorReach; }

bool CanReachRoof(double RoofAboveFeet, bool bLadder) { return bLadder || RoofAboveFeet <= RoofArm; }

bool OnRect(const LoadRect& R, double X, double Y, double Z, double Slack, double Up)
{
	return X >= R.X0 - Slack && X <= R.X1 + Slack && Y >= R.Y0 - Slack && Y <= R.Y1 + Slack && std::fabs(Z - R.Z) <= Up;
}
} // namespace DeadIronGear
