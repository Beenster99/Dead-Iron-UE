// A lorry's ramps (Docs/Haul.md): added by UDIHaulSubsystem to every truck whose kind has a deck. The host
// sets how far down they are and what the deck last said; every machine draws them (two steel ramps from
// her tail to the ground, folded up against it when raised; a tilt bed's plate along its slope), from her
// kind's deck numbers (hinge, crest, headboard) and her own ramps' length (hydraulic ramps are longer).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITruckRamps.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDITruckRamps : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckRamps();
	static UDITruckRamps* Of(const AActor* Truck);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	// Host (UDIHaulSubsystem): how they are now.
	void HostSet(float InOpen, bool bInWant, float InLength, bool bInTilt, bool bInPowered, bool bInLoaded);
	void HostSay(const FString& Line);

	// Every machine.
	float Open() const { return OpenNow; }
	bool Wanted() const { return bWant; }
	bool Powered() const { return bPowered; }
	bool Tilt() const { return bTilt; }
	bool Loaded() const { return bLoaded; }
	// Where her ramps are worked from: the crank (or a hydraulic ramp's lever) at her tail's right corner.
	FVector ControlAt() const;
	// Where the ramps' foot is on the ground behind her when they are down (Unreal's, cm).
	FVector FootAt() const;
	// What the deck last said ("Too heavy for her deck ..."), and a count that goes up each time.
	const FString& Line() const { return Said; }
	int32 LineCount() const { return SaidCount; }

private:
	UPROPERTY(Replicated)
	float OpenNow = 0.f;
	UPROPERTY(Replicated)
	bool bWant = false;
	UPROPERTY(Replicated)
	float Length = 0.f; // 0: her kind's
	UPROPERTY(Replicated)
	bool bTilt = false;
	UPROPERTY(Replicated)
	bool bPowered = false;
	UPROPERTY(Replicated)
	bool bLoaded = false;
	UPROPERTY(Replicated)
	FString Said;
	UPROPERTY(Replicated)
	int32 SaidCount = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Ramps;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Bed;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Steel;
	// What they were last drawn at (redrawn only when it changes).
	float DrawnOpen = -1.f, DrawnLength = -1.f;
	bool bDrawnTilt = false;
	void Draw();
};
