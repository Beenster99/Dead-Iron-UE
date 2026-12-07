// Where on each part the work was done, kept and shared (Sim/Workshop/WorkMap): what the sandblaster,
// the primer and the spray gun left behind stays on the part, for everyone, after the tool is put down.
//
// The sprayer's machine sends how far its job got at each of the part's points (FDISprayJob::TakeWork,
// UDIWorkshopHands::ServerWork); the host lays it on the part's map here and puts the map in its
// replicated chunks (FDIWorkChunk), which go with the part when it comes off her and back on. Every
// machine lays the chunks it gets into the same maps and draws them: a small texture of cubes round the
// part that M_DIVehiclePaint reads (DIWorkshopLook::Apply's Work). Held by UDITeardownComponent (her
// parts and shell) and ADILoosePart (itself).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Workshop/WorkMap.h"
#include "UObject/StrongObjectPtr.h"
#include "Workshop/DIWorkshopTypes.h"

class UTexture2D;

// What DIWorkshopLook::Apply needs to draw a part's work map.
struct FDIWorkDraw
{
	UTexture2D* Tex = nullptr;
	FVector Origin = FVector::ZeroVector;
	FIntVector Dims = FIntVector(1, 1, 1);
	int32 Grid = 1;
	FIntPoint Size = FIntPoint(1, 1);
	float Voxel = 3.f;
	FLinearColor PaintColor = FLinearColor(0.6f, 0.1f, 0.1f);
	float PaintRough = 0.2f, PaintMetal = 0.f;
	// Whether paint has been laid (PaintColor and its finish mean something), and how much metal flake is in it.
	bool bPaint = false;
	float PaintFlake = 0.f;
	// Whether the map is full of blast, primer, paint on top (the job finished it: the fine mask,
	// DIWorkPaint, takes that layer all over the part).
	bool bFull[3] = {false, false, false};
};

class FDIWorkMaps
{
public:
	// A part's map as sampled from its .glb (no work on it): the same points on every machine. Null if
	// it has nothing paintable.
	static const DeadIronWorkshop::WorkMap* Blank(FName Kind, FName Part);

	// Every machine: the replicated chunks laid into the maps again (after they arrive).
	void FromRep(FName Kind, const TArray<FDIWorkChunk>& Chunks, const TArray<FDIWorkPaint>& Paints);
	// Host: a pass of Act reaching the part's points Idx by Amt (0 .. 255), laid on its map, and the
	// replicated arrays brought up to date. False if nothing changed.
	bool HostLay(FName Kind, FName Part, const DeadIronWorkshop::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt,
		TArray<FDIWorkChunk>& Chunks, TArray<FDIWorkPaint>& Paints);
	// How much of Part shows Act on top now, 0 .. 1 (0: nothing done on it).
	double Share(FName Part, DeadIronWorkshop::EAct Act) const;
	const DeadIronWorkshop::WorkMap* Find(FName Part) const;
	// Host: Part's work taken out of one owner's arrays and into another's (off her, back on), as ToPart.
	static void Move(FName Part, TArray<FDIWorkChunk>& FromC, TArray<FDIWorkPaint>& FromP, TArray<FDIWorkChunk>& ToC, TArray<FDIWorkPaint>& ToP, FName ToPart);
	// Host: Part's map dropped (its work moved to another owner).
	void Remove(FName Part);
	// The parts whose drawing changed, at most ten times a second (Dt: since last asked).
	bool TakeChanged(float Dt, TArray<FName>& Out);
	// Part's drawing, rebuilt if it changed: null if nothing's been done on it.
	const FDIWorkDraw* Draw(FName Part);
	// Host: whether job J's result has gone onto Part's finish since work was last laid on it (so it is
	// given once, whether the map filling up or the sprayer's "that'll do" comes first).
	bool HostIsDone(FName Part, const DeadIronWorkshop::Job& J) const;
	void HostSetDone(FName Part, const DeadIronWorkshop::Job& J);
	void HostClearDone(FName Part);
	// The share of a part's map that finishes it as a whole (blasting 0.8, the rest 0.9:
	// DeadIronWorkshop::AutoDoneShare).
	static double FinishShare(DeadIronWorkshop::EAct A) { return DeadIronWorkshop::AutoDoneShare(A); }

private:
	struct FEntry
	{
		DeadIronWorkshop::WorkMap Map;
		bool bDirty = true;
		bool bAny = false;
		TStrongObjectPtr<UTexture2D> Tex;
		FDIWorkDraw D;
	};
	TMap<FName, TSharedPtr<FEntry>> Maps;
	TMap<FName, FString> DoneKeys;
	static FString KeyOf(const DeadIronWorkshop::Job& J);
	TSet<FName> Changed;
	float Wait = 0.f;
	FEntry* Ensure(FName Kind, FName Part);
};
