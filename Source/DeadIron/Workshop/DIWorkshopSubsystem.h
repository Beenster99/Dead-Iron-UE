// The workshop in the world (Stages 4 and 5: teardown and paint). The host gives every truck her
// teardown (UDITeardownComponent) and every player on foot their hands (UDIWorkshopHands), as they
// arrive; both replicate, so every machine has them. The engine crane is ordered at the shed's noticeboard
// (Shed/DIShedSubsystem, which calls SpawnCrane).
// Every machine keeps the list of trucks' teardowns, for the hands to look along.
//
// Console (host):
//   DI.Crane              stands an engine crane 3 m in front of you.
//   DI.TruckAge <0..1>    how old the trucks that arrive from now are (rust, bolt time). Default 0.5.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWorkshopSubsystem.generated.h"

class ADIEngineCrane;
class UDITeardownComponent;

UCLASS()
class UDIWorkshopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWorkshopSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void Register(UDITeardownComponent* T) { Teardowns.AddUnique(T); }
	void Unregister(UDITeardownComponent* T) { Teardowns.Remove(T); }
	const TArray<TWeakObjectPtr<UDITeardownComponent>>& All() const { return Teardowns; }

	// Host: an engine crane stood at a place, facing Yaw.
	ADIEngineCrane* SpawnCrane(const FVector& At, float Yaw);

	float NewTruckAge = 0.5f;
	// Host: fits a just-stood truck out now at that age (0 sound .. 1 a wreck), not NewTruckAge: the
	// noticeboard's second-hand vehicles (Shed/DIShedSubsystem, Docs/Shop.md).
	void HostFitOutAged(AActor* A, float Age);

private:
	TArray<TWeakObjectPtr<UDITeardownComponent>> Teardowns;
	// Host: what arrived since the last tick (fitted out a tick later, once it has finished spawning).
	TArray<TWeakObjectPtr<AActor>> Arrived;
	bool bCraneStood = false;
	FDelegateHandle SpawnedHandle;
	void FitOut(AActor* A);
};
