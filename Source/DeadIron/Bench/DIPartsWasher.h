// The parts washer (the person, 3 Dec 2026: "The parts washer needs a new model and parts need to be placed in the
// tray, then the interaction should follow the same rules as the new sandblast/prime/paint style - we need to see
// grime being removed for it to be enjoyable").
//
// The "parts_washer" upgrade's prop (Prop:parts_washer, Tools/upgrades/blender_kit_models.py: the red tank, its lid
// propped open, the tray across its top, the pump box with its switch on its left end). This actor goes with it:
//
//   - carry a loose part to it and click the tray: it's laid in the tray (ADILoosePart::HostStow on the prop);
//   - click the pump's switch: the solvent runs through the flow-through brush (its hum);
//   - with the pump on and empty hands, hold the left mouse on the part: the brush scrubs where you look, and the
//     grime comes off stroke by stroke where it has been (Workshop/FDISprayJob in its wash mode, M_SprayCoat's Wash:
//     the overlay is the grime still on it). At 80 % clean the rest comes off by itself (as blasting and painting),
//     its Grime goes to 0 on the host, and the parts book pays more for it;
//   - click it again when it's clean (or with the pump off) and you pick it up as any loose part.
//
// The kit points (Data/Upgrades/Models/kit_points.json parts_washer, cm: x across, y up, z out of its front) are on
// the prop as (x, z, y). The host owns it; the pump replicates. Each machine scrubs its own look; the share
// scrubbed goes to the host from whoever is scrubbing (UDIBenchHands).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIPartsWasher.generated.h"

class ADILoosePart;
class UAudioComponent;

UCLASS(NotPlaceable)
class ADIPartsWasher : public AActor
{
	GENERATED_BODY()

public:
	ADIPartsWasher();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static ADIPartsWasher* Find(const UObject* WorldContext);
	static ADIPartsWasher* HostEnsure(UWorld* World);

	AActor* Prop() const;
	bool IsInUse() const;
	FVector TrayAt() const;
	FVector SwitchAt() const;
	// The part lying in its tray, if any.
	ADILoosePart* InTray() const;
	// Why a part won't go in the tray (empty: it will).
	static FString Refusal(const ADILoosePart* L);

	bool PumpOn() const { return bPump; }
	void HostSwitch();
	// Host: laid in the tray, lying flat across it.
	bool HostLay(ADILoosePart* L, FString& Why);
	// Host: the share of it scrubbed clean (from the hands that scrub it). At Finish the rest comes off.
	void HostScrubbed(ADILoosePart* L, float Share);

	static constexpr float Finish = 0.8f;     // (as blasting and painting: the rest comes off by itself)
	static constexpr double MostCm = 140.0;   // the longest part that lies across its tray

private:
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> PumpVoice;
	UPROPERTY(Replicated)
	bool bPump = false;
	mutable TWeakObjectPtr<AActor> PropFound;
	FVector OnProp(const FVector& KitPoint) const;
};
