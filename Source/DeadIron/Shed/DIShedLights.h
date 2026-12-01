// The shed's lamps and their switch (Docs/Shed.md "The light switch"; the person, 2026-11-28: "the shed
// needs a light switch for when its dark"). The switch is a shed prop tagged DILightSwitch on the west wall
// by the open front; the lamps are the spot lights Tools/shed/ue_shed.py hangs under the shed's hanging
// lamps, tagged DIShedLamp. A player at the switch presses Interact (E, or the pad's A) and the host flips
// it (UDINoticeboardHands::ServerSwitch); this actor, one per level with a switch, spawned by the host's
// UDIShedSubsystem, replicates whether they're on, and every machine shows or hides its lamps to match.
// They start on. The lamps' fittings (shed_lamp props, tagged DIShedLampFitting) glow through their lens
// while the lights are on and go dark with them (0.8.0's fittings had a clear glass lens and looked dead).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIShedLights.generated.h"

UCLASS(NotPlaceable)
class ADIShedLights : public AActor
{
	GENERATED_BODY()

public:
	ADIShedLights();

	static const FName SwitchTag;
	static const FName LampTag;
	static const FName FittingTag;
	// The fitting's lens slot (Tools/shed/make_shed_models.py LAMP_LENS) and its glow on and off.
	static const FName LensSlot;
	static constexpr float LensGlowOn = 30.0f;
	static constexpr float LensGlowOff = 0.0f;

	// The level's (null until the host has spawned it and it has replicated).
	static ADIShedLights* Find(const UObject* WorldContext);

	bool IsOn() const { return bOn; }
	// Host: on or off.
	void HostSet(bool bNewOn);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(ReplicatedUsing = OnRep_On)
	bool bOn = true;

	UFUNCTION()
	void OnRep_On();
	// Shows or hides every lamp's light and lights or darkens every fitting's lens (and says how many in the log).
	void Apply();
};
