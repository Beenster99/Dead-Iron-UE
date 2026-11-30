// The drain tub and the waste oil drum (Docs/Fix.md "Oil changes and coolant flushes"; the person,
// 2026-11-30: "We may need to add a tub to catch oil/water in and a place to pour our waste"). Both are
// fluid cans (Kit/ADIFluidCan: drawn see-through with what's in them sloshing, shapes in Sim/Kit/Fluids)
// that come empty and fill with waste: the tub slid under a truck catches her oil from her sump plug's
// hole or her coolant from her radiator's drain tap (Fix/UDIDrainLook), and, carried to the drum, is
// tipped into its funnel (Fix/UDIFixHands, hold left mouse). The parts van takes the drum's waste away
// when it calls, if the drum stands by the delivery spot (Shop/UDIShopSubsystem::HostVanTakesWaste).
//
// Its Amount is the litres of waste in it; OilShare how much of that is oil (the rest coolant), for its
// colour and for what a spill of it leaves.
#pragma once

#include "CoreMinimal.h"
#include "Kit/DIFluidCan.h"
#include "DIDrainTub.generated.h"

UCLASS()
class ADIDrainTub : public ADIFluidCan
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// The kit kinds (Data/Kit/items.json).
	static const FName TubKind;
	static const FName DrumKind;
	bool IsTub() const { return Kind() == TubKind; }
	bool IsDrum() const { return Kind() == DrumKind; }

	// How much more it takes (litres), and how much of what's in it is oil (0..1).
	float Room() const;
	float OilShare() const { return Oil; }
	// Its open top's middle (world, cm) and how far across it catches (cm): the tub's rim, the drum's funnel.
	FVector MouthWorld() const;
	float MouthRadius() const;

	// Host: waste run into it (litres of oil and of coolant); returns what it took (no more than its room).
	float HostCatch(float OilLitres, float CoolantLitres);
	// Host: up to Litres tipped out of it into Into (the drum); returns what went in.
	float HostTipInto(ADIDrainTub* Into, float Litres);
	// Host: emptied (the parts van took it). Returns the litres taken.
	float HostEmpty();

	// Every drain tub or waste drum lying (not held) in the world whose mouth is under From (world, cm):
	// what runs out at From falls into it. The drum's funnel takes it too. Null if none.
	static ADIDrainTub* UnderPoint(UWorld* World, const FVector& From, float Below = 250.f);

protected:
	virtual FLinearColor LiquidColour() const override;

private:
	UPROPERTY(Replicated)
	float Oil = 1.f;
};
