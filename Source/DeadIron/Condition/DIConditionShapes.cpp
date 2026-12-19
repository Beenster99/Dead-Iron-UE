#include "Condition/DIConditionShapes.h"
#include "Vehicle/DIPartIds.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Misc/Paths.h"
#include "Workshop/DIPartShapes.h"

namespace DIConditionShapes
{
const FDIConditionShape* ShapeOf(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIConditionShapes_ShapeOf);
	static TMap<FName, TMap<FName, TSharedPtr<FDIConditionShape>>> Cache;
	// (The rebuilt look's parts are cached apart: DIPartShapes::GlbPath.)
	const FName Key = DIPartShapes::IsRebuilt(Mesh) ? FName(*(Kind.ToString() + TEXT("@rebuild"))) : Kind;
	TSharedPtr<FDIConditionShape>& S = Cache.FindOrAdd(Key).FindOrAdd(Part);
	if (S) return S->bValid ? S.Get() : nullptr;
	S = MakeShared<FDIConditionShape>();
	const FString Path = DIPartShapes::GlbPath(Kind, Part, Mesh);
	std::string Err;
	if (!DeadIronWorkshop::ReadGlb(std::string(TCHAR_TO_UTF8(*Path)), S->Prims, &Err)) return nullptr;
	DeadIronCondition::PartGeom& G = S->Geom;
	G.Id = DIPartIds::Std(Part);
	if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) G.Pivot = P->Pivot;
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
