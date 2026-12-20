// The lifting bag's hands (Recovery/DILiftBag; Docs/Recovery.md "The lifting bag"): on every ADICharacter, in place of
// the old Backspace auto-right (the person, 16 Dec 2026). All on the left mouse (Work), as every interaction:
//
//   the bag in hand (Tab: the backpack), looking at a truck on its side or roof   lay the bag where it stands it up best
//   the bag in hand, looking at a truck on its wheels                           lay it under her chassis, the side or end you stand at
//   looking at a laid bag's hose end, its hose off                               put it on the exhaust its hose reaches
//   looking at it with its hose on an exhaust                                    take the hose off (the bag lets down)
//   the foot pump in hand, looking at a laid bag (held)                          tread it up
//   looking at your own bag, let down and its hose off                           roll it up into your pack
//
// Looking at a bag, the prompt also says how high it is, its pressure and what it lifts.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DILiftBagHands.generated.h"

class ADILiftBag;
class ADITruck;
class APlayerController;
class UDIKitComponent;

UCLASS(ClassGroup = (DeadIron))
class UDILiftBagHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDILiftBagHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static const FName Claim;
	// How far a laid bag (its hose's end, its body) is worked from (cm).
	static constexpr float Reach = 350.f;

	UFUNCTION(Server, Reliable) void ServerLay(ADITruck* Truck);
	UFUNCTION(Server, Reliable) void ServerHoseOn(ADILiftBag* Bag);
	UFUNCTION(Server, Reliable) void ServerHoseOff(ADILiftBag* Bag);
	UFUNCTION(Server, Unreliable) void ServerPump(ADILiftBag* Bag, float Seconds);
	UFUNCTION(Server, Reliable) void ServerRollUp(ADILiftBag* Bag);

	// The owner's machine: what the hands say now (for the tests).
	FString PromptNow() const { return Prompt; }

private:
	APlayerController* LocalPC() const;
	void Local(float Dt);
	// The truck lying over that the bag in hand would be laid by (null: none in reach).
	ADITruck* TruckToLay(const FVector& Eye, const FVector& Dir) const;
	// The laid bag looked at: its hose's end (bHose) or its body; null for none.
	ADILiftBag* BagLooked(const FVector& Eye, const FVector& Dir, bool& bHose, float& Dist) const;
	UFUNCTION(Client, Reliable) void ClientSay(const FString& S);
	void Tell(const FString& Why);
	FString Prompt;
	float SendClock = 0.f;
	float StrokeFor = 0.f;
};
