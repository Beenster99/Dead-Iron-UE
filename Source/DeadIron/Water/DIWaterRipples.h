// THE WATER FEELS THE TRUCK, drawn (Docs/Water.md, W2): the ripple field (Sim/Water/RippleField) round
// the action on this machine, stepped off the game thread and handed to the water's material as a
// 256 x 256 texture each frame. One per machine that draws (not a dedicated server), spawned by
// UDIWaterSubsystem; never replicated: every machine ripples its own water from what it already has
// of each truck's wheels (replicated) and each player's legs, so ripples cost the network nothing.
//
// Where the field goes: on the wading truck or player nearest the camera; else on the ford nearest
// the camera when one is near; it moves in whole metres as they go, keeping its ripples in place.
//
// Its material parameters (M_EstateWater, Tools/water/water_material.py): Ripples (the texture),
// RippleX0, RippleY0, RippleSize (cm), RippleOn. The water's meshes (materials MI_Burn and MI_Sea) get a
// dynamic instance each the first time the field is used.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tasks/Task.h"
#include <vector>
#include "Sim/Water/RippleField.h"
#include "DIWaterRipples.generated.h"

class UTexture2D;
class UMaterialInstanceDynamic;

UCLASS(NotPlaceable, Transient)
class ADIWaterRipples : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterRipples();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	static ADIWaterRipples* Find(const UObject* WorldContext);

	/** Something dropped into the water at an Unreal point (a splash, a clod, a jumping player): a ring.
	 *  Radius and Height in metres (Height + a heap, - a hollow). Game thread; applied before the next step. */
	void AddDrop(const FVector& At, float RadiusM, float HeightM);

	/** For the tests and the log: where the field is (its middle, Unreal cm), whether it is on, its energy. */
	FVector FieldCentre() const;
	bool IsOn() const { return bOn; }
	double LastEnergy() const { return Energy; }
	const UTexture2D* RippleTexture() const { return Texture; }
	/** The ripple's height (m) at an Unreal point, from the last finished step. */
	float HeightAt(const FVector& At) const;
	/** For the tests: the estate's water meshes shown or hidden (to see the bed under them). */
	void SetWaterShown(bool bShown);
	int32 WaterMeshCount() const { return WaterComps.Num(); }
	/** For the water test's picture check: the ripples left out of every water material (the field still runs),
	 *  so the same view can be seen with and without them. */
	void SetRipplesDrawn(bool bShow);

private:
	void FindWaterMeshes();
	bool ChooseFocus(FVector& Out) const;
	void GatherMovers(double Dt);
	void Upload();

	struct FMove
	{
		double X, Z, Vx, Vz, R, D;
	};
	struct FDropIn
	{
		double X, Z, R, H;
	};
	TUniquePtr<DeadIronSim::FRippleField> Field;
	TArray<FMove> Moves;
	TArray<FDropIn> Drops;
	std::vector<float> Packed;   // filled by the task, read by Upload (and HeightAt) once it is done
	double PackedX0 = 0, PackedZ0 = 0;   // the field's corner when it was packed (sim m)
	UE::Tasks::FTask Running;
	bool bRunning = false, bHavePacked = false, bOn = false, bMeshesDone = false, bDrawn = true;
	double Energy = 0.0;
	double RainCarry = 0.0;
	double NextMeshLook = 0.0;
	FRandomStream Rand{1234};

	// Where each wheel and each player's feet were last frame (their speed through the water).
	TMap<TWeakObjectPtr<AActor>, TArray<FVector>> LastFeet;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> WaterComps;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Texture;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
};
