// Draws a part's paint and rust on its mesh: each paintable slot (paint, paint_frame, paint_engine,
// paint_trim) gets its own instance of M_DIVehiclePaint (Tools/ue_build_workshop.py) with the look
// Sim/Workshop's LookOf works out (Dead Iron's own colour as she came, bare blasted steel, primer, or a
// Torque Shed colour and finish), and the rust, grime and patchiness laid over it in the material. The
// bare slots (raw steel, rubber, glass) are left as imported. One material, one layer of geometry: no
// z-fighting. Every truck is the Blender rebuild now, so each part (/Game/Vehicles/<Title>/SM_...) gets M_DIVehicleSurface instead:
// the surface library aged by its own recipe (Docs/Surfaces.md), with the same parameters.
#pragma once

#include "CoreMinimal.h"
#include "Workshop/DIWorkshopTypes.h"

class UStaticMeshComponent;
class UMaterialInterface;
struct FDIWorkDraw;

namespace DIWorkshopLook
{
UMaterialInterface* PaintMaterial();
// The rebuilt trucks' material (M_DIVehicleSurface, Tools/ue_build_workshop.py); null if it isn't built.
UMaterialInterface* SurfaceMaterial();
// Which of the two a part drawn by C wears: the surface library on a rebuilt mesh, if it is built.
UMaterialInterface* MaterialFor(const UStaticMeshComponent* C);
// Whether M is one of the two (the instances Apply makes).
bool IsLookBase(const UMaterialInterface* M);
// The look of F on the mesh drawn by C (a part of Kind, Part: its surfaces' own colours from the register),
// and over it the work done where it was done (Work: its work map, DIWorkMaps; null if none).
// False when it couldn't yet (the part's mesh still loading, or its wear map still on its way): call again later.
bool Apply(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F, const FDIWorkDraw* Work = nullptr);
// A starting finish for a part of an old truck: Rust and Grime of her age (0 .. 1).
FDIPartFinish Starting(FName Part, float Age);
}
