// The yard's scrap skip (Docs/Scrap.md): the host stands Mr Hughes's skip (Scrap/ADIScrapSkip) on the shed's
// DIScrapSkip spot (Data/Shed/layout.json, placed by Tools/shed/ue_shed.py) from the start of every game, and gives
// every player on foot their hands at it (Scrap/UDIScrapHands).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIScrapSubsystem.generated.h"

class ADIScrapSkip;

UCLASS()
class UDIScrapSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIScrapSubsystem* Get(const UObject* WorldContext);
	static const FName SpotTag;

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Host: the skip stood in this world (null: no spot for one here yet).
	ADIScrapSkip* Skip() const { return Made.Get(); }

private:
	TArray<TWeakObjectPtr<AActor>> Arrived;
	TWeakObjectPtr<ADIScrapSkip> Made;
	FDelegateHandle SpawnedHandle;
	double LookedAt = -100.0;
	// Host: the skip on its spot, if there is one and it hasn't one yet (looked for every couple of seconds: the
	// shed's spots can come in after the world starts).
	void FindSpot(UWorld& W);
};
