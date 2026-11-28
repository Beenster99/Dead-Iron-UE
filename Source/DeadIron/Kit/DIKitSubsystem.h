// Gives every player on foot their kit (UDIKitComponent) as they arrive, on the host; the component
// replicates, so every machine has it. Console (host): DI.Give <kind> [amount] puts a thing in your hands.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIKitSubsystem.generated.h"

UCLASS()
class UDIKitSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
};
