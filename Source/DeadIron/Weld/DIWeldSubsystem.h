// Welding plates over rust holes in the game (Docs/Weld.md). The host spawns a welder (Weld/ADIWelder) for each
// welding cart in the level (the "welder" upgrade's prop, shown once it's owned), and gives every player on foot
// their hands at it (Weld/UDIWeldHands). Every machine reads Data/Weld/weld.json (Tune) and keeps each part's
// open spots worked out (Sim/Weld/Plate.h OpenSpots: the rust field over its sheet metal), for the plate in hand
// to be cut to the hole looked at and the host to check it.
//
// Plates are kept with the part's finish (FDIPartFinish::Plates), so they go wherever the part goes and are
// saved and sent as its finish is.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Weld/Plate.h"
#include "DIWeldSubsystem.generated.h"

class ADIWelder;
class UStaticMesh;

UCLASS()
class UDIWeldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWeldSubsystem* Get(const UObject* WorldContext);
	// Data/Weld/weld.json, read once (its defaults, with a warning, if it doesn't read).
	static const DeadIronWeld::WeldTuning& Tune();
	// The open spots of a part with this finish (its own frame, glTF axes, m): worked out once for each part and
	// how open its holes are, then kept.
	// (Mesh: the part as drawn, so a rebuilt truck's holes are found on its rebuilt shape, where the paint draws them.)
	static const std::vector<DeadIronWeld::Spot>& SpotsOf(FName Kind, FName Part, const DeadIronWorkshop::PartFinish& F, const UStaticMesh* Mesh = nullptr);
	// How near spots are joined into one hole (m): a little over twice the step they're found at (as Plate.cpp's Fit).
	static double LinkM() { return Tune().SampleCm / 100.0 * 2.2; }

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Host: the welders standing with the carts.
	TArray<ADIWelder*> Welders() const;

private:
	TArray<TWeakObjectPtr<AActor>> Arrived;
	TArray<TWeakObjectPtr<ADIWelder>> Made;
	FDelegateHandle SpawnedHandle;
	double LookedAt = -100.0;
	// Host: a welder for every cart that hasn't one (looked for every few seconds: the shed's props come in late).
	void FindCarts(UWorld& W);
};
