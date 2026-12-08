// The small fittings modelled for the game (Tools/fittings/blender_fittings.py; Docs/Tools.md "Fittings"):
// the cab lamp, the engine's hand levers and the winch box, the loading ramps, the jack's ram, the axle stand's
// pin, the MIG torch, the air line's plug, the clock's hands and the charger's clamps. Imported to
// /Game/Fittings/SM_<Name> by Tools/fittings/ue_import_fittings.py (cooked: Config/DefaultGame.ini).
//
// Each is modelled in its own frame (Blender's: x, y, z as its builder's notes say, metres; here centimetres)
// and carries a "Frame" socket on its origin whose X and Z are the model's x and z, so what draws it places the
// model's own frame and never depends on the axes the glTF importer laid the mesh in. (Unreal is left-handed: the
// frame's Y is the model's -y.)
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

namespace DIFittings
{
// /Game/Fittings/SM_<Name>, loaded once; null (with one warning naming the importer) if it isn't imported.
UStaticMesh* Mesh(const TCHAR* Name);

// The mesh's Frame socket: the model's own frame in the mesh's (identity if it has none).
FTransform Frame(const UStaticMesh* M);

// The transform for a component drawing M so that the model's frame lands on Want (in the component's parent
// space, or the world's for an absolute one), stretched by Scale along the model's own x, y and z.
FTransform Put(const UStaticMesh* M, const FTransform& Want, const FVector& Scale = FVector::OneVector);

// A socket of M in the model's own frame (cm); Else if it has no such socket.
FVector At(const UStaticMesh* M, FName Socket, const FVector& Else = FVector::ZeroVector);
} // namespace DIFittings
