// Draws a part's condition (Docs/Condition.md) on every machine, after the workshop has set its paint
// (Workshop/DIWorkshopLook::Apply calls Apply here last): on each paint slot's instance of
// M_DIVehiclePaint, the rust field's cuts for its rust and rust-through, its pivot on her (the field is
// in her design frame, so it runs on across a door's edge onto her side), whether that surface rusts
// through, and its four worst dents' paint chips. And its dents: a part with any is drawn by a dented
// twin (a procedural mesh made from its .glb, cut finer and pressed where the dents are, with the same
// materials), its own mesh hidden in game; made again only when its dents change.
#pragma once

#include "CoreMinimal.h"
#include "Workshop/DIWorkshopTypes.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;

namespace DIConditionLook
{
void Apply(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F);
// The dented twin drawing C, if it has one (the tests).
UProceduralMeshComponent* TwinOf(const UStaticMeshComponent* C);
// Keeps every twin wearing what its part wears (materials swapped by other looks, the mud's and the
// water's custom data): called each frame by UDIConditionSubsystem.
void SyncTwins();
}
