#include "Scrap/Skip.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Vehicle/SimJson.h"

namespace DeadIronScrap
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
double Rad(double D) { return D * Pi / 180.0; }
double Deg(double R) { return R * 180.0 / Pi; }
double Clamp01(double X) { return std::min(1.0, std::max(0.0, X)); }
// Eased 0..1 (a hydraulic ram starts and stops gently).
double Ease(double X)
{
	X = Clamp01(X);
	return X * X * (3.0 - 2.0 * X);
}
double Lerp(double A, double B, double X) { return A + (B - A) * X; }
double WrapDeg(double D)
{
	while (D > 180.0) D -= 360.0;
	while (D < -180.0) D += 360.0;
	return D;
}
P2 Bez(const P2& A, const P2& B, const P2& C, const P2& D, double U)
{
	const double V = 1.0 - U;
	const double a = V * V * V, b = 3 * V * V * U, c = 3 * V * U * U, d = U * U * U;
	return {a * A.X + b * B.X + c * C.X + d * D.X, a * A.Y + b * B.Y + c * C.Y + d * D.Y};
}
P2 BezD(const P2& A, const P2& B, const P2& C, const P2& D, double U)
{
	const double V = 1.0 - U;
	const double a = 3 * V * V, b = 6 * V * U, c = 3 * U * U;
	return {a * (B.X - A.X) + b * (C.X - B.X) + c * (D.X - C.X), a * (B.Y - A.Y) + b * (C.Y - B.Y) + c * (D.Y - C.Y)};
}
constexpr int Samples = 64;

void ReadPoses(const DeadIronSim::Json* A, std::vector<Pose>& Out)
{
	if (!A || !A->IsArray() || A->Size() < 2) return;
	std::vector<Pose> P;
	for (const DeadIronSim::Json& E : A->A)
		if (E.IsArray() && E.Size() >= 3) P.push_back({E.At(0), E.At(1), E.At(2)});
	if (P.size() >= 2) Out = P;
}
} // namespace

bool Tuning::Read(const DeadIronSim::Json& J, std::string* Why)
{
	if (!J.IsObject())
	{
		if (Why) *Why = "not an object";
		return false;
	}
	if (const DeadIronSim::Json* S = J.Get("skip"))
	{
		SkipShape& K = Skip;
		K.Length = S->Num("length", K.Length);
		K.Width = S->Num("width", K.Width);
		K.BaseLength = S->Num("baseLength", K.BaseLength);
		K.BaseWidth = S->Num("baseWidth", K.BaseWidth);
		K.Height = S->Num("height", K.Height);
		K.Floor = S->Num("floor", K.Floor);
		K.Skids = S->Num("skids", K.Skids);
		K.LugAlong = S->Num("lugAlong", K.LugAlong);
		K.LugUp = S->Num("lugUp", K.LugUp);
		K.LugOut = S->Num("lugOut", K.LugOut);
		K.MostKg = S->Num("mostKg", K.MostKg);
		K.Heap = S->Num("heap", K.Heap);
		K.Out = S->Num("out", K.Out);
	}
	if (const DeadIronSim::Json* L = J.Get("lorry"))
	{
		LorryShape& K = Lorry;
		if (const DeadIronSim::Json* P = L->Get("pivot"))
		{
			K.PivotX = P->At(0, K.PivotX);
			K.PivotZ = P->At(1, K.PivotZ);
		}
		if (const DeadIronSim::Json* P = L->Get("ramAnchor"))
		{
			K.RamAnchorX = P->At(0, K.RamAnchorX);
			K.RamAnchorZ = P->At(1, K.RamAnchorZ);
		}
		K.Arm = L->Num("arm", K.Arm);
		K.ArmSide = L->Num("armSide", K.ArmSide);
		K.ChainDrop = L->Num("chainDrop", K.ChainDrop);
		K.Theta0 = L->Num("theta0", K.Theta0);
		K.Theta1 = L->Num("theta1", K.Theta1);
		K.RestTheta = L->Num("restTheta", K.RestTheta);
		K.BedTop = L->Num("bedTop", K.BedTop);
		K.BedRear = L->Num("bedRear", K.BedRear);
		K.CabBack = L->Num("cabBack", K.CabBack);
		K.Front = L->Num("front", K.Front);
		K.Rear = L->Num("rear", K.Rear);
		K.FrontAxle = L->Num("frontAxle", K.FrontAxle);
		K.WheelR = L->Num("wheelR", K.WheelR);
		K.Track = L->Num("track", K.Track);
		K.Width = L->Num("width", K.Width);
		K.LegX = L->Num("legX", K.LegX);
		K.LegDrop = L->Num("legDrop", K.LegDrop);
		K.RamOnArm = L->Num("ramOnArm", K.RamOnArm);
		K.Drive = L->Num("drive", K.Drive);
		K.Turn = L->Num("turn", K.Turn);
		K.Back = L->Num("back", K.Back);
		K.Ramp = std::max(0.2, L->Num("ramp", K.Ramp));
		K.LegsTime = L->Num("legsTime", K.LegsTime);
		K.SwingTime = L->Num("swingTime", K.SwingTime);
		K.HookTime = L->Num("hookTime", K.HookTime);
		K.LiftTime = L->Num("liftTime", K.LiftTime);
		K.SettleTime = L->Num("settleTime", K.SettleTime);
	}
	if (const DeadIronSim::Json* C = J.Get("call"))
	{
		Wait = C->Num("wait", Wait);
		Away = C->Num("away", Away);
	}
	if (const DeadIronSim::Json* P = J.Get("path"))
	{
		ReadPoses(P->Get("in"), In);
		ReadPoses(P->Get("out"), Out);
	}
	return true;
}

