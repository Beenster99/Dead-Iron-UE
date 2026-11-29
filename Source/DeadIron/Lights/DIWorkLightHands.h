// A player's hands at the work lights (Docs/Lights.md): added to every ADICharacter by
// UDIWorkLightSubsystem. The owner's machine finds the light they look at (within reach) and says on the
// prompt line what they can do; the host checks they're near and does it (ADIWorkLight's Host* calls).
//
//   Interact (E, or the pad's A)          switch the light you look at on or off
//   Left mouse held (pad A held)          push it about in front of you (hands empty); let go of the button
//                                         and it stays (as all equipment: Docs/Gear.md)
//   Mouse wheel                           tilt its lamp up or down; pushing: push it further or nearer
//                                         (the under light goes under a truck from her side)
//   1 (empty hands), G                    let go of it too
//
// The kit's ClaimAim decides between things looked at: a light nearer than the noticeboard, a part of a
// truck or a thing of the kit has the look (claim "worklight").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIWorkLightHands.generated.h"

class ADIWorkLight;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIWorkLightHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWorkLightHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How far your eyes reach to a light (cm), and how near the host wants you.
	static constexpr float Reach = 280.f;
	static constexpr float HostNear = 450.f;
	static const FName Claim;

	// The owner's machine: the light looked at this frame (null: none), and the one they push.
	ADIWorkLight* At() const { return Aim.Get(); }
	ADIWorkLight* Pushing() const;

	// What the keys do, sent to the host (the tests call these as the keys would).
	void Switch(ADIWorkLight* L);
	void Push(ADIWorkLight* L);
	void LetGo();
	void Adjust(ADIWorkLight* L, int32 Notches);

private:
	APlayerController* LocalPC() const;
	void Local();
	ADIWorkLight* LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
	TWeakObjectPtr<ADIWorkLight> Aim;
	// A pad's A went down at this light at this time (A is both Work and Interact there: a tap switches
	// it, a hold pushes it).
	TWeakObjectPtr<ADIWorkLight> PressedAt;
	double PressedTime = 0.0;
	bool bBound = false;   // (host: bound to the kit's BusyLetGo)

	UFUNCTION(Server, Reliable)
	void ServerSwitch(ADIWorkLight* L);
	UFUNCTION(Server, Reliable)
	void ServerPush(ADIWorkLight* L);
	UFUNCTION(Server, Reliable)
	void ServerLetGo();
	UFUNCTION(Server, Reliable)
	void ServerAdjust(ADIWorkLight* L, int32 Notches);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	bool HostNearTo(const ADIWorkLight* L) const;
};
