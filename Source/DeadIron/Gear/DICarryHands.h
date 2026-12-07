// A player's hands for carrying and putting down (Docs/Gear.md): added to every ADICharacter by the
// host's UDIGearSubsystem. The one rule for every held thing (the person, 2026-11-29):
//
//   Left mouse (pad A)        pick up the thing you look at (empty hands); a wheeled one: take hold of it
//                             to push it in front of you. One click takes a thing, the next puts it down
//                             (the person, 2026-11-30: never holding the button)
//   Left mouse or G           carrying: put it down where the orange square on the floor shows; pushing:
//                             let go of it, it stays where it is
//   Mouse wheel (D-pad r / l) carrying: the square further off or nearer; pushing: it further or nearer
//   1                         let go of it
//
// Looking at a truck's load floor or roof (Gear/DILoadSpace) the square goes there, carrying or pushing, and
// the click puts the thing there: it rides with her (the person, 2026-12-01).
//
// Here: the shed's equipment (Gear/DIGearSubsystem) and the things of the kit (a jerry can, the hoist's
// remote: Kit/DIKitComponent) when nothing else used the click (Kit::TakeWorkPress: the remote stowed in its
// cradle, the booster put on her terminals). A loose part's square is the workshop's own, the same
// FDICarryPlace (Workshop/DIWorkshopHands). It ticks last, after every other area's hands have had the
// look and the click.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gear/DICarryPlace.h"
#include "DICarryHands.generated.h"

class ADITruck;
class AHUD;
class APawn;
class APlayerController;
class UCanvas;

UCLASS(ClassGroup = (DeadIron))
class UDICarryHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDICarryHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static const FName Claim;
	// How far your eyes reach to a piece of equipment (cm).
	static constexpr float Reach = 260.f;
	double TookAt = -1.0;   // (real time of the click that last took a piece: that click never also lets it go)

	// The owner's machine: the equipment looked at this frame, the square shown.
	AActor* At() const { return Aim.Get(); }
	const FDICarryPlace& Square() const { return Place; }

	// What the keys do, sent to the host (the hands-off check calls these as the keys would).
	UFUNCTION(Server, Reliable)
	void ServerTake(AActor* Gear);
	UFUNCTION(Server, Reliable)
	void ServerPutGear(FVector_NetQuantize10 Loc, float Yaw);
	UFUNCTION(Server, Reliable)
	void ServerLetGo();
	UFUNCTION(Server, Reliable)
	void ServerPushReach(int32 Notches);
	UFUNCTION(Server, Reliable)
	void ServerLayKit(FVector_NetQuantize10 Loc, float Yaw);
	// A thing of the kit put on a truck's floor or roof (Gear/DILoadSpace): fitted to her, it rides with her.
	UFUNCTION(Server, Reliable)
	void ServerLayKitOn(FVector_NetQuantize10 Loc, float Yaw, ADITruck* Truck, bool bRoof);
	UFUNCTION(Server, Reliable)
	void ServerDropKit();
	// An axle stand's pin wound up (+) or down (-) notches (Sim/Gear StandRaiseStep).
	UFUNCTION(Server, Reliable)
	void ServerRaise(AActor* Stand, int32 Notches);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

private:
	APawn* Pawn() const;
	APlayerController* LocalPC() const;
	void Local();
	AActor* LookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
	void PutDown(bool bByDrop);
	void DrawHud(AHUD* Hud, UCanvas* Canvas);
	// Carrying an axle stand: the square under the truck's jacking point it is taken to (the one looked at,
	// else the one nearest the square), and what the prompt says of it. Empty: no point near.
	FString SnapStand(APawn* P, APlayerController* PC, AActor* Stand);

	TWeakObjectPtr<AActor> Aim;
	FDICarryPlace Place;
	// What the square is for this frame.
	enum class EHolding : uint8
	{
		None,
		Kit,
		Gear,
		Push
	} Holding = EHolding::None;
	// A push's press: let go when the button comes up (after the host has it).
	bool bPushPressed = false;
	FDelegateHandle HudHandle;
};
