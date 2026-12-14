// A player's hands with ratchet straps (Docs/Cargo.md "Ratchet straps"): added to every ADICharacter by
// UDICargoSubsystem.
//
//   A ratchet strap in your hands, looking at something loose on a truck's bed or roof (a part, a thing of the
//   kit, the shed's equipment):   left mouse straps it down (the strap is used: it's over the load now)
//   Empty hands, looking at a load strapped down:   left mouse undoes the strap (back into your pack)
//   A ratchet strap in your hands, looking at a wheel of a truck carried on a deck with lashing rings (the car
//   transporter's bed): left mouse straps that wheel down to the rings (UDIHaulSubsystem::HostStrap); empty
//   hands on a strapped wheel undo it.
//
// It looks before the kit and the workshop do (it claims the look: Docs/Kit.md ClaimAim), so the click that
// straps or unstraps a load isn't also a put-down of the strap or a pick-up of the load.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIStrapHands.generated.h"

class APlayerController;
class UDICargoComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIStrapHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIStrapHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// The owner's machine: the load looked at that a click would strap or unstrap now (tests), and on which truck.
	AActor* AimThing() const { return Thing.Get(); }
	UDICargoComponent* AimCargo() const { return Cargo.Get(); }

	// Host: what the click asks (the tests call these too).
	UFUNCTION(Server, Reliable)
	void ServerStrap(UDICargoComponent* On, AActor* Load);
	UFUNCTION(Server, Reliable)
	void ServerUnstrap(UDICargoComponent* On, AActor* Load);
	UFUNCTION(Server, Reliable)
	void ServerStrapWheel(class ADITruck* Truck, int32 Wheel, bool bOn);
	// (Host) the same, for the tests: "" when done, else why not.
	FString HostStrapWheel(class ADITruck* Truck, int32 Wheel, bool bOn);
	// The owner's machine: the carried truck's wheel looked at that a click would strap or unstrap (-1: none).
	class ADITruck* AimWheelTruck() const { return WheelTruck.Get(); }
	int32 AimWheel() const { return WheelAim; }

	static const FName By;   // its claim on the look ("cargo")

private:
	APlayerController* LocalPC() const;
	bool Pressed(const FKey& K) const;
	void Local();
	bool bOrdered = false;
	TWeakObjectPtr<AActor> Thing;
	TWeakObjectPtr<UDICargoComponent> Cargo;
	TWeakObjectPtr<class ADITruck> WheelTruck;
	int32 WheelAim = -1;
	// A look at a carried truck's wheel: claims it and works the click if so.
	bool LocalWheel(class UDIKitComponent* K, const FHitResult& Hit, bool bStrapInHand, bool bEmpty);

	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
