// CLOSING THE GAME LOOP, stage L2 (Docs/Loop.md "Stage L2"): handing a commissioned truck over, on every player.
//
// When the team's truck stands at the customer's place meeting every must-have, its job sheet says so
// (Loop/UDICommissionSheet::Ready). Looking at the truck on foot with empty hands, the prompt says "Left click:
// hand the Ranger over to Morag Galbraith for 5,600 pounds", and the click asks the host
// (UDICommissionSubsystem::HostHandOver), which looks it over again and pays. The host also says through it
// what a customer finds short ("It won't start, and the brakes need seeing to.").
#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "DICommissionHands.generated.h"

class ADITruck;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDICommissionHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDICommissionHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// The owner's machine: the truck a click would hand over now (tests).
	ADITruck* AimTruck() const { return Aimed.Get(); }

	UFUNCTION(Server, Reliable)
	void ServerHandOver(ADITruck* Truck);
	// Host: a line for this player's prompt band (what the customer says).
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	static const FName By;   // its claim on the look ("commission")

private:
	TWeakObjectPtr<ADITruck> Aimed;
	bool bOrdered = false;
	APlayerController* LocalPC() const;
	bool Pressed(const FKey& K) const;
	void Local();
};
