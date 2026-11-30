// A finish for the simple shapes drawn on a truck (a lever's rod and knob, a winch box, a ramp, a jack's
// ram): the trucks' own bare-metal look (Tools/ue_build_vehicle_materials.py, M_DIVehicle_<Kind>) in a
// colour, so they read as her steel and paint and not as grey boxes. Only if that material is missing
// (a project whose vehicle materials aren't built yet) the engine's basic shape material stands in.
#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;

namespace DIShapeLook
{
// Kind: one of the vehicle materials' kinds, "Steel" (bright, worked metal) or "BlackMetal" (painted).
UMaterialInstanceDynamic* Make(UObject* Outer, const FLinearColor& Colour, const TCHAR* Kind = TEXT("BlackMetal"), float Metallic = 0.f, float Roughness = 0.6f);
} // namespace DIShapeLook