// ---- money and room ---------------------------------------------------------------------------------------

int Pence(double Kg, double PerKg) { return std::max(0, int(std::floor(std::max(0.0, Kg) * std::max(0.0, PerKg) * 100.0 + 1e-6))); }

std::string Money(int P)
{
	char B[32];
	if (P < 100) std::snprintf(B, sizeof(B), "%dp", std::max(0, P));
	else if (P < 100000) std::snprintf(B, sizeof(B), "\xC2\xA3%d.%02d", P / 100, P % 100);
	else std::snprintf(B, sizeof(B), "\xC2\xA3%d,%03d.%02d", P / 100000, (P / 100) % 1000, P % 100);
	return B;
}

int PoundsPaid(int P) { return std::max(0, P) / 100; }

ERoom Room(const Tuning& T, double InKg, double Kg, double TopZ, bool bAway)
{
	if (bAway) return ERoom::Away;
	if (InKg + Kg > T.Skip.MostKg + 1e-6) return ERoom::TooHeavy;
	if (TopZ < 0.0 || TopZ > T.Skip.Height + T.Skip.Heap) return ERoom::NoSpace;
	return ERoom::Fits;
}

std::string RoomWords(const Tuning& T, ERoom R)
{
	char B[160];
	switch (R)
	{
	case ERoom::TooHeavy:
		std::snprintf(B, sizeof(B), "The skip can't take that: %.0f kg is all it holds. Call Mr Hughes to empty it", T.Skip.MostKg);
		return B;
	case ERoom::NoSpace: return "The skip is full to the top: call Mr Hughes to empty it";
	case ERoom::Away: return "The skip is going to Mr Hughes's yard: it will be back empty";
	default: return "";
	}
}

void InnerHalf(const Tuning& T, double Z, double& HalfY, double& HalfX)
{
	const SkipShape& S = T.Skip;
	const double U = Clamp01((Z - S.Skids) / std::max(1.0, S.Height - S.Skids));
	HalfY = Lerp(S.BaseLength, S.Length, U) * 0.5 - 0.6;
	HalfX = Lerp(S.BaseWidth, S.Width, U) * 0.5 - 0.6;
}

