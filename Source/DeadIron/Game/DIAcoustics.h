// Where the listener is, as heard: Unreal's reverb set for the room the local player is in (the person, 7 Dec 2026:
// "use the unreal engine capability to help make them fit into their environments. Some reverb in the shed etc").
//
// Each frame it looks at the local player's view: seated in a truck with the cab view, her small steel cab; inside
// the shed's box (Lights/ADIWorkPower::InShed), the shed's tall steel barn on concrete; otherwise outdoors, a faint
// open-air tail. The room's reverb is made here (UReverbEffect, Docs/Sound.md "Rooms") and switched in with
// UGameplayStatics::ActivateReverbEffect, faded over half a second. Every placed sound sends to it by its reach
// (Game/DISoundReach: nearer is drier), so the sounds themselves are recorded dry.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIAcoustics.generated.h"

class UReverbEffect;

UENUM()
enum class EDIRoom : uint8 { None, Outdoors, Shed, Cab };

UCLASS()
class UDIAcoustics : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	// The room heard now (for the tests).
	EDIRoom Room() const { return Now; }
	static UDIAcoustics* Get(const UObject* WorldContext);

private:
	EDIRoom Now = EDIRoom::None;
	// (A room is only switched to once the view has been in it a moment: no flicker in a doorway.)
	EDIRoom Want = EDIRoom::None;
	float WantFor = 0.f;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UReverbEffect>> Made;

	EDIRoom Where() const;
	UReverbEffect* EffectFor(EDIRoom R);
};
