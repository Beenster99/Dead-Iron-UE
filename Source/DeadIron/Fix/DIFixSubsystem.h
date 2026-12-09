// Find, fix and start in the world (Stage 3; Docs/Fix.md). Every machine keeps each kind's fixing numbers
// (Sim/Fix FixSpec) and where her worked places are (Data/Fix/works.json). The host gives every truck
// her fixing (UDIFixComponent: deals how she was found, runs the rules) and every player on foot
// their fixing hands (UDIFixHands), as they arrive, and lays out the bench's things by the first truck
// (a booster pack, a charged pair of batteries, two jerry cans of diesel, a can of water and one of oil).
//
// How a truck is found: `-DIFault=<condition>` on the host's command line (batteries, fuel, stop,
// healthy, or any of Dead Iron's: Sim/Fix/Faults.h), else one of the yard's three at random.
// Console (host):
//   DI.Fault <condition>   deals the nearest truck that condition afresh (as if she had just been found)
//   DI.Faults              logs what is wrong with every truck (for testing: the game never says)
//   DI.Bench               lays out another set of the bench's things in front of you
#pragma once

#include "CoreMinimal.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "Fix/DIFixTypes.h"
#include "Sim/Fix/FixSpec.h"
#include "Sim/Fix/HandLevers.h"
#include "Sim/Vehicle/VecMath.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIFixSubsystem.generated.h"

class ADITruck;
class UDIFixComponent;

// One kind's worked places, in her design frame (m).
struct FDIWorks
{
	DeadIronSim::V3 Points[int32(EDIServicePoint::Count)];
	DeadIronSim::V3 Exhaust{1.16, 3.03, -1.44};
	// The way her exhaust's mouth looks (a unit direction, design frame): straight up for a stack; a tailpipe's
	// back and out to her side. Its gas leaves that way before its own heat lifts it (Sim/Exhaust Plume).
	DeadIronSim::V3 ExhaustOut{0, 1, 0};
	DeadIronSim::V3 LockerMin{0.56, 0.7, 0.3}, LockerMax{1.16, 1.1, 0.9};
	// The dash's four small dials (oil, water, volts, fuel) and the rev counter, and their radii.
	DeadIronSim::V3 Dials[5];
	double DialRadius = 0.05, RevRadius = 0.085, DashTilt = -0.35;
	// The winch's own control box outside her, and the way it looks out (None: she has none).
	DeadIronSim::V3 WinchBox;
	DeadIronFix::EBoxFace WinchFace = DeadIronFix::EBoxFace::None;
	// Where her oil runs out of her sump with its plug out (Data/Fix/drains.json; Points[RadTap] is her
	// radiator's drain tap), and whether she has each.
	DeadIronSim::V3 SumpOut{0.0, 0.6, -1.7};
	bool bSump = false, bRadTap = false;
	// Her open filler necks, the radiator's [0] and the oil filler's [1] (Data/Fix/filler_necks.json,
	// Tools/fix/measure_filler_necks.py): the way each stands (design frame) and its floor over the filler's
	// point along that way (cm), clear of her own model inside its bore.
	DeadIronSim::V3 NeckUp[2] = {{0.0, 1.0, 0.0}, {0.0, 1.0, 0.0}};
	double NeckFloor[2] = {0.8, 0.8};
};

struct FDIKindFix
{
	DeadIronFix::FixSpec Spec;
	// The spec Spec.Truck points at, owned here so it lives as long as this cache (never a truck's own, which
	// goes when she does). (Docs/DieselConversion.md) For a kind with another engine in her bay: her tuning
	// with that engine (so the fixing knows a converted Scout is a diesel).
	DeadIronSim::VehicleSpec EngineSpec;
	FDIWorks Works;
	bool bLoaded = false;
};

UCLASS()
class UDIFixSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIFixSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// A truck's kind's fixing (null until her kind's sim has loaded).
	const FDIKindFix* For(const ADITruck* Truck);

	void Register(UDIFixComponent* C);
	void Unregister(UDIFixComponent* C);
	const TArray<TWeakObjectPtr<UDIFixComponent>>& All() const { return Fixes; }

	// Host: the condition the next truck is found in ("" for one of the yard's three at random).
	FString NextCondition;
	// Host: fits a just-stood truck out now, found in that condition and not NextCondition ("random": one
	// of the yard's three): the noticeboard's second-hand vehicles (Shed/DIShedSubsystem, Docs/Shop.md).
	void HostFitOutAs(AActor* A, const FString& Condition);
	// Host: lays out the bench's things at a place, facing Yaw.
	void LayBench(const FVector& At, float Yaw);
	// Host: a random number (a stream seeded once a game, so a run can be replayed with -DISeed=).
	double Random();

private:
	TMap<FName, TUniquePtr<FDIKindFix>> Kinds;
	TArray<TWeakObjectPtr<UDIFixComponent>> Fixes;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	bool bBenchLaid = false;
	// The shed's supplies spot (an actor tagged DIShedSupplies, Data/Shed/layout.json): the bench's things
	// are laid there once the floor under it is loaded, instead of by the first truck.
	TWeakObjectPtr<AActor> SuppliesSpot;
	double SuppliesWait = 0.0;
	FRandomStream Stream;
	void FitOut(AActor* A);
};
