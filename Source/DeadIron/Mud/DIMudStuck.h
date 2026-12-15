// MUD STUCK ON WALLS, POSTS AND BUILDINGS (Docs/Mud.md, "Where it sticks"). The person (14 Dec 2026): "mud
// hits and sticks to surfaces: this may be someone else's vehicle, the wall of a building, the post (we do
// not expect mud to land on avatars)". The trucks' own coats take what strikes them (NS_DIMudFling, their
// tiles of RT_MudCoat); everything else that is neither a truck nor the ground gets a deferred decal here, a
// streak of mud shaped by the bit's own velocity along the face (Sim/Mud/MudStuck.h MudStreak), that dries
// pale and the rain washes off. The model (merging, drying, washing, the most kept) is FMudStuck's, plain
// C++ tested in SimTest/Mud; this side finds what was struck (a short trace along the bit's way: the GPU's
// strike only knows where), places the decals and keeps them drawn as the model changes.
//
// Every machine that draws keeps its own (nothing replicated): every machine flings the same mud from the
// same replicated wheels, so players see about the same.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Mud/MudStuck.h"
#include "GameFramework/Actor.h"
#include "UObject/StrongObjectPtr.h"

class AActor;
class UDecalComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UWorld;

class FDIMudStuck
{
public:
	/** Decals go on Owner (ADIFlungMud); their material /Game/Mud/M_MudStuck (Tools/ue_build_mud.py). */
	void Start(AActor* InOwner);
	bool Ready() const { return Material.IsValid(); }

	/**
	 * A bit of mud that struck something that is neither a truck nor one of its wheels, handed back by the GPU:
	 * where, its velocity then (cm/s), its kind (0 clod, 1 glob, 2 spray) and size (cm). Traced along its way
	 * to find what it struck; stuck there unless that is the ground, a truck or a person.
	 */
	void Strike(UWorld* World, const FVector& At, const FVector& Vel, int32 Kind, double SizeCm);
	/**
	 * A bit of mud that struck a truck's outside (her box's face the GPU met: Normal, world), handed back by the GPU:
	 * where, its velocity and hers then (cm/s), its kind and size (cm). Stuck as a streak on the part there.
	 */
	void StrikeTruck(class ADITruck* Truck, const FVector& At, const FVector& Normal, const FVector& Vel, const FVector& TruckVel, int32 Kind, double SizeCm);
	/**
	 * A bit of a wheel's mud that struck her near that wheel (the physics says how much lands round each wheel): a
	 * streak on her side beside the wheel, fanning up and back from its hub out past its tyre, as long as the tread
	 * was fast (the person's choice, 15 Dec 2026: "physics sets amount, rule sets shape"). LoX, HiX: her coat box
	 * across her (m, her design frame), its outside faces.
	 */
	void StrikeFan(class ADITruck* Truck, const struct FDIDrawnWheel& Wheel, int32 WheelNo, double LoX, double HiX, int32 Kind, double SizeCm);
	/** Time passing: drying, the rain washing what's open to the sky; the decals kept in step. */
	void Tick(UWorld* World, double Dt);
	/** A truck washed by height (her wet bands: a ford, the rain): her streaks from LoM to HiM up her keep Keep. */
	void WashTruck(const AActor* Truck, double LoM, double HiM, double Keep) { if (Truck) Model.WashTruck(uint64(Truck->GetUniqueID()), LoM, HiM, Keep); }
	/** The pressure washer's jet: her streaks within RadiusCm of where it struck keep Keep. */
	void WashNear(const FVector& At, double RadiusCm, double Keep);
	/** Every decal gone (a new game). */
	void Clear();

	int32 Count() const { return Decals.Num(); }
	int32 Stuck() const { return Model.Added(); }
	int32 Merged() const { return Model.Merged(); }
	int32 Skipped() const { return SkippedGround + SkippedOther; }
	FString Describe() const;
	const DeadIronSim::FMudStuck& Splats() const { return Model; }

private:
	void Place(UDecalComponent* D, const DeadIronSim::FMudSplat& S) const;
	void Look(UDecalComponent* D, const DeadIronSim::FMudSplat& S) const;

	TWeakObjectPtr<AActor> Owner;
	TStrongObjectPtr<UMaterialInterface> Material; // (held here, so it isn't collected before the first decal holds it)
	DeadIronSim::FMudStuck Model;
	TMap<int32, TWeakObjectPtr<UDecalComponent>> Decals;
	TMap<uint64, TWeakObjectPtr<UPrimitiveComponent>> Surfaces;
	int32 SkippedGround = 0, SkippedOther = 0, Missed = 0, OnTrucks = 0, Fans = 0;
	TMap<int32, FIntPoint> FansByWheel; // her wheel (1 on) -> fans laid (X), and with no panel there (Y)
	TMap<int32, int32> FanWheelY;       // her wheel (1 on) -> its hub along her (cm, her design frame), for the log
	double TraceBudget = 0.0; // traces allowed (at most 900 a second)
	double OpenBudget = 0.0;
	double SweepClock = 0.0;
};