bool Inside(const Tuning& T, double X, double Y, double Z)
{
	if (Z < T.Skip.Floor - 2.0 || Z > T.Skip.Height + T.Skip.Heap) return false;
	double HY, HX;
	InnerHalf(T, std::min(Z, T.Skip.Height), HY, HX);
	return std::fabs(X) <= HX + 2.0 && std::fabs(Y) <= HY + 2.0;
}

// ---- the lorry --------------------------------------------------------------------------------------------

P2 Tip(const LorryShape& L, double Theta)
{
	const double A = Rad(Theta);
	return {L.PivotX - L.Arm * std::cos(A), L.PivotZ + L.Arm * std::sin(A)};
}

P2 SkipHung(const LorryShape& L, double Theta)
{
	// (Y here: the skip's bottom.) The chains hang straight down from the tips to the lugs, the skip level under them.
	const P2 T = Tip(L, Theta);
	return {T.X, T.Y - L.ChainDrop};
}

Pose PickPose(const LorryShape& L)
{
	// Facing away from the skip along -y (yaw -90), its pick point (the skip's middle, behind it) at the skip's home.
	const double Behind = -Tip(L, L.Theta0).X;
	return {0.0, -Behind, -90.0};
}

double LiftClearance(const LorryShape& L, const SkipShape& S, int N)
{
	double Least = 1e9;
	const double CabTop = 292.0;
	for (int i = 0; i <= N; ++i)
	{
		const double Th = Lerp(L.Theta0, L.Theta1, double(i) / N);
		const P2 C = SkipHung(L, Th);
		const double Zb = C.Y - S.LugUp;   // the skip's bottom
		// Its outline from below, along the lorry: the flat bottom, then each sloped end rising to the rim.
		for (int k = 0; k <= 60; ++k)
		{
			const double X = C.X - S.Length * 0.5 + S.Length * k / 60.0;
			const double Off = std::fabs(X - C.X);
			double Z = Zb;
			if (Off > S.BaseLength * 0.5) Z = Zb + S.Height * (Off - S.BaseLength * 0.5) / std::max(1.0, (S.Length - S.BaseLength) * 0.5);
			double Top = -1e9;
			if (X >= L.BedRear && X <= L.CabBack) Top = L.BedTop;
			else if (X > L.CabBack && X <= L.Front) Top = CabTop;
			if (Top > -1e8) Least = std::min(Least, Z - Top);
		}
	}
	return Least;
}

const char* PhaseName(EPhase P)
{
	switch (P)
	{
	case EPhase::Waiting: return "waiting";
	case EPhase::Coming: return "coming";
	case EPhase::Reversing: return "reversing";
	case EPhase::LegsDown: return "legs down";
	case EPhase::Swing: return "swing";
	case EPhase::Hook: return "hook";
	case EPhase::Lift: return "lift";
	case EPhase::LegsUp: return "legs up";
	case EPhase::Leaving: return "leaving";
	case EPhase::Gone: return "gone";
	case EPhase::Done: return "done";
	}
	return "?";
}

void Run::Path::Make(const std::vector<Pose>& Poses, bool bRev)
{
	Pieces.clear();
	bReverse = bRev;
	for (size_t i = 0; i + 1 < Poses.size(); ++i)
	{
		const Pose& P0 = Poses[i];
		const Pose& P1 = Poses[i + 1];
		// Each end's way of travel: its heading, or the back of it when reversing.
		const double H0 = Rad(P0.Yaw + (bRev ? 180.0 : 0.0)), H1 = Rad(P1.Yaw + (bRev ? 180.0 : 0.0));
		const double Chord = std::hypot(P1.X - P0.X, P1.Y - P0.Y);
		const double K = Chord * 0.39;
		Piece Pc;
		Pc.A = {P0.X, P0.Y};
		Pc.D = {P1.X, P1.Y};
		Pc.B = {P0.X + std::cos(H0) * K, P0.Y + std::sin(H0) * K};
		Pc.C = {P1.X - std::cos(H1) * K, P1.Y - std::sin(H1) * K};
		Pc.Lengths.resize(Samples + 1);
		double S = 0.0;
		P2 Prev = Pc.A;
		Pc.Lengths[0] = 0.0;
		for (int k = 1; k <= Samples; ++k)
		{
			const P2 Q = Bez(Pc.A, Pc.B, Pc.C, Pc.D, double(k) / Samples);
			S += std::hypot(Q.X - Prev.X, Q.Y - Prev.Y);
			Pc.Lengths[k] = S;
			Prev = Q;
		}
		Pieces.push_back(Pc);
	}
}

