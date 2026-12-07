// The truck tyre changer (the person, 3 Dec 2026: "a proper industrial wheel tool like Torque Shed's"; 7 Dec:
// tyres wear with the miles and the changer puts new ones on, and tyre upgrades need it). Rules: Sim/Bench/Tyres.h.
//
// The "tyre_changer" upgrade's prop (Tools/upgrades/blender_kit_models.py: a turntable with its jaws, the mount
// head's arm, the bead breaker's paddle and a control column with four buttons). This actor goes with it:
//   - carry a wheel off a truck to it and click the turntable: it's laid on it (ADILoosePart::HostStow);
//   - at the column: click Clamp, hold Bead, hold Turn (old tyre off), hold Turn again (a new tyre on, 60 pounds),
//     hold Inflate, click Clamp to let it go: a good wheel (its tread, perished and noTyre faults gone);
//   - with it unclamped, a click on the wheel picks it up as any loose part.
// The kit points (Data/Upgrades/Models/kit_points.json tyre_changer, cm: x across, y up, z out of its front) are on
// the prop as (x, z, y). The host owns its step; the step and how far the held button's work is replicate.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DITyreChanger.generated.h"

class ADILoosePart;
class UAudioComponent;

UCLASS(NotPlaceable)
class ADITyreChanger : public AActor
{
	GENERATED_BODY()

public:
	ADITyreChanger();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static ADITyreChanger* Find(const UObject* WorldContext);
	static ADITyreChanger* HostEnsure(UWorld* World);
	// Whether the shed has one (bought, standing): tyre upgrades are fitted only then.
	static bool Owned(const UObject* WorldContext);

	AActor* Prop() const;
	bool IsInUse() const;
	FVector ChuckAt() const;
	// A button on the control column: 0 Clamp, 1 Bead, 2 Turn, 3 Inflate (Tyres::EButton).
	FVector ButtonAt(int32 Button) const;
	static FString ButtonName(int32 Button);
	ADILoosePart* OnTable() const;
	static FString Refusal(const ADILoosePart* L);

	int32 Step() const { return StepNow; }   // Tyres::EStep
	float Work() const { return WorkDone; }  // 0..1 of the held button's step
	FString NextWords() const;

	// Host: laid on the turntable.
	bool HostLay(ADILoosePart* L, FString& Why);
	// Host: a button pressed (Held 0) or held for Held more seconds. False and Why when it does nothing now.
	bool HostButton(int32 Button, float Held, FString& Why);

private:
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Voice;
	UPROPERTY(Replicated)
	int32 StepNow = 0;
	UPROPERTY(Replicated)
	float WorkDone = 0.f;
	int32 WorkButton = -1;
	double LastHeldAt = -1.0;
	mutable TWeakObjectPtr<AActor> PropFound;
	FVector OnProp(const FVector& KitPoint) const;
	void HostNewTyre(ADILoosePart* L);
};
