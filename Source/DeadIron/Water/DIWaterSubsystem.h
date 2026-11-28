// The world's water on every machine (Docs/Water.md): the estate's FEstateWater (the water contract,
// Sim/Water/Water.h), its floods set from the weather the same way everywhere. Everything that wades,
// floats, splashes or ripples asks Water(); it is null on levels with no water (the yard, the proving ground).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Water/EstateWater.h"
#include "DIWaterSubsystem.generated.h"

UCLASS()
class UDIWaterSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWaterSubsystem* Get(const UObject* WorldContext);
	/** The water to ask, or null where the level has none (yet). Game thread. */
	static const DeadIronSim::IWater* WaterOf(const UObject* WorldContext);

	virtual void Deinitialize() override;
	/** Puts the ripples (ADIWaterRipples) in a world that is drawn (not a dedicated server's). */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The water, or null. */
	const DeadIronSim::IWater* Water() const { return EstateWater.IsValid() && EstateWater->IsLoaded() ? EstateWater.Get() : nullptr; }
	/** The estate's own (its burns, fords, floods), or null. */
	DeadIronSim::FEstateWater* Estate() { return EstateWater.IsValid() && EstateWater->IsLoaded() ? EstateWater.Get() : nullptr; }
	const DeadIronSim::FEstateWater* Estate() const { return EstateWater.IsValid() && EstateWater->IsLoaded() ? EstateWater.Get() : nullptr; }

	/** By default every burn floods with the weather's one Flood. A per-burn spate model (floods thread)
	 *  turns that off and calls Estate()->SetStreamFlood itself, on every machine. */
	void SetFloodFromWeather(bool bOn) { bFloodFromWeather = bOn; }

	/** Unreal cm to the sim's metres and back (UE = (x, z, y) * 100). */
	static double SimX(const FVector& P) { return P.X / 100.0; }
	static double SimZ(const FVector& P) { return P.Y / 100.0; }

private:
	void TryLoad();
	struct FSurveyTerrain;
	TSharedPtr<DeadIronSim::ITerrain> Terrain;
	TSharedPtr<DeadIronSim::FEstateWater> EstateWater;
	bool bTried = false;
	bool bFloodFromWeather = true;
	double LastFlood = -1.0;
};