double Run::Path::Length() const
{
	double L = 0.0;
	for (const Piece& P : Pieces) L += P.Lengths.back();
	return L;
}

Pose Run::Path::At(double D) const
{
	if (Pieces.empty()) return {};
	D = std::max(0.0, D);
	for (size_t i = 0; i < Pieces.size(); ++i)
	{
		const Piece& P = Pieces[i];
		const double L = P.Lengths.back();
		if (D > L && i + 1 < Pieces.size())
		{
			D -= L;
			continue;
		}
		D = std::min(D, L);
		// The sample interval, then the curve's own parameter in it.
		const auto It = std::lower_bound(P.Lengths.begin(), P.Lengths.end(), D);
		const int k = std::max(1, int(It - P.Lengths.begin()));
		const double L0 = P.Lengths[k - 1], L1 = P.Lengths[std::min(k, Samples)];
		const double U = (double(k - 1) + (L1 > L0 ? (D - L0) / (L1 - L0) : 0.0)) / Samples;
		const P2 Q = Bez(P.A, P.B, P.C, P.D, U);
		const P2 V = BezD(P.A, P.B, P.C, P.D, std::min(0.999, std::max(0.001, U)));
		double Yaw = Deg(std::atan2(V.Y, V.X)) + (bReverse ? 180.0 : 0.0);
		return {Q.X, Q.Y, WrapDeg(Yaw)};
	}
	return {};
}

Run::Run(const Tuning& T) : Tune(T)
{
	const LorryShape& L = Tune.Lorry;
	InPath.Make(Tune.In, false);
	const Pose Pick = PickPose(L);
	BackPath.Make({Tune.In.back(), Pick}, true);
	std::vector<Pose> Out = {Pick};
	for (const Pose& P : Tune.Out) Out.push_back(P);
	OutPath.Make(Out, false);
	// A trip: in at the drive speed (the turn's at turning speed: the slower of the two over the whole way, as
	// the bend is most of it), back at reversing speed, the lift's steps, out.
	const double InV = InPath.Pieces.size() > 1 ? 0.5 * (L.Drive + L.Turn) : L.Drive;
	Times.Come = LegTime(InPath.Length(), InV);
	Times.Back = LegTime(BackPath.Length(), L.Back);
	Times.LegsDown = L.LegsTime;
	Times.Swing = L.SwingTime;
	Times.Hook = L.HookTime;
	Times.Lift = L.LiftTime + L.SettleTime;
	Times.LegsUp = L.LegsTime;
	Times.Leave = LegTime(OutPath.Length(), 0.5 * (L.Drive + L.Turn));
	TTrip1 = Tune.Wait;
	THook = TTrip1 + Times.Come + Times.Back + Times.LegsDown + Times.Swing;
	TPaid = THook + Times.Hook + Times.Lift;
	TGone = TTrip1 + Times.End();
	TTrip2 = TGone + Tune.Away;
	// (The second trip lowers it, then unhooks it.)
	TBack = TTrip2 + Times.Come + Times.Back + Times.LegsDown + Times.Lift + Times.Hook;
	TDone = TTrip2 + Times.End();
}

