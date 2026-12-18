#include "Bike/DIBikeGround.h"

#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Ground.h"
#include "Vehicle/DITraceGround.h"
#include "Vehicle/DITruckSubsystem.h"

using TorqueSim::RayHit;
using TorqueSim::V3;

int FDIBikeGround::SurfaceFor(int S)
{
	switch (S)
	{
	case DeadIronSim::SurfaceHard: return TorqueSim::SURF_TARMAC;
	case DeadIronSim::SurfaceGravel: return TorqueSim::SURF_GRAVEL;
	case DeadIronSim::SurfaceEarth: return TorqueSim::SURF_GRAVEL;   // a track's bare earth: loose, like gravel to a tyre
	default: return TorqueSim::SURF_GRASS;
	}
}

double FDIBikeGround::HeightAt(double X, double Z, double AroundY, double& Grip, int& Surface) const
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World.Get());
	if (!Trucks) return FDITraceGround::NoGround;
	const DeadIronSim::ITerrain& T = Trucks->GroundAround(AroundY);
	double H = T.Height(X, Z);
	if (H <= FDITraceGround::NoGround) return H;
	// What a tyre rides over: the tussocks and stones of the ground type, then any rock, stump or log lying there.
	H += T.Lumps(X, Z);
	double Top = 0.0;
	if (T.ClutterTop(X, Z, Top) && Top > H) H = Top;
	// The ruts (the dig map's pressed ground and the mud pushed up beside it).
	if (const DeadIronSim::IDig* Dig = Trucks->GetDig()) H += Dig->HeightAt(X, Z);
	Grip = T.GripScale(X, Z);
	Surface = SurfaceFor(T.Surface(X, Z));
	return H;
}

RayHit FDIBikeGround::Ray(const V3& From, const V3& To) const
{
	RayHit Out;
	const V3 D = To - From;
	const double Len = D.Length();
	if (Len < 1e-6) return Out;
	// The ground: marched down the ray in 5 cm steps to the first point under it, then halved to a millimetre.
	double Grip = 1.0;
	int Surf = TorqueSim::SURF_GRASS;
	auto Below = [&](double T, double& H) {
		const V3 P = From + D * T;
		H = HeightAt(P.x, P.z, P.y, Grip, Surf);
		return H > FDITraceGround::NoGround && P.y <= H;
	};
	double H = 0.0;
	double Hit = -1.0;
	const int Steps = FMath::Max(2, int(FMath::CeilToInt(Len / 0.05)));
	double Prev = 0.0;
	if (Below(0.0, H)) Hit = 0.0;
	for (int I = 1; I <= Steps && Hit < 0.0; ++I)
	{
		const double T = double(I) / Steps;
		if (Below(T, H))
		{
			double A = Prev, B = T;
			for (int K = 0; K < 8; ++K)
			{
				const double M = 0.5 * (A + B);
				double Hm;
				if (Below(M, Hm)) B = M;
				else A = M;
			}
			Hit = B;
		}
		Prev = T;
	}
	if (Hit >= 0.0)
	{
		const V3 P = From + D * Hit;
		double G2 = 1.0;
		int S2 = Surf;
		const double Hy = HeightAt(P.x, P.z, P.y, G2, S2);
		Out.Hit = true;
		Out.Position = V3(P.x, Hy, P.z);
		// The slope from the heights either side (10 cm: a wheel's patch, so lumps tilt it but don't flip it).
		const double E = 0.1;
		double Gx, Gz;
		int Sx, Sz;
		const double Hx0 = HeightAt(P.x - E, P.z, P.y, Gx, Sx), Hx1 = HeightAt(P.x + E, P.z, P.y, Gx, Sx);
		const double Hz0 = HeightAt(P.x, P.z - E, P.y, Gz, Sz), Hz1 = HeightAt(P.x, P.z + E, P.y, Gz, Sz);
		const V3 N(-(Hx1 - Hx0) / (2 * E), 1.0, -(Hz1 - Hz0) / (2 * E));
		Out.Normal = N.Normalized();
		Out.Surface = S2;
		Out.Grip = G2;
	}
	// A made thing nearer than the ground: a truck's deck, a ramp, a plank (hard, its own grip).
	DeadIronSim::WheelHit W;
	const V3 Dir = D * (1.0 / Len);
	const DeadIronSim::V3 F(From.x, From.y, From.z), Dd(Dir.x, Dir.y, Dir.z);
	if (Probe.Probe(0, F, Dd, Len, 0.04, 0.1, W))
	{
		const double Along = W.Dist + 0.04;
		if (!Out.Hit || Along < Hit * Len)
		{
			Out.Hit = true;
			Out.Position = V3(W.Point.x, W.Point.y, W.Point.z);
			Out.Normal = V3(W.Normal.x, W.Normal.y, W.Normal.z);
			Out.Surface = TorqueSim::SURF_TARMAC;
			Out.Grip = 0.9;
		}
	}
	return Out;
}

// ---- M1: soft ground and water ----

const TorqueSim::DirtTable& FDIBikeGround::Dirt()
{
	static TorqueSim::DirtTable Table;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bikes/dirt.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) Table = TorqueSim::DirtTable::FromJson(J);
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("DI BIKE: %s didn't read (%s): knobblies as on any ground"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
	}
	return Table;
}

void FDIBikeGround::Soil(const TorqueSim::SoilIn& In, TorqueSim::SoilOut& Out)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World.Get());
	if (!Trucks) return;
	Mud.Step(Trucks->GetTuning(), Trucks->GroundAround(In.Point.y), Trucks->GetDig(), Dirt(), In, Out);
}

bool FDIBikeGround::WaterAt(double X, double Z, TorqueSim::WaterHit& Out) const
{
	DeadIronSim::WaterHere H;
	if (!Water || !Water->At(X, Z, H)) return false;
	Out.Surface = H.Surface;
	Out.Depth = H.Depth;
	Out.Current = TorqueSim::V3(H.CurrentX, 0.0, H.CurrentZ);
	return true;
}
