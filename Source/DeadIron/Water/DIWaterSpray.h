// SPRAY AND SPLASH, drawn (Docs/Water.md, W3): the drops and mist FWaterSpray (Sim/Water/Spray.h) throws
// from every truck's wheels in water, a breaking bow wave at her front, a plunge as she or a player
// arrives in the water fast, and the water dripping off her after she comes out. What is thrown is decided
// here (Sim/Water/Spray, so the ripples and the tests see the same drops); each frame's new drops and mist
// puffs are sent to the hand-authored Niagara system NS_DIWheelSpray (Docs/WorkshopFx.md), which flies,
// sheets and splashes them on the GPU. One per machine that draws, spawned by UDIWaterSubsystem; never
// replicated: each machine throws its own from what it draws of each wheel and player. A drop falling back
// on the water rings the ripples (ADIWaterRipples::AddDrop).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Water/Spray.h"
#include "DIWaterSpray.generated.h"

class UNiagaraComponent;

UCLASS(NotPlaceable, Transient)
class ADIWaterSpray : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterSpray();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** For the tests: drops in the air now, and the most seen. */
	int32 Flying() const { return Spray.Flying(); }
	int32 MostFlying() const { return Most; }
	// Drops sent to Niagara in all, and the system drawing them (null when it's missing).
	int64 SentToNiagara() const { return Sent; }
	UNiagaraComponent* Niagara() const { return Fx; }

private:
	UPROPERTY()
	TObjectPtr<UNiagaraComponent> Fx;

	DeadIronSim::FWaterSpray Spray;
	// Each pool slot's life and each puff's age last frame (a rise is a new throw), and what is sent.
	TArray<double> WasLife, WasAge;
	TArray<FVector4f> BornAt, BornVel, MistAt, MistVel;
	TArray<float> BornWater;
	bool bWasFlying = false, bWasSending = false;
	int32 Most = 0;
	int64 Sent = 0;
	double Quiet = 1e9;

	// What each wheel and player was doing last frame: where (cm), how deep (m).
	struct FWas
	{
		TArray<FVector> Feet;
		TArray<double> Depth;
		double DryFor = 1e9;     // s since any wheel was in water
		double Deepest = 0.0;    // m, the deepest she was in, this wetting
	};
	TMap<TWeakObjectPtr<AActor>, FWas> Was;
};
