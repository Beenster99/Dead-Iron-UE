// Each part's shape for its condition (Docs/Condition.md): read once from its .glb (Data/Vehicles/<kind>/
// parts/<part>.glb), in the part's own frame (glTF axes, m), with its pivot on her from the parts
// register; for putting knocks on it (Sim/Condition DentOn), dealing an old wreck's dents, and drawing it
// dented (every corner: position, normal, UVs, rust box, colour, by surface).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Workshop/Glb.h"

class UStaticMesh;

struct FDIConditionShape
{
	DeadIronCondition::PartGeom Geom;
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	bool bValid = false;
};

namespace DIConditionShapes
{
// The part's shape (null if it has no .glb): the rebuilt look's when Mesh is (DIPartShapes::GlbPath).
const FDIConditionShape* ShapeOf(FName Kind, FName Part, const UStaticMesh* Mesh = nullptr);
// For building off the game thread (DIConditionLook's dented twins): the cached shape, if it was read (bKnown
// also true for a part known to have none); Build reads one from its .glb on any thread, touching no cache;
// Store keeps a built one (game thread), unless the part was read meanwhile.
TSharedPtr<FDIConditionShape> Cached(FName Kind, FName Part, const UStaticMesh* Mesh, bool& bKnown);
TSharedPtr<FDIConditionShape> Build(const FString& Path, const std::string& Id, const DeadIronSim::V3& Pivot);
TSharedPtr<FDIConditionShape> FromPrims(std::vector<DeadIronWorkshop::GlbPrimitive>&& Prims, const std::string& Id, const DeadIronSim::V3& Pivot);
void Store(FName Kind, FName Part, const UStaticMesh* Mesh, const TSharedPtr<FDIConditionShape>& S);
// Every one of Parts not read yet, read side by side (the game thread waits for them all).
void ReadAll(FName Kind, const TArray<FName>& Parts);
// The importer's axis swap for the kind's meshes, as the workshop found it (0: glTF (x, y, z) laid on
// Unreal's (x, z, y); Workshop/DIPartShapes.h), for the paint material's rust field.
int32 AxisSwap(FName Kind);
}
