#include "Dash/Levers.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Cab.h"
#include "Vehicle/SimJson.h"

namespace DeadIronDash
{
using DeadIronSim::Json;

static V3 LeverDesignOfGltf(const Json* A, const V3& Fallback)
{
	// glTF (x left, y up, z forward) to her design frame (x right, y up, -z forward).
	if (!A || A->Size() < 3) return Fallback;
	return V3(-A->At(0), A->At(1), -A->At(2));
}

bool ReadLevers(const Json& Vehicle, std::vector<CabLever>& Out)
{
	Out.clear();
	const Json* List = Vehicle.Get("levers");
	if (!List) return false;
	for (size_t i = 0; i < List->Size(); i++)
	{
		const Json& J = List->A[i];
		CabLever L;
		L.Id = J.Str("id");
		L.Mesh = J.Str("mesh", "lever_" + L.Id);
		const std::string C = J.Str("control");
		L.Control = C == "stick" ? ELever::Stick : C == "carHandbrake" ? ELever::CarHandbrake : C == "steer" ? ELever::Steer : C == "pull" ? ELever::Pull : ELever::Notch;
		L.Pivot = LeverDesignOfGltf(J.Get("pivot"), V3());
		if (const Json* Ax = J.Get("axes"))
		{
			L.X = LeverDesignOfGltf(Ax->Get("x"), L.X).Normalized();
			L.Y = LeverDesignOfGltf(Ax->Get("y"), L.Y).Normalized();
			L.Z = LeverDesignOfGltf(Ax->Get("z"), L.Z).Normalized();
		}
		if (const Json* N = J.Get("notches"))
			for (size_t k = 0; k < N->Size(); k++) L.Notches.emplace_back(N->A[k].Num("value"), N->A[k].Num("angle"));
		L.Home = int(J.Num("home", -1));
		L.PlaneAngle = J.Num("planeAngle", L.PlaneAngle);
		L.DepthAngle = J.Num("depthAngle", L.DepthAngle);
		L.Forward = int(J.Num("forward", L.Forward));
		L.Rest = J.Num("rest", 0.0);
		L.Top = J.Num("top", 0.0);
		L.Back = J.Num("back", 0.0);
		L.Side = int(J.Num("side", 0));
		L.Travel = J.Num("travel", 0.0);
		L.bSwitch = J.Bool("switch", L.Control == ELever::Pull);
		if (L.Id.empty()) continue;
		Out.push_back(L);
	}
	return true;
}

bool ReadLeversFile(const std::string& Path, std::vector<CabLever>& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return ReadLevers(J, Out);
}

const CabLever* FindLever(const std::vector<CabLever>& Levers, const std::string& Id)
{
	for (const CabLever& L : Levers)
		if (L.Id == Id) return &L;
	return nullptr;
}

void GearSlot(int Forward, int Gear, double& Plane, double& Depth)
{
	Gear = std::clamp(Gear, -1, std::max(1, Forward));
	if (Gear < 0)
	{
		Plane = -1.0;
		Depth = 1.0;
	}
	else if (Gear == 0)
	{
		Plane = 0.0;
		Depth = 0.0;
	}
	else
	{
		Plane = double((Gear - 1) / 2);
		Depth = Gear % 2 ? 1.0 : -1.0;
	}
}

LeverPose PoseFor(const CabLever& L, double Value)
{
	LeverPose P;
	switch (L.Control)
	{
	case ELever::Stick:
		GearSlot(L.Forward, int(std::lround(Value)), P.Plane, P.Depth);
		break;
	case ELever::CarHandbrake:
		P.Angle = L.Rest + (L.Top - L.Rest) * std::clamp(Value, 0.0, 1.0);
		break;
	case ELever::Steer:
		P.Angle = L.Rest + (L.Back - L.Rest) * std::clamp(Value, 0.0, 1.0);
		break;
	case ELever::Pull:
		P.Slide = L.Travel * std::clamp(Value, 0.0, 1.0);
		break;
	case ELever::Notch:
	{
		if (L.Notches.empty()) break;
		// By value (the notches may run either way): the notch it is at, or between the two either side.
		std::vector<std::pair<double, double>> N = L.Notches;
		std::sort(N.begin(), N.end());
		if (Value <= N.front().first)
			P.Angle = N.front().second;
		else if (Value >= N.back().first)
			P.Angle = N.back().second;
		else
			for (size_t i = 1; i < N.size(); i++)
				if (Value <= N[i].first)
				{
					const double Span = N[i].first - N[i - 1].first;
					const double T = Span > 1e-9 ? (Value - N[i - 1].first) / Span : 1.0;
					P.Angle = N[i - 1].second + (N[i].second - N[i - 1].second) * T;
					break;
				}
		break;
	}
	}
	return P;
}

static double LeverToward(double Now, double Want, double Step)
{
	if (std::fabs(Want - Now) <= Step) return Want;
	return Now + (Want > Now ? Step : -Step);
}

LeverPose StepPose(const CabLever& L, const LeverPose& Now, const LeverPose& Want, double Dt, const LeverTuning& T)
{
	if (Dt <= 0.0) return Now;
	LeverPose P = Now;
	if (L.Control != ELever::Stick)
	{
		P.Angle = LeverToward(Now.Angle, Want.Angle, T.Turn * Dt);
		P.Slide = LeverToward(Now.Slide, Want.Slide, T.Slide * Dt);
		return P;
	}
	// Through the gate: out of its slot to the crossway, across, then into the slot it is going to.
	const double Step = T.Gate * Dt;
	if (std::fabs(Now.Plane - Want.Plane) > 1e-6)
	{
		if (std::fabs(Now.Depth) > 1e-6)
			P.Depth = LeverToward(Now.Depth, 0.0, Step);
		else
			P.Plane = LeverToward(Now.Plane, Want.Plane, Step);
		return P;
	}
	P.Depth = LeverToward(Now.Depth, Want.Depth, Step);
	return P;
}

// three.js Quaternion.setFromUnitVectors.
static Quat LeverFromUnitVectors(const V3& From, const V3& To)
{
	double R = From.Dot(To) + 1.0;
	Quat Q;
	if (R < 1e-8)
	{
		R = 0.0;
		if (std::fabs(From.x) > std::fabs(From.z))
			Q = Quat(-From.y, From.x, 0.0, R);
		else
			Q = Quat(0.0, -From.z, From.y, R);
	}
	else
	{
		const V3 C = From.Cross(To);
		Q = Quat(C.x, C.y, C.z, R);
	}
	return Q.Normalized();
}

V3 LeverSlide(const CabLever& L, const LeverPose& Pose)
{
	return L.Control == ELever::Pull ? L.Y * Pose.Slide : V3();
}

Quat LeverTurn(const CabLever& L, const LeverPose& Pose)
{
	if (L.Control == ELever::Pull) return Quat();
	if (L.Control != ELever::Stick) return Quat::FromAxisAngle(L.X, Pose.Angle);
	// Dead Iron's GearStick.dir, in its own axes: across leans it toward +x, forward toward -z.
	const double Ax = Pose.Plane * L.PlaneAngle;
	const double Az = -Pose.Depth * L.DepthAngle;
	const V3 Local = V3(std::sin(Ax), std::cos(Ax) * std::cos(Az), std::cos(Ax) * std::sin(Az)).Normalized();
	const V3 Dir = (L.X * Local.x + L.Y * Local.y + L.Z * Local.z).Normalized();
	return LeverFromUnitVectors(L.Y, Dir);
}

double TurnAngle(const Quat& Q)
{
	return 2.0 * std::acos(std::clamp(std::fabs(Q.w), 0.0, 1.0));
}

void LiveLever(DeadIronSim::CabControl& C, const V3& RestAt, const CabLever& L, const LeverPose& Pose)
{
	if ((L.Control != ELever::Notch && L.Control != ELever::Stick) || L.bSwitch) return;
	C.Base = L.Pivot;
	C.At = L.Pivot + (RestAt - L.Pivot).Rotated(LeverTurn(L, Pose));
	C.Reach = KnobReach;
	C.bShaft = true;
}
} // namespace DeadIronDash
