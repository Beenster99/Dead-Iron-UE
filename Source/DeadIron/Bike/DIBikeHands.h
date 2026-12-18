// A player's hands by the motorbikes, on foot (Docs/Bikes.md): added to every ADICharacter by UDIBikeSubsystem.
// The owner's machine says what the keys do there; the host checks and does it.
//
//   Board (F) by a bike, at its seat: get on (ADICharacter::ServerBoard), or pick a fallen one up.
//   Work (click) in the lean-to at the back of the shed, empty-handed: a bike that is out (left in the field, lost
//                   down a burn) fetched back to its place there, its tank filled (the person, 18 Dec 2026: "click
//                   somewhere in the lean-to to have it respawned there").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIBikeHands.generated.h"

class ADIBike;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIBikeHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIBikeHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static UDIBikeHands* Of(const AActor* Owner);
	// Host: a line for this player's screen (wherever they play).
	void Tell(const FString& S);

	// A bike counts as out of the lean-to this far from its place there (cm).
	static constexpr float AwayCm = 400.f;

private:
	APlayerController* LocalPC() const;
	void Local();
	bool bKitFirst = false;
	UFUNCTION(Server, Reliable)
	void ServerFetch(ADIBike* Bike);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
