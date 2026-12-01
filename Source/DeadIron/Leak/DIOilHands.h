// A player's hands with the rag and the degreaser (Docs/OilLeaks.md): added to every ADICharacter by
// UDILeakSubsystem. The owner's machine finds which of her engine's pieces they look at and says on the
// prompt line what they can do; the host checks they're near and does it.
//
//   The rag in hand, looking at a piece of her engine (block, head, rocker cover, sump, oil filter)
//                               left mouse: wipe it. Every run of oil over it comes clean, to start again from
//                               its leak: run her a minute, and the highest piece wet with fresh oil is the leak
//   The degreaser in hand, looking at her engine
//                               hold left mouse: spray her engine; after a couple of seconds all of it is clean
//
// The kit's ClaimAim decides between things looked at (claim "oil").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIOilHands.generated.h"

class ADITruck;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIOilHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIOilHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 220.f;
	static constexpr float HostNear = 450.f;
	// How long the degreaser is held on her engine to clean it (s).
	static constexpr float DegreaseHold = 2.0f;
	static const FName Claim;

	// Host: the rag on Part of her (from the player's hands), the degreaser over her engine.
	UFUNCTION(Server, Reliable)
	void ServerWipe(ADITruck* Truck, FName Part);
	UFUNCTION(Server, Reliable)
	void ServerDegrease(ADITruck* Truck);

private:
	APlayerController* LocalPC() const;
	void Local(float Dt);
	bool HostNearTo(const ADITruck* T) const;
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	float Held = 0.f;
	float SprayFor = 0.f;
	bool bHeldDone = false;
};
