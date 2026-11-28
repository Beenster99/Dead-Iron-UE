// A player's hands at a load floor, on foot (Docs/Cargo.md): added to every ADICharacter by
// UDICargoSubsystem. With a loose part in your hands (the workshop's: a wheel, a door, a starter) at a
// truck's bed or deck, behind a car's seats or at the box trailer's open doors:
//
//   J   put it in: it lies where it fits, nearest where you stand (Sim/Cargo), and rides with her
//
// Taken out again as any loose part is picked up (left mouse with empty hands). The owner's machine
// finds the floor and says what J does; the host checks they are near and does it.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DICargoHands.generated.h"

class APlayerController;
class UDICargoComponent;

UCLASS(ClassGroup = (DeadIron))
class UDICargoHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDICargoHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// The owner's machine: the floor J puts the carried part on now (null: none in reach).
	UDICargoComponent* At() const { return Aim.Get(); }

	// Host: what the tests and the keys ask (the same check either way).
	UFUNCTION(Server, Reliable)
	void ServerStow(UDICargoComponent* Cargo);

private:
	APlayerController* LocalPC() const;
	void Local();
	TWeakObjectPtr<UDICargoComponent> Aim;

	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
