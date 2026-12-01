// A player's hands at a special machine's places (fault-finding stage D5, Docs/Diagnosis.md "Special
// machines (D5)"): her tracks, tensioners, sprockets and road wheels, her winch and power take-off, her
// crane and legs, a trailer's coupling and plug, and the kit fitted to her as upgrades. Added to every
// ADICharacter by UDIFixSubsystem::FitOut, beside the fix hands, and claims the look the same way
// (UDIKitComponent::ClaimAim) when one of these places is nearer than what the others look at.
//
//   Empty hands, looked at       what is seen there, in the panel to the right of the middle (Fix/
//                                DIMachineLook's readings: the sag in a track, a sprocket's teeth, a hot
//                                hub, a turning shaft, a frayed cable, an oily ram, green pins)
//   Left mouse (hold), spanner   at a track's tensioner: slacken it, or take it up if it's slack
//   (the torque wrench)
//   Left mouse (hold), oil can   at a side's road wheels: penetrating oil into the hubs
//   Left mouse, a spare carried  at the place it goes: fitted (the spare is used up; one not needed is kept)
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIMachineHands.generated.h"

class AHUD;
class APawn;
class APlayerController;
class UCanvas;
class UDIKitComponent;
class UDIMachineLook;

UCLASS(ClassGroup = (DeadIron))
class UDIMachineHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIMachineHands();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 220.f;
	static constexpr float HostNear = 450.f;
	static constexpr float HoldFor = 0.8f; // s the button is held for a tensioner's or the oil can's work

	// The owner's machine: the place looked at now (None: nothing).
	FName Aimed() const { return AimPlace; }
	UDIMachineLook* AimedTruck() const { return AimLook.Get(); }

	// Host (and the hands-off check, ADIMachineTest): what the hands' clicks ask for.
	FString HostFit(UDIMachineLook* L, FName Place);
	FString HostTension(UDIMachineLook* L, FName Place);
	FString HostOil(UDIMachineLook* L, FName Place);

private:
	APawn* Pawn() const;
	APlayerController* LocalPC() const;
	UDIKitComponent* Kit() const;

	TWeakObjectPtr<UDIMachineLook> AimLook;
	FName AimPlace;
	float AimDist = 1e9f;
	float Held = 0.f;
	bool bHeldDone = false;
	TArray<FString> Inset;
	FString InsetTitle;
	FDelegateHandle HudHandle;

	void Local(float Dt);
	void LookAlong();
	bool Wants(FName Place) const;
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);
	bool HostNearTo(UDIMachineLook* L, FName Place) const;

	UFUNCTION(Server, Reliable)
	void ServerFit(UDIMachineLook* L, FName Place);
	UFUNCTION(Server, Reliable)
	void ServerTension(UDIMachineLook* L, FName Place);
	UFUNCTION(Server, Reliable)
	void ServerOil(UDIMachineLook* L, FName Place);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	// (Board D2) A place looked at with empty hands: what is seen there is written on her card.
	UFUNCTION(Server, Reliable)
	void ServerLooked(UDIMachineLook* L, FName Place);
	TWeakObjectPtr<UDIMachineLook> LookedLook;
	FName LookedPlace;
	float LookedFor = 0.f;
};
