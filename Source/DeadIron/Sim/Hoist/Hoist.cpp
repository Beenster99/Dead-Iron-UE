#include "Hoist/Hoist.h"

#include <algorithm>
#include <cmath>

namespace DeadIronHoist
{
using DeadIronSim::OutsideForce;
using DeadIronSim::TruckSim;
using DeadIronSim::TruckState;
using DeadIronSim::VehicleSpec;

namespace
{
constexpr double G = 9.81;

double Toward(double V, double Want, double Most)
{
	if (V < Want) return std::min(Want, V + Most);
	return std::max(Want, V - Most);
}

// The pendulum's length: the chain and the hook block below its exit.
double SwingLength(const Spec& S, const State& St) { return std::max(0.2, St.Chain + S.HookBelow); }
} // namespace

void Step(const Spec& S, State& St, const Input& In, double Dt, bool bFree)
{
	if (!(Dt > 0)) return;
	// The trolley: soft start and stop, held at its end stops.
	const double OldVx = St.Vx;
	St.Vx = Toward(St.Vx, double(std::clamp(In.Travel, -1, 1)) * S.TravelSpeed, S.TravelAccel * Dt);
	St.X += St.Vx * Dt;
	St.AtEnd = false;
	if (St.X <= S.RailMin)
	{
		St.X = S.RailMin;
		if (St.Vx < 0) St.Vx = 0;
		St.AtEnd = In.Travel < 0;
	}
	if (St.X >= S.RailMax)
	{
		St.X = S.RailMax;
		if (St.Vx > 0) St.Vx = 0;
		St.AtEnd = In.Travel > 0;
	}
	const double Ax = (St.Vx - OldVx) / Dt;

	// The bridge: the same along the shed, held at its end stops (none on a fixed runway).
	const double OldVz = St.Vz;
	if (S.BridgeMax > S.BridgeMin)
	{
		St.Vz = Toward(St.Vz, double(std::clamp(In.Bridge, -1, 1)) * S.BridgeSpeed, S.BridgeAccel * Dt);
		St.Z += St.Vz * Dt;
		if (St.Z <= S.BridgeMin)
		{
			St.Z = S.BridgeMin;
			if (St.Vz < 0) St.Vz = 0;
			St.AtEnd = St.AtEnd || In.Bridge < 0;
		}
		if (St.Z >= S.BridgeMax)
		{
			St.Z = S.BridgeMax;
			if (St.Vz > 0) St.Vz = 0;
			St.AtEnd = St.AtEnd || In.Bridge > 0;
		}
	}
	else
	{
		St.Z = S.BridgeMin;
		St.Vz = 0;
	}
	const double Az = (St.Vz - OldVz) / Dt;

	// The chain: the limiter refuses to lift over its rating (lowering is always allowed).
	const int Lift = std::clamp(In.Lift, -1, 1);
	St.Overloaded = Lift > 0 && St.LoadN > S.Overload * S.RatingKg * G;
	const double WantVc = St.Overloaded ? 0.0 : -double(Lift) * S.LiftSpeed;
	St.Vc = Toward(St.Vc, WantVc, S.LiftAccel * Dt);
	St.Chain += St.Vc * Dt;
	St.AtTop = St.AtBottom = false;
	if (St.Chain <= S.ChainMin)
	{
		St.Chain = S.ChainMin;
		if (St.Vc < 0) St.Vc = 0;
		St.AtTop = Lift > 0;
	}
	if (St.Chain >= S.ChainMax)
	{
		St.Chain = S.ChainMax;
		if (St.Vc > 0) St.Vc = 0;
		St.AtBottom = Lift < 0;
	}

	// The hook's swing: a pendulum from the chain's exit in both axes, along the beam kicked by the
	// trolley's starts and stops, across it by the bridge's, damped. Rigged to a truck, the legs hold it:
	// it settles straight.
	if (bFree)
	{
		const double L = SwingLength(S, St);
		const double W = std::sqrt(G / L);
		auto Pend = [&](double& A, double& V, double Acc0) {
			const double Acc = -(G / L) * std::sin(A) - (Acc0 / L) * std::cos(A) - 2.0 * S.SwingDamping * W * V;
			V += Acc * Dt;
			A += V * Dt;
			A = std::clamp(A, -0.6, 0.6);
		};
		Pend(St.Swing, St.SwingV, Ax);
		Pend(St.SwingZ, St.SwingZV, Az);
	}
	else
	{
		St.SwingV = St.SwingZV = 0;
		St.Swing *= std::max(0.0, 1.0 - 4.0 * Dt);
		St.SwingZ *= std::max(0.0, 1.0 - 4.0 * Dt);
	}
}

namespace
{
// Where a point Len below the chain's exit hangs with the swing in both axes.
V3 Hung(const Spec& S, const State& St, double Len)
{
	const double Sx = std::sin(St.Swing), Sz = std::sin(St.SwingZ);
	const double Down = std::sqrt(std::max(0.0, 1.0 - Sx * Sx - Sz * Sz));
	return V3(St.X + Len * Sx, -S.BodyDrop - Len * Down, St.Z + Len * Sz);
}
} // namespace

V3 ChainEndLocal(const Spec& S, const State& St)
{
	return Hung(S, St, St.Chain);
}

V3 HookLocal(const Spec& S, const State& St)
{
	return Hung(S, St, St.Chain + S.HookBelow);
}

V3 HookVelLocal(const State& St) { return V3(St.Vx, -St.Vc, St.Vz); }

const char* RigName(ERig R)
{
	switch (R)
	{
	case ERig::Front: return "her front bumper";
	case ERig::Rear: return "her back bumper";
	case ERig::Whole: return "her frame, over both axles";
	default: return "";
	}
}

std::vector<V3> RigPoints(const VehicleSpec& T, ERig R)
{
	// Her bumpers' ends (the rub line's ends, Dead Iron's body.rub): -z is forward. The whole-truck sling
	// takes her frame rails over her front and last axles instead (shorter legs, and she hangs level
	// whatever her overhangs).
	const double Front = std::min(T.Body.RubEnds0, T.Body.RubEnds1);
	const double Back = std::max(T.Body.RubEnds0, T.Body.RubEnds1);
	const double X = 0.6 * T.Body.RubHalf, Y = T.Body.RubY;
	std::vector<V3> P;
	if (R == ERig::Front)
	{
		P.push_back(V3(-X, Y, Front));
		P.push_back(V3(X, Y, Front));
	}
	else if (R == ERig::Rear)
	{
		P.push_back(V3(-X, Y, Back));
		P.push_back(V3(X, Y, Back));
	}
	else if (R == ERig::Whole)
	{
		const double Last = T.HasRear2 ? std::max(T.Rear.Z, T.Rear2.Z) : T.Rear.Z;
		for (double Z : {T.Front.Z, Last})
		{
			P.push_back(V3(-X, Y, Z));
			P.push_back(V3(X, Y, Z));
		}
	}
	return P;
}

Reach EyeReach() { return Reach{0.6, 0.25, 1.2}; }
Reach BumperReach() { return Reach{1.0, 0.3, 1.8}; }

bool EyeBeforeBumper(const V3& Eye, const V3& Bumper, const V3& Hook)
{
	const double Ex = Eye.x - Bumper.x, Ez = Eye.z - Bumper.z, L2 = Ex * Ex + Ez * Ez;
	if (L2 < 1e-6) return true;
	return ((Hook.x - Bumper.x) * Ex + (Hook.z - Bumper.z) * Ez) / L2 >= EyeFirst;
}

namespace
{
double Flat(const V3& A, const V3& B) { return std::sqrt((A.x - B.x) * (A.x - B.x) + (A.z - B.z) * (A.z - B.z)); }
// How far the hook's height is outside the band over the point (+ too low, - too high).
double UpMiss(const V3& Point, const V3& Hook, const Reach& R)
{
	const double Dy = Hook.y - Point.y;
	if (Dy < -R.Below) return -R.Below - Dy;
	if (Dy > R.Above) return R.Above - Dy;
	return 0.0;
}
} // namespace

bool InReach(const V3& Point, const V3& Hook, const Reach& R) { return Flat(Point, Hook) <= R.Across && UpMiss(Point, Hook, R) == 0.0; }

double ReachMiss(const V3& Point, const V3& Hook, const Reach& R)
{
	const double H = std::max(0.0, Flat(Point, Hook) - R.Across), U = UpMiss(Point, Hook, R);
	return std::sqrt(H * H + U * U);
}

Miss MissFor(const V3& Point, const V3& Hook, const Reach& R, const V3& RailDir)
{
	Miss M;
	const double Dx = Point.x - Hook.x, Dz = Point.z - Hook.z;
	const double L = std::sqrt(RailDir.x * RailDir.x + RailDir.z * RailDir.z);
	const double Ux = L > 1e-9 ? RailDir.x / L : 1.0, Uz = L > 1e-9 ? RailDir.z / L : 0.0;
	M.Along = Dx * Ux + Dz * Uz;
	M.Side = -Dx * Uz + Dz * Ux;
	M.Across = std::max(0.0, std::fabs(M.Side) - R.Across);
	// (Once over it, take the hook to the middle of its band, or just into it from outside.)
	const double U = UpMiss(Point, Hook, R);
	M.Up = U > 0 ? U + 0.05 : (U < 0 ? U - 0.1 : 0.0);
	return M;
}

V3 BumperMiddle(const VehicleSpec& T, bool bFront)
{
	return V3(0, T.Body.RubY, bFront ? std::min(T.Body.RubEnds0, T.Body.RubEnds1) : std::max(T.Body.RubEnds0, T.Body.RubEnds1));
}

ERig RigNear(const TruckSim& Sim, const TruckState& S, const V3& Hook, double WholeAbove, bool bNoFront)
{
	const VehicleSpec& T = Sim.Spec();
	const double Front = std::min(T.Body.RubEnds0, T.Body.RubEnds1);
	const double Back = std::max(T.Body.RubEnds0, T.Body.RubEnds1);
	const V3 F = Sim.DesignToWorld(S, BumperMiddle(T, true));
	const V3 B = Sim.DesignToWorld(S, BumperMiddle(T, false));
	const Reach R = BumperReach();
	const bool bF = !bNoFront && InReach(F, Hook, R), bB = InReach(B, Hook, R);
	if (bF && (!bB || Flat(F, Hook) <= Flat(B, Hook))) return ERig::Front;
	if (bB) return ERig::Rear;
	// Over her middle (her centre of mass), above her roof.
	double Top = T.Body.RubY;
	for (const V3& P : T.Body.Points) Top = std::max(Top, P.y);
	const V3 Roof = Sim.DesignToWorld(S, V3(0, Top, 0.5 * (Front + Back)));
	const double Dx = Hook.x - S.Pos.x, Dz = Hook.z - S.Pos.z;
	const double Above = Hook.y - Roof.y;
	if (std::sqrt(Dx * Dx + Dz * Dz) <= 1.2 && Above >= 0.1 && Above <= WholeAbove) return ERig::Whole;
	return ERig::None;
}

void RigWorld(const TruckSim& Sim, const TruckState& S, const Rig& R, std::vector<V3>& Out)
{
	Out.clear();
	for (const V3& P : R.Points) Out.push_back(Sim.DesignToWorld(S, P));
}

Rig MakeRig(const TruckSim& Sim, const TruckState& S, ERig Kind, const V3& Hook)
{
	Rig R;
	R.Kind = Kind;
	R.Points = RigPoints(Sim.Spec(), Kind);
	std::vector<V3> W;
	RigWorld(Sim, S, R, W);
	for (const V3& P : W) R.Legs.push_back((P - Hook).Length() + 0.05);
	return R;
}

double RigForces(const Spec& Sp, const TruckSim& Sim, const TruckState& S, const Rig& R, const V3& Hook, const V3& HookVel, std::vector<OutsideForce>& Out)
{
	if (R.Kind == ERig::None || R.Points.empty()) return 0;
	// Stiff enough that a pair of legs holding all of her gives Stretch; damped at Damping of critical
	// for her share on each leg. (At the truck sim's 240 Hz small steps that's well inside stable.)
	const double M = std::max(100.0, Sim.Spec().Mass);
	const double K = M * G / Sp.Stretch / 2.0;
	const double C = 2.0 * Sp.Damping * std::sqrt(K * M / double(R.Points.size()));
	double Total = 0;
	for (size_t i = 0; i < R.Points.size() && i < R.Legs.size(); i++)
	{
		const V3 At = Sim.DesignToWorld(S, R.Points[i]);
		const V3 D = At - Hook;
		const double Len = D.Length();
		if (Len < 1e-6) continue;
		const double Stretch = Len - R.Legs[i];
		if (Stretch <= 0) continue;
		const V3 N = D * (1.0 / Len);
		const V3 PointVel = S.Vel + S.AngVel.Cross(At - S.Pos);
		const double Rate = (PointVel - HookVel).Dot(N);
		const double Tension = std::max(0.0, K * Stretch + C * Rate);
		if (Tension <= 0) continue;
		// And a little drag across the leg (the chain's links rubbing, the air), so a load hung free
		// settles in a few swings instead of swinging on.
		const V3 Across = (PointVel - HookVel) - N * Rate;
		Out.push_back({N * -Tension - Across * (Sp.HangDrag * M / double(R.Points.size())), At});
		Total += Tension * std::max(0.0, -N.y);   // what the hook carries upward
	}
	return Total;
}

bool TearsOff(const Spec& S, double TensionN) { return TensionN > S.TearOff * S.RatingKg * G; }
} // namespace DeadIronHoist
