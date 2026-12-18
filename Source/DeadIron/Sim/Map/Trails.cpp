#include "Map/Trails.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

double WrapPi(double A)
{
	while (A > Pi) A -= 2 * Pi;
	while (A < -Pi) A += 2 * Pi;
	return A;
}
} // namespace

FTrails::EKind FTrails::KindByName(const std::string& N)
{
	if (N == "path") return EKind::Path;
	if (N == "footway") return EKind::Footway;
	if (N == "bridleway") return EKind::Bridleway;
	if (N == "cycleway") return EKind::Cycleway;
	if (N == "steps") return EKind::Steps;
	return EKind::Sheep;
}

const char* FTrails::KindName(EKind K)
{
	switch (K)
	{
	case EKind::Path: return "path";
	case EKind::Footway: return "footway";
	case EKind::Bridleway: return "bridleway";
	case EKind::Cycleway: return "cycleway";
	case EKind::Steps: return "steps";
	default: return "sheep";
	}
}

void FTrails::Reset()
{
	Trails.clear();
	Cross.clear();
	Jmp.clear();
	Grid.clear();
}

bool FTrails::Load(const std::string& Path, std::string* Error)
{
	Reset();
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Read(J, Error);
}

bool FTrails::Read(const Json& J, std::string* Error)
{
	Reset();
	if (!J.IsObject())
	{
		if (Error) *Error = "trails: not an object";
		return false;
	}
	if (const Json* Ts = J.Get("trails"))
		for (const Json& Q : Ts->A)
		{
			FTrail T;
			T.Id = int(Q.Num("id", double(Trails.size())));
			T.Kind = KindByName(Q.Str("kind"));
			T.bMapped = Q.Str("source") == "osm";
			T.Name = Q.Str("name");
			T.Width = std::max(0.2, Q.Num("width", 0.5));
			const Json* L = Q.Get("line");
			const Json* Y = Q.Get("y");
			const Json* R = Q.Get("rocky");
			if (!L) continue;
			for (size_t K = 0; K < L->A.size(); ++K)
			{
				const Json& P = L->A[K];
				T.X.push_back(P.At(0));
				T.Z.push_back(P.At(1));
				T.Y.push_back(Y && K < Y->A.size() ? Y->At(K) : 0.0);
				T.Rocky.push_back(R && K < R->A.size() ? std::clamp(R->At(K), 0.0, 1.0) : 0.0);
				if (K) T.Length += std::hypot(T.X[K] - T.X[K - 1], T.Z[K] - T.Z[K - 1]);
			}
			if (T.X.size() >= 2) Trails.push_back(std::move(T));
		}
	if (const Json* Cs = J.Get("crossings"))
		for (const Json& Q : Cs->A)
		{
			FCrossing C;
			C.X = Q.Num("x");
			C.Z = Q.Num("z");
			C.Yaw = Q.Num("yaw");
			C.Trail = int(Q.Num("trail", -1));
			const std::string K = Q.Str("kind");
			C.Kind = K == "footbridge" ? ECrossing::Footbridge : K == "stones" ? ECrossing::Stones : ECrossing::Ford;
			C.Depth = Q.Num("depth");
			C.Width = Q.Num("width");
			C.Gap = Q.Num("gap");
			C.Current = Q.Num("current");
			C.Water = Q.Num("water");
			C.Bed = Q.Str("bed", "gravel");
			C.Jump = int(Q.Num("jump", -1));
			Cross.push_back(C);
		}
	if (const Json* Js = J.Get("jumps"))
		for (const Json& Q : Js->A)
		{
			FJump P;
			P.Kind = Q.Str("kind", "bank");
			P.bBuilt = Q.Bool("built");
			P.X = Q.Num("x");
			P.Z = Q.Num("z");
			P.Yaw = Q.Num("yaw");
			P.Lip = Q.Num("lip");
			P.Face = Q.Num("face");
			P.Gap = Q.Num("gap");
			if (const Json* L = Q.Get("land"))
			{
				P.LandX = L->At(0);
				P.LandZ = L->At(1);
			}
			P.Speed = Q.Num("speed", 0.0);
			P.Trail = int(Q.Num("trail", -1));
			Jmp.push_back(P);
		}
	Index();
	return true;
}

