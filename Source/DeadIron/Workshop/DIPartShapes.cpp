#include "Workshop/DIPartShapes.h"
#include "Vehicle/DIPartIds.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "Sim/Workshop/Glb.h"

#include <cmath>

DEFINE_LOG_CATEGORY(LogDIWorkshop);

namespace DIPartShapesDetail
{
using DeadIronSim::V3;

// The four axis swaps an importer might use, glTF (x, y, z) to Unreal: the expected first.
FVector Swap(int32 Map, const V3& G)
{
	switch (Map)
	{
	case 1: return FVector(G.x, -G.z, G.y);
	case 2: return FVector(-G.x, G.z, G.y);
	case 3: return FVector(-G.x, -G.z, G.y);
	default: return FVector(G.x, G.z, G.y);
	}
}

// Swap's inverse (each swap is its own kind of turn: a mirror and a swap of y and z).
V3 Unswap(int32 Map, const FVector& F)
{
	switch (Map)
	{
	case 1: return V3(F.X, F.Z, -F.Y);
	case 2: return V3(-F.X, F.Z, F.Y);
	case 3: return V3(-F.X, F.Z, -F.Y);
	default: return V3(F.X, F.Z, F.Y);
	}
}

struct FKindData
{
	DeadIronWorkshop::Register Reg;
	bool bLoaded = false;
	int32 Map = 0;
	bool bMapChecked = false;
	TMap<FName, TSharedPtr<FDIPartShape>> Shapes;
	TMap<FName, TSharedPtr<FDIPartShape>> RebuiltShapes;   // (the rebuilt look's: GlbPath)
};

TMap<FName, TSharedPtr<FKindData>>& Kinds()
{
	static TMap<FName, TSharedPtr<FKindData>> K;
	return K;
}

FKindData& DataOf(FName Kind)
{
	TSharedPtr<FKindData>& D = Kinds().FindOrAdd(Kind);
	if (!D)
	{
		D = MakeShared<FKindData>();
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles") / Kind.ToString() / TEXT("vehicle.json"));
		std::string Err;
		D->bLoaded = D->Reg.LoadFile(std::string(TCHAR_TO_UTF8(*Path)), &Err);
		if (!D->bLoaded) { UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: no parts register for %s (%s): %hs"), *Kind.ToString(), *Path, Err.c_str()); }
	}
	return *D;
}

bool IsPaint(const std::string& Tag) { return Tag.rfind("paint", 0) == 0; }

// Möller-Trumbore.
bool RayTri(const FVector& O, const FVector& D, const FVector& A, const FVector& B, const FVector& C, double& T)
{
	const FVector E1 = B - A, E2 = C - A;
	const FVector P = FVector::CrossProduct(D, E2);
	const double Det = FVector::DotProduct(E1, P);
	if (FMath::Abs(Det) < 1e-9) return false;
	const double Inv = 1.0 / Det;
	const FVector S = O - A;
	const double U = FVector::DotProduct(S, P) * Inv;
	if (U < 0.0 || U > 1.0) return false;
	const FVector Q = FVector::CrossProduct(S, E1);
	const double V = FVector::DotProduct(D, Q) * Inv;
	if (V < 0.0 || U + V > 1.0) return false;
	T = FVector::DotProduct(E2, Q) * Inv;
	return T > 0.0;
}
} // namespace DIPartShapesDetail
using namespace DIPartShapesDetail;

namespace DIPartShapes
{
const DeadIronWorkshop::Register* RegisterOf(FName Kind)
{
	FKindData& D = DataOf(Kind);
	return D.bLoaded ? &D.Reg : nullptr;
}

const DeadIronWorkshop::Place* PlaceOf(FName Kind, FName Part)
{
	const DeadIronWorkshop::Register* R = RegisterOf(Kind);
	return R ? R->Find(DIPartIds::Std(Part)) : nullptr;
}

void EnsureMap(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	if (!DataOf(Kind).bMapChecked && Mesh) ShapeOf(Kind, Part, Mesh);
}
int32 MapOf(FName Kind) { return DataOf(Kind).Map; }
FVector SwapBy(int32 Map, const V3& G) { return Swap(Map, G); }
FVector ToMesh(FName Kind, const V3& G) { return Swap(DataOf(Kind).Map, G) * 100.0; }
FVector DirToMesh(FName Kind, const V3& G) { return Swap(DataOf(Kind).Map, G).GetSafeNormal(); }
V3 FromMesh(FName Kind, const FVector& M) { return Unswap(DataOf(Kind).Map, M / 100.0); }
V3 DirFromMesh(FName Kind, const FVector& M)
{
	const V3 G = Unswap(DataOf(Kind).Map, M);
	const double L = std::sqrt(G.x * G.x + G.y * G.y + G.z * G.z);
	return L > 1e-12 ? V3(G.x / L, G.y / L, G.z / L) : G;
}

bool IsRebuilt(const UStaticMesh* Mesh)
{
	// (Every truck is the Blender rebuild now: any part mesh of a truck, /Game/Vehicles/<Title>/SM_<Title>_<id>.)
	return Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/Vehicles/")) && Mesh->GetName().StartsWith(TEXT("SM_"));
}

FString GlbPath(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	const FString File = Kind.ToString() / TEXT("parts") / (Part.ToString() + TEXT(".glb"));
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles") / File);
}

const FDIPartShape* ShapeOf(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIPartShapes_ShapeOf);
	FKindData& D = DataOf(Kind);
	TMap<FName, TSharedPtr<FDIPartShape>>& Cache = IsRebuilt(Mesh) ? D.RebuiltShapes : D.Shapes;
	if (TSharedPtr<FDIPartShape>* Found = Cache.Find(Part)) return (*Found)->bValid ? Found->Get() : nullptr;
	TSharedPtr<FDIPartShape> S = MakeShared<FDIPartShape>();
	Cache.Add(Part, S);
	const FString Path = GlbPath(Kind, Part, Mesh);
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	std::string Err;
	if (!DeadIronWorkshop::ReadGlb(std::string(TCHAR_TO_UTF8(*Path)), Prims, &Err))
	{
		UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: can't read %s: %hs"), *Path, Err.c_str());
		return nullptr;
	}
	// The axis swap, checked once a kind against the first mesh seen.
	if (!D.bMapChecked && Mesh)
	{
		D.bMapChecked = true;
		const FBox MeshBox = Mesh->GetBoundingBox();
		double Best = TNumericLimits<double>::Max();
		for (int32 Map = 0; Map < 4; ++Map)
		{
			FBox B(ForceInit);
			for (const auto& P : Prims)
				for (const V3& Q : P.Pos) B += Swap(Map, Q) * 100.0;
			const double Err2 = (B.Min - MeshBox.Min).Size() + (B.Max - MeshBox.Max).Size();
			if (Err2 < Best - 0.5)
			{
				Best = Err2;
				D.Map = Map;
			}
		}
		if (D.Map != 0)
		{
			UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: %s's meshes aren't laid as glTF (x, z, y): using swap %d (off by %.1f cm)"), *Kind.ToString(), D.Map, Best);
		}
		else
		{
			UE_LOG(LogDIWorkshop, Log, TEXT("Workshop: %s's meshes are laid as glTF (x, z, y) (off by %.1f cm)"), *Kind.ToString(), Best);
		}
	}
	for (const auto& P : Prims)
	{
		const FName Tag(UTF8_TO_TCHAR(P.Material.c_str()));
		const int32 Base = S->Pos.Num(), PBase = S->PaintPos.Num();
		const bool bPaint = IsPaint(P.Material);
		for (const V3& Q : P.Pos)
		{
			const FVector V = Swap(D.Map, Q) * 100.0;
			S->Pos.Add(V);
			S->Box += V;
			if (bPaint) S->PaintPos.Add(V);
		}
		for (size_t I = 0; I + 2 < P.Idx.size(); I += 3)
		{
			for (int32 K = 0; K < 3; ++K)
			{
				S->Tris.Add(Base + int32(P.Idx[I + K]));
				if (bPaint) S->PaintTris.Add(PBase + int32(P.Idx[I + K]));
			}
			S->TriTag.Add(Tag);
		}
	}
	S->bValid = S->Tris.Num() >= 3;
	return S->bValid ? S.Get() : nullptr;
}

bool Trace(const FDIPartShape& S, const UStaticMeshComponent* C, const FVector& Start, const FVector& Dir, double MaxDist, double& OutDist, FVector* OutNormal,
	FName* OutTag)
{
	if (!C || !S.bValid) return false;
	const FTransform& T = C->GetComponentTransform();
	const FVector O = T.InverseTransformPosition(Start);
	const FVector D = T.InverseTransformVector(Dir * MaxDist);
	const double Len = D.Size();
	if (Len < 1e-6) return false;
	const FVector Dn = D / Len;
	// Through its box first.
	FVector HitAt, HitN;
	float Enter = 0.f;
	const FBox Box = S.Box.ExpandBy(1.0);
	if (!Box.IsInside(O) && !FMath::LineExtentBoxIntersection(Box, O, O + D, FVector::ZeroVector, HitAt, HitN, Enter)) return false;
	double Best = Len;
	int32 Bi = INDEX_NONE;
	for (int32 I = 0; I + 2 < S.Tris.Num(); I += 3)
	{
		double Tt;
		if (RayTri(O, Dn, S.Pos[S.Tris[I]], S.Pos[S.Tris[I + 1]], S.Pos[S.Tris[I + 2]], Tt) && Tt < Best)
		{
			Best = Tt;
			Bi = I;
		}
	}
	if (Bi == INDEX_NONE) return false;
	const FVector LocalHit = O + Dn * Best;
	OutDist = FVector::Dist(Start, T.TransformPosition(LocalHit));
	if (OutNormal)
	{
		FVector N = FVector::CrossProduct(S.Pos[S.Tris[Bi + 1]] - S.Pos[S.Tris[Bi]], S.Pos[S.Tris[Bi + 2]] - S.Pos[S.Tris[Bi]]);
		N = T.TransformVectorNoScale(N).GetSafeNormal();
		if (FVector::DotProduct(N, Dir) > 0) N = -N;
		*OutNormal = N;
	}
	if (OutTag) *OutTag = S.TriTag.IsValidIndex(Bi / 3) ? S.TriTag[Bi / 3] : NAME_None;
	return true;
}

FVector BoltWorld(FName Kind, const DeadIronWorkshop::Place& P, int32 Bolt, const UStaticMeshComponent* C)
{
	if (!C || Bolt < 0 || Bolt >= int32(P.Bolts.size())) return FVector::ZeroVector;
	return C->GetComponentTransform().TransformPosition(ToMesh(Kind, P.Bolts[size_t(Bolt)]));
}

bool IsPaintTag(FName Tag) { return Tag.ToString().StartsWith(TEXT("paint")); }

FString Label(FName Kind, FName Part)
{
	if (Part == FName(TEXT("shell"))) return TEXT("body");
	if (Part == FName(TEXT("fixed"))) return TEXT("frame and bed");
	const DeadIronWorkshop::Place* P = PlaceOf(Kind, Part);
	return P ? FString(UTF8_TO_TCHAR(P->Label.c_str())).ToLower() : Part.ToString();
}
}
