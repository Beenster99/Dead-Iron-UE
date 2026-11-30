#include "Vehicle/DIShapeLook.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace DIShapeLook
{
UMaterialInstanceDynamic* Make(UObject* Outer, const FLinearColor& Colour, const TCHAR* Kind, float Metallic, float Roughness)
{
	const FString Path = FString::Printf(TEXT("/Game/Vehicles/Materials/M_DIVehicle_%s.M_DIVehicle_%s"), Kind, Kind);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *Path);
	if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Colour);
	M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	return M;
}
} // namespace DIShapeLook
