// The overhead hoists (Docs/Hoist.md), on the host: one ADIOverheadHoist on each runway the level marks
// (TargetPoints tagged DIHoistWest and DIHoistEast at the trolley's two end stops on the beam's underside,
// placed by Tools/shed/ue_shed.py from Data/Shed/layout.json), each with its remote in the cradle tagged
// DIHoistCradle; and each player's hands for the remote (UDIHoistHands on every character).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIHoistSubsystem.generated.h"

class ADIOverheadHoist;

UCLASS()
class UDIHoistSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIHoistSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Every hoist in the level (both sides: clients find them as they arrive).
	TArray<ADIOverheadHoist*> Hoists() const;

private:
	void StandHoists(UWorld& World);
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
};
