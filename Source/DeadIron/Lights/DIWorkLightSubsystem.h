// The portable work lights in the world (Docs/Lights.md). The host stands each level's lights where
// Data/Lights/placed.json says (Tools/lights/make_spots.py writes it from spots.json, in the shed: the
// Yard's, and the same shed on the estate), switched off, and gives every player on foot their hands at
// the lights (UDIWorkLightHands). Every machine reads the kinds (ADIWorkLight::Kinds).
//
// Hands-off test runs keep the shed as it was without them (the spawn, start and other checks walk a
// player past that floor), except the work light check itself (-DIWorkLightTest, Lights/DIWorkLightTest)
// and the help's pictures (-DIHelpShots), which have them switched on.
//
// The host also spawns the level's ADIWorkPower (the shed's sockets and the generator) and saves where
// the lights are (they go out to the field on trucks) and each generator's tank: save section "worklights".
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWorkLightSubsystem.generated.h"

class ADIWorkLight;

UCLASS()
class UDIWorkLightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWorkLightSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Whether this run stands the lights (not in the other hands-off checks).
	static bool Wanted();
	// The level's package path as placed.json names it ("/Game/Maps/Yard"), PIE's prefix taken off.
	static FString MapOf(const UWorld* World);

	// Host: the lights it stood (still standing).
	TArray<ADIWorkLight*> Lights() const;

private:
	bool bStood = false;
	TArray<TWeakObjectPtr<ADIWorkLight>> Stood;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	void StandLights(UWorld& World);
	// The save: each light (kind, place, yaw, tilt, on, on a truck) and each generator (ADIWorkPower's lines).
	FString SaveText() const;
	void HostLoad(const FString& Text);
	FString PendingLoad;
	bool bPowerLoaded = false;
};
