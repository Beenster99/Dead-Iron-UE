// A player's hands at the pressure washer (Docs/Washer.md): added to every ADICharacter by UDIWashSubsystem. The
// owner's machine finds what they look at and says on the prompt line what they can do; the host checks they're
// near and does it. Every control is the left mouse (or the pad's Work), as everything taken in hand:
//
//   Left mouse on the washer's plug   take it in hand; then left mouse on a wall socket or a generator plugs it
//                                     in (as a work light's: Lights/), anywhere else (or G) lets it go back
//                                     on its hook
//   Left mouse on the washer's gun    take the gun and lance from its holster (on its 18 m hose)
//   The gun in hand: hold left mouse  the trigger: with power, a fast narrow jet where you look, its mist round
//                                     where it hits and the mud coming off her. The prompt says how clean she
//                                     is; at 80% the rest comes off by itself
//   G with the gun                    put it back in its holster
//
// The kit's ClaimAim decides between things looked at (claim "washer").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIWasherHands.generated.h"

class ADIPressureWasher;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIWasherHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWasherHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 450.f;
	// How far off the look may pass the plug, the gun, or the body's middle (cm; 0.8.0 had 22 and 30, too fine).
	static constexpr float PlugGrab = 38.f;
	static constexpr float GunGrab = 45.f;
	static constexpr float GunGrabUnplugged = 18.f;
	static constexpr float BodyGrab = 50.f;
	static constexpr double BodyMidM = 0.45;   // (its middle's height in the prop's frame, m)
	static const FName Claim;

	// The washer whose gun, or plug, this player holds (null: none).
	ADIPressureWasher* GunInHand() const;
	ADIPressureWasher* PlugInHand() const;
	// The washer whose plug (bGun false) or gun the look from Eye along Dir picks, and how far (null: none).
	ADIPressureWasher* LookedAt(const FVector& Eye, const FVector& Dir, bool& bGun, float& Dist) const;

	// ---- what the keys do, sent to the host (the tests call these as the keys would) ----
	UFUNCTION(Server, Reliable)
	void ServerTakePlug(ADIPressureWasher* W);
	UFUNCTION(Server, Reliable)
	void ServerPlug(ADIPressureWasher* W, int32 Socket, AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerCoil(ADIPressureWasher* W);
	UFUNCTION(Server, Reliable)
	void ServerTakeGun(ADIPressureWasher* W);
	UFUNCTION(Server, Reliable)
	void ServerHolster();
	// The trigger held for Held seconds more (the gun in hand).
	UFUNCTION(Server, Unreliable)
	void ServerSpray(float Held);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

private:
	APlayerController* LocalPC() const;
	void Local(float Dt);
	void Gunning(ADIPressureWasher* W, bool bWorkJust, bool bWorkDown, bool bLetGoJust, float Dt);
	void HoldingPlug(ADIPressureWasher* W, APlayerController* PC, bool bWorkJust, bool bLetGoJust);
	bool AtWasher(APlayerController* PC, bool bWorkJust);
	AActor* GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
	bool HostNearTo(const FVector& At) const;

	double HeldFor = 0.0;
	double LastSent = 0.0;
	bool bBound = false;
	bool bSaidNoPower = false;
};
