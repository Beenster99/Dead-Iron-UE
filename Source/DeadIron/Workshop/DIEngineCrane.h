// The workshop's engine crane (Dead Iron's Kelso: a hand crane on castors, change set 222): pushed by
// its handle, its chain wound in and out by hand, its hook taking any part with a lifting eye (the
// engine, the gearbox) that is unbolted and clear. Parts over Tuning.HandMost (150 kg) come off only
// this way. Drawn for now with engine shapes (a base, a mast, a boom and a chain) until a model is made.
//
// Host-owned and replicated: the hook's drop, who pushes it, and what hangs on it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIEngineCrane.generated.h"

class APawn;
class ADILoosePart;
class UStaticMeshComponent;
class USceneComponent;

UCLASS()
class ADIEngineCrane : public AActor
{
	GENERATED_BODY()

public:
	ADIEngineCrane();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	USceneComponent* HookPoint() const { return Hook; }
	APawn* Pusher() const { return PushedBy; }
	ADILoosePart* Load() const { return Hung; }
	float Drop() const { return HookDrop; }

	// Host.
	void HostPush(APawn* Who);
	void HostLetGo();
	void HostWinch(float Rate, float Dt);   // + lets out (down), - winds in (up), cm/s
	void HostSetLoad(ADILoosePart* Part) { Hung = Part; }

	// The boom's tip above the floor (cm) and how far the chain can drop from it.
	static constexpr float TipHeight = 260.f;
	static constexpr float MostDrop = 230.f;
	static constexpr float WinchSpeed = 25.f;
	// How near the hook must be to a part's eye to take it (cm).
	static constexpr float HookReach = 35.f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Base;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mast;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Boom;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Chain;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Hook;

	UPROPERTY(ReplicatedUsing = OnRep_Drop)
	float HookDrop = 60.f;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PushedBy;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> Hung;

	UFUNCTION()
	void OnRep_Drop();
};
