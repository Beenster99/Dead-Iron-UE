// A player's hands at a trailer, on foot (Docs/Trailer.md): added to every ADICharacter by
// UDITrailerSubsystem. The owner's machine finds the trailer they stand at and says what J does there;
// the host checks they are near and does it (UDITrailerComponent's Host* calls).
//
//   J at her coupling   let her go off the ball (jockey down, her handbrake on), or couple her to the
//                       tow hook in reach (she also couples herself when a truck backs up slowly)
//   J at her rear doors with something carried: load it (it goes in the next free place from the
//                       front); with empty hands: take out the thing nearest the doors
// Her doors open and shut as any truck's panels do (the workshop's hands: left mouse on a door).
//   Work at her drawbar, empty-handed, standing alone: take her to walk her about by hand (push or
//                       pull); Work again lets her go and she stands, her handbrake on.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITrailerHands.generated.h"

class APlayerController;
class UDIKitComponent;
class UDITrailerComponent;

UENUM()
enum class EDITrailerAct : uint8
{
	None,
	Hitch,
	Load,
	Unload,
};

UCLASS(ClassGroup = (DeadIron))
class UDITrailerHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITrailerHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) you stand to her coupling or her doors for J; how near the host wants you.
	static constexpr float AtCoupling = 170.f;
	static constexpr float AtDoors = 180.f;
	static constexpr float HostNear = 450.f;
	// The trailer this player has by the drawbar (owner's machine; the tests look), or null.
	UDITrailerComponent* Walking() const { return Holding.Get(); }

	// The owner's machine: what J does now, and at which trailer (None / null: nothing).
	EDITrailerAct Can() const { return Act; }
	UDITrailerComponent* At() const { return Aim.Get(); }

private:
	APlayerController* LocalPC() const;
	UDIKitComponent* Kit() const;
	void Local();
	TWeakObjectPtr<UDITrailerComponent> Aim;
	EDITrailerAct Act = EDITrailerAct::None;

	UFUNCTION(Server, Reliable)
	void ServerAct(UDITrailerComponent* Trailer, EDITrailerAct What);
	UFUNCTION(Server, Reliable)
	void ServerHold(UDITrailerComponent* Trailer, bool bHold);
	// The trailer this player has by the drawbar (the owner's machine), or null.
	TWeakObjectPtr<UDITrailerComponent> Holding;
	bool bKitFirst = false;
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
};
