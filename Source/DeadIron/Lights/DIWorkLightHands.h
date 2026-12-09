// A player's hands at the work lights (Docs/Lights.md): added to every ADICharacter by
// UDIWorkLightSubsystem. The owner's machine finds the light they look at (within reach) and says on the
// prompt line what they can do; the host checks they're near and does it (ADIWorkLight's Host* calls).
//
//   Left mouse (pad A) on the lamp head   switch it on or off, if it has power (E switches it too)
//   Left mouse (pad A) on its stand       take hold and push it about in front of you (hands empty); the
//                                         next click (or G) lets go and it stays (as all equipment: Docs/Gear.md).
//                                         Unplugged (no power to switch) or the under light (all lamp), a click
//                                         anywhere on it takes hold (the person, 2026-12-01: it must pick up)
//   Holding it, looking into a truck      the orange square on her floor or roof (Gear/DILoadSpace): a click
//                                         lifts it on there, and it rides with her
//   Left mouse (pad A) on its plug        take the plug in your hand (from by its foot, or out of a socket)
//   Holding the plug: left mouse on a wall socket or the generator plugs it in; anywhere else (or G, or 1)
//                                         lets it go, back by the light's foot
//   Mouse wheel                           tilt its lamp up or down; pushing: push it further or nearer
//                                         (the under light goes under a truck from her side)
//   1 (empty hands), G                    let go of it too
//   Pack (Q, the pad's B; or J), pushing  lift it onto the truck's bed or deck it's up against: it rides with her
//
// And at the generator (Lights/DIWorkPower; picked up and carried as any shed equipment, Gear/):
//   Left mouse on its engine switch       turn it on or off
//   Left mouse on its start button        turn it over (it may not catch first time)
//   Left mouse held, a can in hand        petrol into its tank, engine oil into its sump
//
// The kit's ClaimAim decides between things looked at: a light nearer than the noticeboard, a part of a
// truck or a thing of the kit has the look (claim "worklight").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gear/DICarryPlace.h"
#include "DIWorkLightHands.generated.h"

class ADITruck;
class ADIWorkLight;
class AHUD;
class APlayerController;
class UCanvas;

namespace DeadIronLights
{
enum class EZone;
}

