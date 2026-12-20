#include "Condition/DIConditionShapes.h"
#include "Vehicle/DIPartIds.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Async/ParallelFor.h"
#include "Misc/Paths.h"
#include "Workshop/DIPartShapes.h"

namespace DIConditionShapes
{
TMap<FName, TMap<FName, TSharedPtr<FDIConditionShape>>>& Cache()
{
	static TMap<FName, TMap<FName, TSharedPtr<FDIConditionShape>>> C;
	return C;
}
// (One a part: DIPartShapes::GlbPath reads the same .glb whatever mesh draws it, and keying them apart read every
// dented part twice, once for the wreck's deal and once for its look.)
FName KeyOf(FName Kind, const UStaticMesh* /*Mesh*/) { return Kind; }

TSharedPtr<FDIConditionShape> Build(const FString& Path, const std::string& Id, const DeadIronSim::V3& Pivot)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionShapes_Build);
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	std::string Err;
	if (!DeadIronWorkshop::ReadGlb(std::string(TCHAR_TO_UTF8(*Path)), Prims, &Err)) return MakeShared<FDIConditionShape>();
	return FromPrims(MoveTemp(Prims), Id, Pivot);
}

TSharedPtr<FDIConditionShape> FromPrims(std::vector<DeadIronWorkshop::GlbPrimitive>&& Prims, const std::string& Id, const DeadIronSim::V3& Pivot)
{
	TSharedPtr<FDIConditionShape> S = MakeShared<FDIConditionShape>();
	S->Prims = MoveTemp(Prims);
	DeadIronCondition::PartGeom& G = S->Geom;
	G.Id = Id;
	G.Pivot = Pivot;
	for (const DeadIronWorkshop::GlbPrimitive& P : S->Prims)
	{
		const uint32 Base = uint32(G.Pos.size());
		G.Pos.insert(G.Pos.end(), P.Pos.begin(), P.Pos.end());
		for (size_t I = 0; I + 2 < P.Idx.size(); I += 3)
		{
			for (int32 K = 0; K < 3; ++K) G.Idx.push_back(Base + P.Idx[I + size_t(K)]);
			G.Painted.push_back(P.Material.rfind("paint", 0) == 0);
		}
	}
	G.Bound();
	S->bValid = !G.Idx.empty();
	return S;
}

TSharedPtr<FDIConditionShape> Cached(FName Kind, FName Part, const UStaticMesh* Mesh, bool& bKnown)
{
	const TMap<FName, TSharedPtr<FDIConditionShape>>* K = Cache().Find(KeyOf(Kind, Mesh));
	const TSharedPtr<FDIConditionShape>* S = K ? K->Find(Part) : nullptr;
	bKnown = S && S->IsValid();
	return bKnown && (*S)->bValid ? *S : nullptr;
}

void Store(FName Kind, FName Part, const UStaticMesh* Mesh, const TSharedPtr<FDIConditionShape>& S)
{
	TSharedPtr<FDIConditionShape>& Slot = Cache().FindOrAdd(KeyOf(Kind, Mesh)).FindOrAdd(Part);
	if (!Slot) Slot = S;
}

void ReadAll(FName Kind, const TArray<FName>& Parts)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionShapes_ReadAll);
	// (Those not read yet, read side by side: a wreck's deal wants them all at once, and one after another on the
	// game thread they held a first spawn 120-290 ms. Docs/Performance.md, sweep 5.)
	TArray<FName> Want;
	TArray<FString> Paths;
	TArray<std::string> Ids;
	TArray<DeadIronSim::V3> Pivots;
	for (const FName& P : Parts)
	{
		bool bKnown = false;
		Cached(Kind, P, nullptr, bKnown);
		if (bKnown) continue;
		Want.Add(P);
		Paths.Add(DIPartShapes::GlbPath(Kind, P));
		Ids.Add(DIPartIds::Std(P));
		DeadIronSim::V3 Pivot;
		if (const DeadIronWorkshop::Place* Pl = DIPartShapes::PlaceOf(Kind, P)) Pivot = Pl->Pivot;
		Pivots.Add(Pivot);
	}
	if (Want.IsEmpty()) return;
	TArray<TSharedPtr<FDIConditionShape>> Made;
	Made.SetNum(Want.Num());
	ParallelFor(Want.Num(), [&](int32 I) { Made[I] = Build(Paths[I], Ids[I], Pivots[I]); });
	for (int32 I = 0; I < Want.Num(); ++I) Store(Kind, Want[I], nullptr, Made[I]);
}

const FDIConditionShape* ShapeOf(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionShapes_ShapeOf);
	TSharedPtr<FDIConditionShape>& S = Cache().FindOrAdd(KeyOf(Kind, Mesh)).FindOrAdd(Part);
	if (!S)
	{
		DeadIronSim::V3 Pivot;
		if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) Pivot = P->Pivot;
		S = Build(DIPartShapes::GlbPath(Kind, Part, Mesh), DIPartIds::Std(Part), Pivot);
	}
	return S->bValid ? S.Get() : nullptr;
}

int32 AxisSwap(FName Kind)
{
	// (Read back from the workshop's mapping: which way glTF's x and z land.)
	const FVector X = DIPartShapes::DirToMesh(Kind, DeadIronSim::V3(1, 0, 0));
	const FVector Z = DIPartShapes::DirToMesh(Kind, DeadIronSim::V3(0, 0, 1));
	const bool bFlipX = X.X < 0, bFlipZ = Z.Y < 0;
	return bFlipX ? (bFlipZ ? 3 : 2) : (bFlipZ ? 1 : 0);
}
}
