// The team's shed upgrades as every machine sees them (Docs/Upgrades.md): one per level, spawned by the
// host's UDIUpgradeSubsystem, replicating the ids the team owns. Every machine's subsystem shows the
// owned upgrades' props (and hides the rest) when they arrive.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIUpgradeState.generated.h"

UCLASS(NotPlaceable)
class ADIUpgradeState : public AActor
{
	GENERATED_BODY()

public:
	ADIUpgradeState();
	static ADIUpgradeState* Find(const UObject* WorldContext);

	const TArray<FString>& Owned() const { return Ids; }
	// Host: the whole owned list (sorted ids).
	void HostSet(const TArray<FString>& InIds);
	// The yard floodlights' own switch (beside the shed's light switch): on when a game starts.
	bool YardLightsOn() const { return bYardLights; }
	void HostSetYardLights(bool bOn);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Ids)
	TArray<FString> Ids;
	UFUNCTION()
	void OnRep_Ids();
	UPROPERTY(Replicated)
	bool bYardLights = true;
};
