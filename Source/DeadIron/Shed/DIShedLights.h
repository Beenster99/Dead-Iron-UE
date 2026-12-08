// The shed's lamps and their switch (Docs/Shed.md "The light switch"; the person, 2026-11-28: "the shed
// needs a light switch for when its dark"). The switch is a shed prop tagged DILightSwitch on the west wall
// by the open front; the lamps are the spot lights Tools/shed/ue_shed.py hangs under the shed's hanging
// lamps, tagged DIShedLamp. A player at the switch presses Interact (E, or the pad's A) and the host flips
// it (UDINoticeboardHands::ServerSwitch); this actor, one per level with a switch, spawned by the host's
// UDIShedSubsystem, replicates whether they're on, and every machine shows or hides its lamps to match.
// They start on. The lamps' fittings (the hanging dome pendants, shed_pendant props tagged DIShedLampFitting)
// light their bulb while the lights are on and go dark with them.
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
	// The fitting's bulb slot (Tools/shed/make_shed_models.py LAMP_LENS) and its glow on and off.
	static const FName LensSlot;
	// (Q2) Lit, a fitting's bulb or tubes are drawn at their real brightness in nits (Data/Lights/photometry.json
	// lensNits of the fitting its model is: shed_pendant the dome pendant, shed_tube the fluorescent batten).
	static float LensNitsFor(const FString& Model);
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
