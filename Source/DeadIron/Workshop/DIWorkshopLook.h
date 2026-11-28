// Draws a part's paint and rust on its mesh: each paintable slot (paint, paint_frame, paint_engine,
// paint_trim) gets its own instance of M_DIVehiclePaint (Tools/ue_build_workshop.py) with the look
// Sim/Workshop's LookOf works out (Dead Iron's own colour as she came, bare blasted steel, primer, or a
// Torque Shed colour and finish), and the rust, grime and patchiness laid over it in the material. The
// bare slots (raw steel, rubber, glass) are left as imported. One material, one layer of geometry: no
// z-fighting.
#pragma once

#include "CoreMinimal.h"
#include "Workshop/DIWorkshopTypes.h"

class UStaticMeshComponent;
class UMaterialInterface;
struct FDIWorkDraw;

namespace DIWorkshopLook
{
UMaterialInterface* PaintMaterial();
// The look of F on the mesh drawn by C (a part of Kind, Part: its surfaces' own colours from the register),
// and over it the work done where it was done (Work: its work map, DIWorkMaps; null if none).
void Apply(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F, const FDIWorkDraw* Work = nullptr);
// A starting finish for a part of an old truck: Rust and Grime of her age (0 .. 1).
FDIPartFinish Starting(FName Part, float Age);
}
