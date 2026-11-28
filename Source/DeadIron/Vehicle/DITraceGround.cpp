#include "Vehicle/DITraceGround.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Vehicle/DITruckFrame.h"

namespace DITraceGroundDetail
{
// The lattice is forgotten past this many points (about 1.5 MB; a truck crossing new ground adds a few hundred a second).
constexpr int32 MostCells = 120000;
// A trace runs from this far above her to this far below (m).
constexpr double Above = 50.0, Below = 200.0;
// Ground can rise this far (m) over her middle's height under her wheels (a bank, a steep rise); higher is overhead.
constexpr double HighestStep = 3.0;

uint64 Key(int32 I, int32 J) { return (uint64(uint32(I)) << 32) | uint64(uint32(J)); }

// "DISoft=0.6" and "DISurface=Hard" from a list of tags; false when neither is there.
bool ReadTags(const TArray<FName>& Tags, float& Soft, uint8& Surface)
{
	bool Found = false;
	for (const FName& Tag : Tags)
	{
		const FString S = Tag.ToString();
		if (S.StartsWith(TEXT("DISoft=")))
		{
			Soft = FMath::Clamp(FCString::Atof(*S.RightChop(7)), 0.f, 1.f);
			Found = true;
		}
		else if (S.StartsWith(TEXT("DISurface=")))
		{
			const FString V = S.RightChop(10);
			if (V.Equals(TEXT("Grass"), ESearchCase::IgnoreCase)) Surface = DeadIronSim::SurfaceGrass;
			else if (V.Equals(TEXT("Gravel"), ESearchCase::IgnoreCase)) Surface = DeadIronSim::SurfaceGravel;
			else if (V.Equals(TEXT("Hard"), ESearchCase::IgnoreCase)) Surface = DeadIronSim::SurfaceHard;
			else if (V.Equals(TEXT("Earth"), ESearchCase::IgnoreCase)) Surface = DeadIronSim::SurfaceEarth;
			Found = true;
		}
	}
	return Found;
}
} // namespace DITraceGroundDetail
using namespace DITraceGroundDetail;

FDITraceGround::FPoint FDITraceGround::Trace(double X, double Z) const
{
	FPoint P;
	P.H = float(NoGround);
	P.Soft = float(DefaultSoftness);
	P.Surface = uint8(DefaultSurface);
	UWorld* W = World.Get();
	if (!W) return P;
	const FVector From = DITruckFrame::ToUnreal(DeadIronSim::V3(X, AroundY + Above, Z));
	const FVector To = DITruckFrame::ToUnreal(DeadIronSim::V3(X, AroundY - Below, Z));
	static const FName TraceTag(TEXT("DITruckGround"));
	FCollisionQueryParams Params(TraceTag, false);
	Params.bReturnPhysicalMaterial = false;
	TArray<FHitResult> Hits;
	W->LineTraceMultiByObjectType(Hits, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	static const FName NotGround(TEXT("DINotGround"));
	for (const FHitResult& Hit : Hits)
	{
		const UPrimitiveComponent* C = Hit.GetComponent();
		const AActor* A = Hit.GetActor();
		if ((C && C->ComponentHasTag(NotGround)) || (A && A->ActorHasTag(NotGround))) continue;
		// A roof, a bench top or a beam well over her is not her ground (a truck in a barn would stand on its
		// roof): the first surface at most HighestStep above her height.
		if (Hit.ImpactPoint.Z / 100.0 > AroundY + HighestStep) continue;
		P.H = float(Hit.ImpactPoint.Z / 100.0);
		if (!(C && ReadTags(C->ComponentTags, P.Soft, P.Surface)) && A) ReadTags(A->Tags, P.Soft, P.Surface);
		break;
	}
	return P;
}

const FDITraceGround::FPoint& FDITraceGround::At(int32 I, int32 J) const
{
	const uint64 K = Key(I, J);
	if (const FPoint* Have = Cells.Find(K)) return *Have;
	if (Cells.Num() > MostCells) Cells.Reset();
	const FPoint P = Trace(I * Cell, J * Cell);
	// (Nothing found is not kept: she may be high above the ground just now, out of the trace's reach.)
	if (P.H <= NoGround)
	{
		static FPoint Missed;
		Missed = P;
		return Missed;
	}
	return Cells.Add(K, P);
}

double FDITraceGround::Height(double X, double Z) const
{
	// Between the four lattice points round (x, z), as a bilinear patch.
	const double Fx = X / Cell, Fz = Z / Cell;
	const int32 I = FMath::FloorToInt32(Fx), J = FMath::FloorToInt32(Fz);
	const double U = Fx - I, V = Fz - J;
	const double H00 = At(I, J).H, H10 = At(I + 1, J).H, H01 = At(I, J + 1).H, H11 = At(I + 1, J + 1).H;
	const double Lowest = FMath::Min(FMath::Min(H00, H10), FMath::Min(H01, H11));
	if (Lowest <= NoGround) return NoGround;
	return (H00 * (1 - U) + H10 * U) * (1 - V) + (H01 * (1 - U) + H11 * U) * V;
}

double FDITraceGround::Softness(double X, double Z) const
{
	return At(FMath::RoundToInt32(X / Cell), FMath::RoundToInt32(Z / Cell)).Soft;
}

int FDITraceGround::Surface(double X, double Z) const
{
	return At(FMath::RoundToInt32(X / Cell), FMath::RoundToInt32(Z / Cell)).Surface;
}
