#include "Map/YardRig.h"

#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
bool FYardFrame::Read(const std::string& FeaturesPath, std::string* Error)
{
	Json J;
	std::string E;
	if (!Json::ParseFile(FeaturesPath, J, &E))
	{
		if (Error) *Error = FeaturesPath + ": " + E;
		return false;
	}
	const Json* Sites = J.Get("sites");
	const Json* Yard = Sites ? Sites->Get("yard") : nullptr;
	const Json* Start = J.Get("start");
	if (!Yard || !Start)
	{
		if (Error) *Error = FeaturesPath + " has no sites.yard or start";
		return false;
	}
	X = Yard->Num("x"), Z = Yard->Num("z"), Y = Yard->Num("y");
	Yaw = Start->Num("yaw");
	return true;
}

double FYardFrame::OutYawDeg() const
{
	// The way out, sim (x, z) = (-sin yaw, -cos yaw); Unreal x = sim x, y = sim z (Tools/map/ue_build_estate.py starts()).
	const double Pi = 3.14159265358979323846;
	return std::atan2(-std::cos(Yaw), -std::sin(Yaw)) * 180.0 / Pi;
}

FRigPlace CarryRig(const FYardFrame& From, const FYardFrame& To, const FRigPlace& P)
{
	const double Pi = 3.14159265358979323846;
	const double Turn = To.OutYawDeg() - From.OutYawDeg();
	const double C = std::cos(Turn * Pi / 180.0), S = std::sin(Turn * Pi / 180.0);
	const double Dx = P.X - From.X * 100.0, Dy = P.Y - From.Z * 100.0;
	FRigPlace Out;
	Out.X = To.X * 100.0 + Dx * C - Dy * S;
	Out.Y = To.Z * 100.0 + Dx * S + Dy * C;
	Out.Z = P.Z + (To.Y - From.Y) * 100.0;
	Out.YawDeg = std::remainder(P.YawDeg + Turn, 360.0);
	return Out;
}
} // namespace DeadIronSim
