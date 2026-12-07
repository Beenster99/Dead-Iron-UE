// A fallen tree across a rumoured wreck (Docs/Wreck.md, Sim/Wreck/Wreck.h Log): the estate's bare tree laid
// down, its root on the ground and its trunk resting on the wreck. The host's UDIWreckSubsystem moves it as a
// winch drags it; every machine puts the recovery world's spare anchor it was given where its hook goes, so a
// hook or strap goes on it as on any tree.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWreckLog.generated.h"

class UStaticMeshComponent;

UCLASS()
class ADIWreckLog : public AActor
{
	GENERATED_BODY()

public:
	ADIWreckLog();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	// Its spare anchor (UDIRecoverySubsystem::SpareAnchors), and where its hook goes (sim m: x, y up, z).
	UPROPERTY(Replicated) int32 Anchor = -1;
	UPROPERTY(Replicated) FVector HookAt = FVector::ZeroVector;
	// The mesh (wreck.json fallenTree asset), so every machine loads the same.
	UPROPERTY(ReplicatedUsing = OnRep_Asset) FString Asset;

	void HostSet(int32 InAnchor, const FString& InAsset);

private:
	UFUNCTION() void OnRep_Asset();
	void Place();
};
