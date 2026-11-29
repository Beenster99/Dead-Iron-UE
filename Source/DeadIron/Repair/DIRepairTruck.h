// A truck's track rod, for dent and bend repair (Docs/Repair.md): how bent it is (0 straight .. 1),
// replicated so every machine's hands can say so. The host keeps the truck sim's fault ("trackRod",
// "bent": Sim/Repair) in step with it, which pulls her steering (Sim/Vehicle/Truck.cpp). Added to every
// truck by UDIRepairSubsystem.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "DIRepairTruck.generated.h"

class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDIRepairTruck : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRepairTruck();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UDIRepairTruck* Of(const AActor* Truck);
	ADITruck* Truck() const;

	float TrackRod() const { return Rod; }
	// Host: the rod's bend set (clamped 0..1), and written into her sim.
	void HostSetRod(float Bend);
	// Host: dealt once, as she arrives (an old wreck's years).
	bool bDealt = false;

	// Where her track rod is (world, cm): her front axle's middle, a hand's height under it. False if
	// she has no sim yet.
	bool RodAt(FVector& Out) const;
	// Her front axle's line along her (design frame z, m), for knocks.
	double FrontZ() const;
	// Host: a repair sound heard on every machine (EDIRepairSound), at At.
	void HostSound(uint8 Which, const FVector& At, float Tone = 1.f) { MulticastSound(Which, At, Tone); }

private:
	UPROPERTY(Replicated)
	float Rod = 0.f;
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSound(uint8 Which, FVector_NetQuantize At, float Tone);
};
