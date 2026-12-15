// A player's hands on the overhead hoist's remote (Docs/Hoist.md), on their character, added by the
// host's UDIHoistSubsystem. Keys from Settings > Controller > Key bindings (Game/DIKeys), either slot or
// the pad's button:
//   Up / Down arrows (RT / LT)          held: the hook up / down
//   Left / Right arrows (LB + LT / RT)   held: the trolley along the beam, to your left / right as you
//                                        look (it runs the way along the beam nearest that)
//   Left mouse (A)                       what the hook can do where it is: hook an engine's lifting eye
//                                        (in a truck it lifts out once unbolted), a bumper, or sling a truck
//                                        whole from over her middle; let it down, lower a part into her,
//                                        unhook her (once she's let down)
//   Left mouse (A), looking at the cradle  hang the remote back in its cradle (E too)
// Taking it from the cradle is the kit's (Left mouse with empty hands); putting it down anywhere else is
// every held thing's (Gear/DICarryHands: left mouse or G at the orange square, when the hook has nothing
// to do with the click).
// The prompt goes in the band above the hot bar, with what the hook carries against its 10 t.
// A truck crane's controls (VehicleUpgrades/DITruckCrane) are the same remote: Left / Right turn the
// crane (its hook toward your left / right), Up / Down arrows (LB + D-pad down / LB + left stick click) run
// its boom out / in, Page Up / Page Down (LB + D-pad right / left) luff a boom that luffs up / down, and what
// it carries is against what it lifts at that reach.
// With empty hands, looking at a truck's own legs control box (the Drover's, either side), left mouse (A)
// presses the button looked at: the green UP or the red DOWN.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIHoistHands.generated.h"

class ADIHoistRemote;
class ADIOverheadHoist;
class ADITruckCrane;
class UDIKitComponent;
class APlayerController;
class APawn;

UCLASS(ClassGroup = (DeadIron))
class UDIHoistHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIHoistHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Whether the team has bought the hoist (a shed upgrade).
	bool Bought() const;
	// The remote's buttons, held (-1, 0, +1): resent while held, so a dropped remote stops the hoist.
	// (Turn: a truck crane's slew, VehicleUpgrades/DITruckCrane.)
	UFUNCTION(Server, Unreliable)
	void ServerControl(ADIOverheadHoist* Hoist, int8 Travel, int8 Lift, int8 Turn);
	// Its Use button: what the hoist offers now.
	UFUNCTION(Server, Reliable)
	void ServerUse(ADIOverheadHoist* Hoist);
	// Hang the remote you hold back in its cradle.
	UFUNCTION(Server, Reliable)
	void ServerStow(ADIHoistRemote* Remote);
	// (A truck crane whose boom luffs) Its boom up / down, held (-1, 0, +1): resent as the others are.
	UFUNCTION(Server, Unreliable)
	void ServerLuff(ADITruckCrane* Crane, int8 Dir);
	// (A truck's own legs) Their UP or DOWN button pressed, at the control box.
	UFUNCTION(Server, Reliable)
	void ServerLegs(ADITruckCrane* Crane, bool bDown);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// The owner's machine: the remote in hand (or null), the prompt it shows (the in-game test reads them).
	ADIHoistRemote* RemoteInHand() const;
	FString PromptNow() const { return Prompt; }
	FString LastSaid() const { return Said; }

	// How near the hook a player must be to use it (cm): you can see what you're hooking.
	static constexpr float UseReach = 900.f;
	static constexpr float CradleReach = 220.f;
	// How near a legs control box's button a player must look from (cm).
	static constexpr float ButtonReach = 250.f;

private:
	APawn* Pawn() const;
	APlayerController* LocalPC() const;
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	void Local(float Dt);
	void LocalLegs(APlayerController* PC, APawn* P, UDIKitComponent* Kit);

	FString Prompt, Said;
	double SaidAge = 0.0, SendAge = 0.0, LuffSendAge = 0.0;
	int8 SentTravel = 0, SentLift = 0, SentTurn = 0, SentLuff = 0;
	// The wheel's notches (the hook's default keys, the person, 2 Dec 2026): each runs the hook a moment
	// that way (s, + up); a notch the other way starts afresh. Scrolled steadily, it runs on.
	double WheelLift = 0.0;
	static constexpr double NotchRun = 0.3, NotchMost = 0.45;
};
