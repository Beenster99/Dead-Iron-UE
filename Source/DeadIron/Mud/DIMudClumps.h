// MUD THAT GATHERS AS LUMPS, DRAWN (Docs/Mud.md, "Mud that gathers"). The person (15 Dec 2026): "loading up the
// tyre treads with mud and also a build up of mud on the inside of the wheel arches. These are not marks painted on
// they are physical objects of mud which gather." Lumps of mud, the flung mud's own glob meshes (SM_MudGlob0..2,
// Tools/ue_build_mud.py), instanced:
//
//  - in her arches: where her wheels' mud strikes the inside of each arch (NS_DIMudFling tells where and which way
//    the face there looks), FMudClumps (Sim/Mud/MudClumps.h, plain C++ tested in SimTest/Mud) keeps the lumps,
//    growing and joining; drawn on her root, three instanced meshes a truck (one a shape);
//  - in her treads: each wheel's grooves packed as full as FMudFling's Packed load says (MudTreadPack), lumps
//    sitting down between the lugs all round, riding on the wheel's own mesh (turning and steering with it).
//
// Every machine that draws keeps its own (nothing replicated): they all fling the same mud from the same wheels.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Mud/MudClumps.h"
#include "UObject/StrongObjectPtr.h"

class ADITruck;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
class UStaticMesh;
struct FDIDrawnWheel;

class FDIMudClumps
{
public:
	/** Its meshes (SM_MudGlob0..2); without them nothing is drawn. */
	void Start();
	bool Ready() const { return Meshes[0].IsValid(); }

	/** A bit of a wheel's mud (wheel WheelNo, 1 on) struck the inside of its arch: At, Normal (world), its size (cm). */
	void StrikeArch(ADITruck* Truck, int32 WheelNo, const FVector& At, const FVector& Normal, double SizeCm);
	/** Wheel I's tread, its grooves Packed full (0..1, and 1..2 wet mud caked over its lugs): its layer drawn to match. */
	void Tread(ADITruck* Truck, int32 I, const FDIDrawnWheel& Wheel, double Packed);
	/** Her arches' lumps from LoM to HiM up her keep Keep (a ford, her wet bands). */
	void WashTruck(const ADITruck* Truck, double LoM, double HiM, double Keep);
	/** The pressure washer's jet struck At (world): the lumps within RadiusCm keep Keep. */
	void WashNear(const FVector& At, double RadiusCm, double Keep);
	/** Time passing: her arches' lumps drawn as they are now (at most four times a second). */
	void Tick(double Dt);
	/** Every lump gone (a new game). */
	void Clear();

	int32 ArchLumps() const { return int32(Model.Clumps().size()); }
	int32 TreadLumps() const;
	/** Her tread lumps as drawn now: how many, and how many lie off her tyres' treads (more than 8 cm off the tread's
	 *  circle round each wheel's hub, or past its sides). (Checks the drawing itself: 0.18.0's sheared ring.) */
	void TreadFit(const ADITruck* Truck, int32& Lumps, int32& Off) const;
	FString Describe() const;
	// Where her arch lumps sit by each wheel (its hub's frame, cm): for the drive check's log.
	FString ArchWhere(const ADITruck* Truck) const;

private:
	struct FTruckLumps
	{
		TWeakObjectPtr<ADITruck> Truck;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Arch[3];
		TMap<int32, TWeakObjectPtr<UProceduralMeshComponent>> Bands; // each wheel's arch's packed mud (by wheel, 1 on)
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Treads; // a wheel each
		TArray<double> TreadPacked;                                    // as last drawn (-1 never)
		TArray<int32> TreadShown;                                      // lumps shown
		TArray<FVector2D> TreadSize;                                   // its tyre as modelled: radius, width (cm)
		bool bDirty = false;
	};
	FTruckLumps& LumpsOf(ADITruck* Truck);
	void DrawArches(FTruckLumps& L);

	TStrongObjectPtr<UStaticMesh> Meshes[3]; // (held here: not collected while no lump holds it)
	TStrongObjectPtr<UStaticMesh> Pats[3];   // the mud caked on arches and flaps (SM_MudPat0-2)
	TStrongObjectPtr<UStaticMesh> Band;      // the mud packed round a tread (SM_MudBand)
	TStrongObjectPtr<UMaterialInterface> LumpLook; // M_MudLump: packed earth (else the globs' own flung peat)
	DeadIronSim::FMudClumps Model;
	TMap<uint64, FTruckLumps> Trucks;
	double DrawClock = 0.0;
	int32 Strikes = 0;
	TArray<FString> LastBandFill; // (for the log: each arch band as last drawn)
	int32 CabSkipped = 0, RoofStrikes = 0, OffParts = 0, OffSweep = 0; // (for the log: strikes kept out of her cab, struck above her hubs, pats on no part, pats down the arch's sides)
};