double Run::LegTime(double L, double V) const
{
	V = std::max(1.0, V);
	const double R = Tune.Lorry.Ramp;
	if (L >= V * R) return L / V + R;
	const double A = V / R;
	return 2.0 * std::sqrt(L / A);
}

double Run::Along(double L, double V, double t, double* Speed) const
{
	V = std::max(1.0, V);
	const double Total = LegTime(L, V);
	t = std::min(std::max(0.0, t), Total);
	const double R = Tune.Lorry.Ramp, A = V / R;
	double D, S;
	if (L >= V * R)
	{
		if (t < R)
		{
			D = 0.5 * A * t * t;
			S = A * t;
		}
		else if (t < Total - R)
		{
			D = 0.5 * V * R + V * (t - R);
			S = V;
		}
		else
		{
			const double Tr = Total - t;
			D = L - 0.5 * A * Tr * Tr;
			S = A * Tr;
		}
	}
	else
	{
		const double H = Total * 0.5;
		if (t < H)
		{
			D = 0.5 * A * t * t;
			S = A * t;
		}
		else
		{
			const double Tr = Total - t;
			D = L - 0.5 * A * Tr * Tr;
			S = A * Tr;
		}
	}
	if (Speed) *Speed = S;
	return std::min(L, std::max(0.0, D));
}