void FTrails::Index()
{
	Grid.clear();
	for (int T = 0; T < int(Trails.size()); ++T)
	{
		const FTrail& R = Trails[size_t(T)];
		for (int S = 0; S + 1 < int(R.X.size()); ++S)
		{
			const double X0 = std::min(R.X[size_t(S)], R.X[size_t(S) + 1]), X1 = std::max(R.X[size_t(S)], R.X[size_t(S) + 1]);
			const double Z0 = std::min(R.Z[size_t(S)], R.Z[size_t(S) + 1]), Z1 = std::max(R.Z[size_t(S)], R.Z[size_t(S) + 1]);
			for (int I = int(std::floor(X0 / CellM)); I <= int(std::floor(X1 / CellM)); ++I)
				for (int J = int(std::floor(Z0 / CellM)); J <= int(std::floor(Z1 / CellM)); ++J) Grid[Key(I, J)].push_back({T, S});
		}
	}
}

bool FTrails::Nearest(double X, double Z, double Reach, FHit& Out) const
{
	Out = FHit();
	const int I0 = int(std::floor((X - Reach) / CellM)), I1 = int(std::floor((X + Reach) / CellM));
	const int J0 = int(std::floor((Z - Reach) / CellM)), J1 = int(std::floor((Z + Reach) / CellM));
	for (int I = I0; I <= I1; ++I)
		for (int J = J0; J <= J1; ++J)
		{
			const auto It = Grid.find(Key(I, J));
			if (It == Grid.end()) continue;
			for (const auto& TS : It->second)
			{
				const FTrail& R = Trails[size_t(TS.first)];
				const size_t S = size_t(TS.second);
				const double Ax = R.X[S], Az = R.Z[S], Dx = R.X[S + 1] - Ax, Dz = R.Z[S + 1] - Az;
				const double L2 = Dx * Dx + Dz * Dz;
				const double T = L2 > 1e-12 ? std::clamp(((X - Ax) * Dx + (Z - Az) * Dz) / L2, 0.0, 1.0) : 0.0;
				const double Px = Ax + T * Dx, Pz = Az + T * Dz;
				const double D = std::hypot(X - Px, Z - Pz);
				if (D <= Reach && D < Out.Dist)
				{
					Out.Trail = TS.first;
					Out.Seg = TS.second;
					Out.T = T;
					Out.Dist = D;
					Out.X = Px;
					Out.Z = Pz;
					Out.Yaw = std::atan2(Dx, -Dz);
					Out.Rocky = R.Rocky[S] + T * (R.Rocky[S + 1] - R.Rocky[S]);
				}
			}
		}
	return Out.Trail >= 0;
}

bool FTrails::On(double X, double Z, double Slack, FHit* Out) const
{
	FHit H;
	if (!Nearest(X, Z, 4.0 + Slack, H)) return false;
	const bool bOn = H.Dist <= Trails[size_t(H.Trail)].Width * 0.5 + Slack;
	if (bOn && Out) *Out = H;
	return bOn;
}

int FTrails::JumpAhead(double X, double Z, double Yaw, double Reach, double MaxTurn) const
{
	int Best = -1;
	double BestD = Reach;
	for (int K = 0; K < int(Jmp.size()); ++K)
	{
		const FJump& P = Jmp[size_t(K)];
		const double D = std::hypot(P.X - X, P.Z - Z);
		if (D > BestD) continue;
		// Ahead of us, and its take-off faces the way we are going.
		const double To = std::atan2(P.X - X, -(P.Z - Z));
		if (D > 1.0 && std::fabs(WrapPi(To - Yaw)) > MaxTurn) continue;
		if (std::fabs(WrapPi(P.Yaw - Yaw)) > MaxTurn) continue;
		Best = K;
		BestD = D;
	}
	return Best;
}

double FTrails::TotalLength(bool bMappedOnly) const
{
	double L = 0;
	for (const FTrail& T : Trails)
		if (!bMappedOnly || T.bMapped) L += T.Length;
	return L;
}
} // namespace DeadIronSim
