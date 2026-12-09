// The estate's Water plugin bodies at run time (Docs/Water.md, "Unreal's Water plugin"): the sea, the lochs
// and Saddell Water and Glenlussa Water, placed by Tools/water/ue_build_water_bodies.py (actors tagged
// "DIWaterBody"). One per world, spawned by UDIWaterSubsystem on every machine, never replicated.
//
// - The spate: the trucks wade in the sim's water (FEstateWater), which rises in flood. Each river and loch
//   body follows it: when the sim's surface under the body has moved 2 cm from the drawn one, the body is
//   lifted to it and the water zone redraws its water info. The sea doesn't flood.
// - The ripples: each body's dynamic material is handed to ADIWaterRipples (WaterMids), which sets its
//   Ripples texture and square on it like the burns' ribbons.
// - The water test's water:match (DrawnSurface): the drawn surface over a point, from the body's own spline
//   (its points are the line the sim interpolates, Tools/water/water_bodies.py), against IWater::At.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWaterBodies.generated.h"

class AWaterBody;
class UMaterialInstanceDynamic;

UCLASS(NotPlaceable, Transient)
class ADIWaterBodies : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterBodies();

	static ADIWaterBodies* Find(const UObject* WorldContext);

	/** The bodies' dynamic water materials (for the ripples). Finds the bodies first if it hasn't yet. */
	const TArray<TObjectPtr<UMaterialInstanceDynamic>>& WaterMids();

	/** How many bodies the level has (0: an old level built with --mesh-water, or none yet). */
	int32 BodyCount() const { return Bodies.Num(); }

	/** The drawn water surface (Unreal cm, Z) over At, from the river or loch body there; false if none. */
	bool DrawnSurface(const FVector& At, double& OutZ, FString* OutBody = nullptr) const;

	/** Hides or shows every body (the water test's clear-water pictures). */
	void SetShown(bool bShown);

	/** For Tools/water/ue_build_water_bodies.py: a river body's width, depth (cm) and current (cm/s) at each
	 *  of its spline points, linear between them. 5.8's water spline metadata is an Instanced property that
	 *  Python can't reach, so the builder sets it here. False if the body has no metadata. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Water")
	static bool SetRiverCurves(AWaterBody* River, const TArray<float>& WidthCm, const TArray<float>& DepthCm,
		const TArray<float>& VelocityCmS);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void FindBodies();
	void FollowSpate();

	struct FBody
	{
		TWeakObjectPtr<AWaterBody> Actor;
		bool bSea = false, bLoch = false;
		FVector Probe = FVector::ZeroVector;   // where the sim's surface is read (cm; Z ignored)
		double HalfWidthCm = 0.0;             // a river's widest half, for DrawnSurface
	};
	TArray<FBody> Bodies;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	bool bFound = false;
	double NextSpateLook = 0.0;
};