UCLASS(ClassGroup = (DeadIron))
class UDIWorkLightHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWorkLightHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How far your eyes reach to a light (cm), and how near the host wants you.
	static constexpr float Reach = 280.f;
	static constexpr float HostNear = 450.f;
	// How near the look must pass to a plug to take it (cm): a hand's breadth all round it.
	static constexpr float PlugGrab = 22.f;
	static const FName Claim;

	// The owner's machine: the light looked at this frame (null: none), and the one they push.
	ADIWorkLight* At() const { return Aim.Get(); }
	ADIWorkLight* Pushing() const;

	// What the keys do, sent to the host (the tests call these as the keys would).
	void Switch(ADIWorkLight* L);
	void Push(ADIWorkLight* L);
	void LetGo();
	void Adjust(ADIWorkLight* L, int32 Notches);

	// The plug: taken in hand, put into wall socket S (Gen null) or the generator Gen, or let go (the tests call these too).
	UFUNCTION(Server, Reliable)
	void ServerTakePlug(ADIWorkLight* L);
	UFUNCTION(Server, Reliable)
	void ServerPlug(ADIWorkLight* L, int32 Socket, AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerCoil(ADIWorkLight* L);
	// A mast light (the tall tripod): its lamps turned and tilted by the mouse while left mouse is held on them
	// (counts right and up), wound up or down its mast, folded up or stood up again.
	UFUNCTION(Server, Unreliable)
	void ServerAim(ADIWorkLight* L, float Dx, float Dy);
	UFUNCTION(Server, Reliable)
	void ServerMast(ADIWorkLight* L, int32 Notches);
	UFUNCTION(Server, Reliable)
	void ServerPack(ADIWorkLight* L, bool bFold);
	// What a look from Eye along Dir (meeting L Dist away) is on: its lamps, red switch, clamp knob, column or stand.
	static DeadIronLights::EZone ZoneOf(const ADIWorkLight* L, const FVector& Eye, const FVector& Dir, float Dist);
	// How near the look must pass to a plug kept on a light's mast (cm).
	static constexpr float HungPlugGrab = 11.f;
	// The light whose plug this player holds (null: none).
	ADIWorkLight* PlugInHand() const;

	// What the keys at the generator and at a truck's bed do, sent to the host (the tests call these too).
	// ServerGenerator: start or stop it at once (a trailer fit-out's generator); ServerGenSwitch: its engine
	// switch; ServerGenStart: its start button; ServerPour: a held can of petrol or engine oil poured in.
	UFUNCTION(Server, Reliable)
	void ServerGenerator(AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerGenSwitch(AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerGenStart(AActor* Gen);
	// A filler cap taken off or screwed on (bFuel: the petrol's, else the oil's).
	UFUNCTION(Server, Reliable)
	void ServerGenCap(AActor* Gen, bool bFuel);
	UFUNCTION(Server, Reliable)
	void ServerPour(AActor* Gen, float Seconds);
	UFUNCTION(Server, Reliable)
	void ServerLoad(ADIWorkLight* L);
	// Lifted onto a truck's floor or roof where the square showed (its origin at Loc, turned Yaw).
	UFUNCTION(Server, Reliable)
	void ServerLoadAt(ADIWorkLight* L, ADITruck* Truck, bool bRoof, FVector_NetQuantize10 Loc, float Yaw);
	// The owner's machine: the square on a truck while holding one.
	const FDICarryPlace& Square() const { return Place; }
	// A light's box in its own frame (body, head and lens; not its beam).
	static FBox BoxOf(const ADIWorkLight* L);
	// What the host tells this player (the generator ran dry, a light's on the truck).
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// How often a held left mouse pours from a can, as a message to the host (s).
	static constexpr double PourEvery = 0.25;

private:
	APlayerController* LocalPC() const;
	void Local();
	ADIWorkLight* LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
public:
	// Whether the eye's line (looking at L, Dist away) is on its lamp head: a click there switches it.
	static bool OnHead(const ADIWorkLight* L, const FVector& Eye, const FVector& Dir, float Dist);
private:
	AActor* LookedAtGenerator(const FVector& Eye, const FVector& Dir, float& Dist) const;
	// The light whose plug is looked at (lying by its foot, or in a socket), and how far.
	ADIWorkLight* LookedAtPlug(const FVector& Eye, const FVector& Dir, float& Dist) const;
	void HoldingPlug(ADIWorkLight* L, APlayerController* PC, bool bWorkJust, bool bLetGoJust);
	void AtGenerator(AActor* Gen, float Dist, bool bInteractJust, bool bWorkJust, bool bWorkDown);
	TWeakObjectPtr<AActor> GenPressed;
	double GenPressedAt = 0.0;
	double LastPour = 0.0;
	TWeakObjectPtr<ADIWorkLight> Aim;
	// The light whose lamps are being aimed (left mouse held on them).
	TWeakObjectPtr<ADIWorkLight> Aiming;
	bool bAiming = false;
	void StopAiming();
	bool bBound = false;   // (host: bound to the kit's BusyLetGo)
	FDICarryPlace Place;
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);

	UFUNCTION(Server, Reliable)
	void ServerSwitch(ADIWorkLight* L);
	UFUNCTION(Server, Reliable)
	void ServerPush(ADIWorkLight* L);
	UFUNCTION(Server, Reliable)
	void ServerLetGo();
	UFUNCTION(Server, Reliable)
	void ServerAdjust(ADIWorkLight* L, int32 Notches);
	bool HostNearTo(const ADIWorkLight* L) const;
};
