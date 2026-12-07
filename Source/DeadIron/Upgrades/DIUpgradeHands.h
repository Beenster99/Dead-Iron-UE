// A player's hands for the shed upgrades (Docs/Upgrades.md): added to every ADICharacter by the host's
// UDIUpgradeSubsystem. The noticeboard's Upgrades page buys through Buy (the host checks and charges);
// at an owned upgrade that does something (the stove, the wireless) the owner's machine says so on the
// prompt line and Interact (E, or the pad's A) asks the host to do it.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIUpgradeHands.generated.h"

class ADITruck;
class ADIRollerDoor;

class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIUpgradeHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIUpgradeHands();
	static UDIUpgradeHands* Of(const AActor* Owner);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 600.f;

	// The owner's machine: buy an upgrade (the page's buttons); use one (as Interact does at it).
	void Buy(const FString& Id);
	void Use(const FString& Id);
	// The owner's machine: the upgrade whose prop you look at (empty: none).
	const FString& At() const { return Looking; }
	// The last thing the host said back (the page shows it).
	FString LastSaid;
	double LastSaidAt = -100.0;

private:
	APlayerController* LocalPC() const;
	FString Looking;

	UFUNCTION(Server, Reliable)
	void ServerBuy(const FString& Id);
	UFUNCTION(Server, Reliable)
	void ServerUse(const FString& Id);
	// (Vehicle upgrades V5) Interact at an upgrade on a truck that does something (the Wayfarer's tea stove).
	UFUNCTION(Server, Reliable)
	void ServerUseOnTruck(ADITruck* Truck, FName Part);
	// The fourth wall's roller doors (Upgrades/DIRollerDoor): a press at one's switch or curtain.
	UFUNCTION(Server, Reliable)
	void ServerDoor(ADIRollerDoor* Door, uint8 Button);
	// The yard floodlights' own switch (UDIUpgradeSubsystem::YardSwitch): flipped.
	UFUNCTION(Server, Reliable)
	void ServerYardLights();
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	bool NearBoard() const;
};
