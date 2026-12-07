// One spray or blast job on one part, on the sprayer's own machine (Torque Shed's TorqueSprayJob, on
// Sim/Workshop's Coverage): the part's paintable surface sampled, the fan's coats laid in the cubes
// round it as you work it, and the coat drawn going on as an overlay (M_SprayCoat, from
// Tools/ue_build_workshop.py) on the part's own mesh, in its own frame, so it follows a loose part
// that moves. As it goes, how far each of the part's points has got goes to the host (TakeWork), which
// keeps it on the part's work map for everyone (DIWorkMaps); when it's done the score (Quality, Runs)
// goes too, as the job's result. The host's finish and map are then what every machine draws, and the
// overlay comes off.
//
// Works on her parts on the truck (her shell too) and on loose ones. Not a UObject: owned by the
// hands (UDIWorkshopHands), which keep it alive.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Workshop/Coverage.h"
#include "Sim/Workshop/Finish.h"
#include "UObject/StrongObjectPtr.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
class UTexture2D;
class UWorld;

class FDISprayJob
{
public:
	FDISprayJob() = default;
	~FDISprayJob();
	FDISprayJob(const FDISprayJob&) = delete;
	FDISprayJob& operator=(const FDISprayJob&) = delete;

	// Starts on the part drawn by C (Kind's Part), for job J (its Act, and a paint's colour and finish).
	// Ignore: what a world trace for the jet's way in leaves out (the truck, the loose part). False if
	// the part has nothing to spray.
	bool Begin(UWorld* World, UStaticMeshComponent* C, FName Kind, FName Part, const DeadIronWorkshop::Job& J, const TArray<const AActor*>& Ignore);
	// One frame from Eye along Dir (world): the zone and pace always, coats while bFiring.
	void Step(float Dt, const FVector& Eye, const FVector& Dir, bool bFiring);
	// Takes the overlay off (the host's finish is drawn from here on).
	void End();
	// The parts washer's scrubbing (Bench/DIPartsWasher): the overlay is the grime still on it (Grime, 0 .. 1),
	// coming off where the brush has been; the part's own paint under it is drawn clean.
	void SetWash(float Grime);
	bool IsWash() const { return bWash; }

	bool Live() const { return bLive; }
	UStaticMeshComponent* Mesh() const { return Shown.Get(); }
	FName Kind() const { return PartKind; }
	FName Part() const { return PartId; }
	const DeadIronWorkshop::Job& Job() const { return JobAsked; }
	// Where the jet meets it now (world), if it does.
	bool Hit(FVector& OutAt) const;
	// The score so far, and what it would send.
	float Covered() const { return Cov.Last.Covered; }
	float Quality() const { return DeadIronWorkshop::Coverage::Quality(Cov.Last); }
	float Runs() const { return Cov.Last.Runs; }
	bool Ready() const { return Cov.Ready(); }
	bool Complete() const { return Cov.Complete(); }
	DeadIronWorkshop::EZone Zone() const { return Cov.Zone; }
	DeadIronWorkshop::EPace Pace() const { return Cov.Pace; }
	// The job as sent to the host: its score in.
	DeadIronWorkshop::Job Result() const;
	// The part's work map points (FDIWorkMaps::Blank's numbering) it has laid further since last asked,
	// and how far (0 .. 255), at most Max of them: what goes to the host so the work stays.
	bool TakeWork(TArray<uint16>& OutIdx, TArray<uint8>& OutAmt, int32 Max = 1024);

	static UMaterialInterface* CoatMaterial();

private:
	DeadIronWorkshop::Coverage Cov;
	DeadIronWorkshop::Job JobAsked;
	FName PartKind, PartId;
	bool bLive = false;
	bool bBegun = false;
	bool bWash = false;
	float WashGrime = 0.f;
	bool bHit = false;
	FVector HitAt = FVector::ZeroVector;
	double Wet = 1.0;
	double SinceUpload = 0;
	std::vector<uint8_t> Sent;
	int32 MapCount = 0;
	TWeakObjectPtr<UStaticMeshComponent> Shown;
	TWeakObjectPtr<UWorld> InWorld;
	TArray<TWeakObjectPtr<const AActor>> Ignored;
	TStrongObjectPtr<UTexture2D> TexA, TexB;
	TStrongObjectPtr<UMaterialInstanceDynamic> Mid;
	void Upload(bool bAll);
	void ApplyParams();
};