void Run::TripAt(double t, bool bSecond, RunState& S) const
{
	const LorryShape& L = Tune.Lorry;
	S.bLorry = true;
	S.bReturning = bSecond;
	const double InV = InPath.Pieces.size() > 1 ? 0.5 * (L.Drive + L.Turn) : L.Drive;
	const double OutV = 0.5 * (L.Drive + L.Turn);
	const ESkipAt Carried = ESkipAt::Bed;
	auto Steer = [&](const Path& P, double D, double Dir) {
		const double Ds = 40.0;
		const Pose A = P.At(std::max(0.0, D - Ds * 0.5)), B = P.At(D + Ds * 0.5);
		const double K = Rad(WrapDeg(B.Yaw - A.Yaw)) / Ds;   // the turn a cm
		return Deg(std::atan(L.FrontAxle * K)) * Dir;
	};
	double T0 = 0.0;
	// Coming in.
	if (t < T0 + Times.Come)
	{
		double V = 0.0;
		const double D = Along(InPath.Length(), InV, t - T0, &V);
		S.Phase = EPhase::Coming;
		S.Lorry = InPath.At(D);
		S.Travelled = D;
		S.Speed = V;
		S.Steer = Steer(InPath, D, 1.0);
		S.Theta = L.RestTheta;
		S.Skip = bSecond ? Carried : ESkipAt::Ground;
		S.bChains = bSecond;
		S.Load = 0.25 + 0.6 * V / std::max(1.0, L.Drive);
		return;
	}
	T0 += Times.Come;
	const double InEnd = InPath.Length();
	if (t < T0 + Times.Back)
	{
		double V = 0.0;
		const double D = Along(BackPath.Length(), L.Back, t - T0, &V);
		S.Phase = EPhase::Reversing;
		S.Lorry = BackPath.At(D);
		S.Travelled = InEnd - D;
		S.Speed = -V;
		S.Steer = 0.0;
		S.Theta = L.RestTheta;
		S.Skip = bSecond ? Carried : ESkipAt::Ground;
		S.bChains = bSecond;
		S.Load = 0.3;
		return;
	}
	T0 += Times.Back;
	const Pose Pick = PickPose(L);
	S.Lorry = Pick;
	S.Travelled = InEnd - BackPath.Length();
	S.Speed = 0.0;
	S.Steer = 0.0;
	if (t < T0 + Times.LegsDown)
	{
		S.Phase = EPhase::LegsDown;
		S.Legs = Ease((t - T0) / Times.LegsDown);
		S.Theta = L.RestTheta;
		S.Skip = bSecond ? Carried : ESkipAt::Ground;
		S.bChains = bSecond;
		S.Load = 0.6;
		return;
	}
	T0 += Times.LegsDown;
	S.Legs = 1.0;
	// The lift's steps: the first trip swings, hooks, lifts; the second lowers, unhooks, swings back.
	struct Step
	{
		EPhase Phase;
		double Len;
	};
	const Step First[] = {{EPhase::Swing, Times.Swing}, {EPhase::Hook, Times.Hook}, {EPhase::Lift, Times.Lift}};
	const Step Second[] = {{EPhase::Lift, Times.Lift}, {EPhase::Hook, Times.Hook}, {EPhase::Swing, Times.Swing}};
	const Step* Steps = bSecond ? Second : First;
	for (int i = 0; i < 3; ++i)
	{
		const Step& St = Steps[i];
		if (t >= T0 + St.Len)
		{
			T0 += St.Len;
			continue;
		}
		const double U = (t - T0) / St.Len;
		S.Phase = St.Phase;
		switch (St.Phase)
		{
		case EPhase::Swing:
			S.Theta = bSecond ? Lerp(L.Theta0, L.RestTheta, Ease(U)) : Lerp(L.RestTheta, L.Theta0, Ease(U));
			S.Skip = ESkipAt::Ground;
			S.bChains = false;
			S.Load = 0.8;
			break;
		case EPhase::Hook:
			S.Theta = L.Theta0;
			S.Skip = ESkipAt::Ground;
			S.bChains = bSecond ? U < 0.5 : U >= 0.5;
			S.Load = 0.15;
			break;
		default:
		{
			// Lift: up to the bed (the settle at the end, on the bed), or down off it (the settle first).
			const double Up = L.LiftTime / St.Len;
			double X;
			if (!bSecond) X = U < Up ? Ease(U / Up) : 1.0;
			else X = U < 1.0 - Up ? 1.0 : 1.0 - Ease((U - (1.0 - Up)) / Up);
			S.Theta = Lerp(L.Theta0, L.Theta1, X);
			S.Skip = X >= 1.0 ? ESkipAt::Bed : X <= 0.0 ? ESkipAt::Ground : ESkipAt::Hung;
			S.bChains = true;
			S.Load = X > 0.0 && X < 1.0 ? 0.9 : 0.3;
			break;
		}
		}
		return;
	}
	S.Theta = bSecond ? L.RestTheta : L.Theta1;
	S.Skip = bSecond ? ESkipAt::Ground : Carried;
	S.bChains = !bSecond;
	if (t < T0 + Times.LegsUp)
	{
		S.Phase = EPhase::LegsUp;
		S.Legs = 1.0 - Ease((t - T0) / Times.LegsUp);
		S.Load = 0.6;
		return;
	}
	T0 += Times.LegsUp;
	S.Legs = 0.0;
	double V = 0.0;
	const double D = Along(OutPath.Length(), OutV, t - T0, &V);
	S.Phase = EPhase::Leaving;
	S.Lorry = OutPath.At(D);
	S.Travelled = InEnd - BackPath.Length() + D;
	S.Speed = V;
	S.Steer = Steer(OutPath, D, 1.0);
	S.Load = 0.25 + 0.6 * V / std::max(1.0, L.Drive);
}

RunState Run::At(double T) const
{
	RunState S;
	S.Theta = Tune.Lorry.RestTheta;
	if (T < TTrip1)
	{
		S.Phase = EPhase::Waiting;
		return S;
	}
	if (T < TGone)
	{
		TripAt(T - TTrip1, false, S);
		return S;
	}
	if (T < TTrip2)
	{
		S.Phase = EPhase::Gone;
		S.Skip = ESkipAt::Away;
		return S;
	}
	if (T < TDone)
	{
		TripAt(T - TTrip2, true, S);
		return S;
	}
	S.Phase = EPhase::Done;
	return S;
}
} // namespace DeadIronScrap
