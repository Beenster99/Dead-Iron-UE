// The cloud guard (torque-shed-ue's TorqueCloudGuard, round 141): a volumetric cloud whose material isn't
// a working Volume material stops the engine on an assert as soon as it draws the sky. Before the first
// frame of every game world this puts our own cloud (M_DICloud, Tools/ue_build_weather.py) on the level's
// Volumetric Cloud if it is a working Volume material, else the engine's own cloud, else hides the cloud.
// -DIEngineCloud keeps the engine's cloud whatever (to compare, or to be safe).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICloudGuard.generated.h"

namespace DICloudGuard
{
// Check the world's clouds (each cloud once). True when a cloud left showing wears our own material.
bool Check(UWorld* World);
// Why a cloud material won't do (empty when it will): Volume domain, used with Volumetric Cloud, compiled.
FString WhyNot(class UMaterialInterface* Mat, UWorld* World);
// Our own cloud material, if it is built.
class UMaterialInterface* OurCloud();
}

UCLASS()
class UDICloudGuard : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldComponentsUpdated(UWorld& World) override;
	virtual void OnWorldBeginPlay(UWorld& World) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
