// Every truck in the world, stepped together by the host (Dead Iron's Simulation.step): one fixed
// 60 Hz tick of 4 small steps, whatever the frame rate, the trucks in the order they arrived, each
// meeting the others as posts. Clients step nothing: each truck draws the host's states as they
// arrive (ADITruck).
//
// It also keeps each kind's tuning, loaded once from Data/Sim/Vehicles/<kind>.json, and the ground
// the sim reads (FDITraceGround). The Ground thread's dig map is handed over with SetDig (the host's
// only; clients get the map's replica, never press it).
//
// Console (host): DI.SpawnTruck [kind] stands a truck 8 m in front of you.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITraceGround.h"
#include "DITruckSubsystem.generated.h"

class ADITruck;

// Another area's part of the host's tick (Recovery: the winches, ropes and planks), called by StepAll
// in Dead Iron's order: BeginTick once a tick before any truck moves, BeforeStep before each of a
// truck's small steps (it may hand her step planks to stand on and her winch), EndTick after them all.
class IDITruckStepHooks
{
public:
	virtual ~IDITruckStepHooks() = default;
	virtual void BeginTick(double TickDt, DeadIronSim::IDig* Dig) = 0;
	virtual void BeforeStep(ADITruck* Truck, DeadIronSim::IBoards*& Boards, DeadIronSim::IWinch*& Winch) = 0;
	virtual void EndTick(double TickDt) = 0;
};

// Another area's pulls on a truck from outside (the shed's overhead hoist: Source/DeadIron/Hoist), added
// to her OutsideForce list before each of her small steps, after Recovery's hook has set its own.
class IDITruckPulls
{
public:
	virtual ~IDITruckPulls() = default;
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) = 0;
};

// (V5) Another area's part after every truck has stepped and Recovery's EndTick (the Carrier's deck:
// Source/DeadIron/Haul): AfterTick once a tick, before the trucks keep their states; Apart says two
// trucks are no posts to each other (a carried truck and her lorry).
class IDITruckAfterTick
{
public:
	virtual ~IDITruckAfterTick() = default;
	virtual void AfterTick(double TickDt) = 0;
	virtual bool Apart(const ADITruck* A, const ADITruck* B) const = 0;
};

UCLASS()
class UDITruckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDITruckSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// A kind's sim (its tuning loaded on first asking), or nullptr if it is not there or not ported
	// (tracked kinds, and trailers with no coupling ported: Dead Iron's Sixty has no tuning here yet).
	// Clients load it too, to draw her.
	const DeadIronSim::TruckSim* SimOf(FName Kind);
	// A kind's hook and coupling (Sim/Vehicle/Hitch.h), loaded with her sim; null if she isn't loaded.
	const DeadIronSim::HitchSpec* HitchOf(FName Kind);

	// Host: a trailer's coupling by hand (Dead Iron's `hitch` intent): lets her go, or couples her to the
	// nearest tow hook in reach. Whether anything happened.
	bool ToggleHitch(ADITruck* Trailer);
	// (V5) Host: a truck put on the nearest tug's underlift or winch bar in reach of her front, or let down
	// off it (Sim/Vehicle/Hitch.h TowToggle). "" when done, else why not.
	FString ToggleTow(ADITruck* Truck);
	// Every machine: the nearest truck with an underlift or winch bar on her within Cm of Truck's middle.
	ADITruck* TowKitNear(const ADITruck* Truck, float Cm);
	// The truck towing a trailer (host: as the hitches have it), or null.
	ADITruck* TugOf(const ADITruck* Trailer) const;

	void Register(ADITruck* Truck);
	// Every truck in the world, both sides (in the order they arrived; check IsValid).
	const TArray<TObjectPtr<ADITruck>>& AllTrucks() const { return Trucks; }
	void Unregister(ADITruck* Truck);
	// Every truck, in the order they are stepped (both sides; clients have them as they arrive).
	const TArray<TObjectPtr<ADITruck>>& All() const { return Trucks; }

	// Host: one other area's part of the tick (null: none). It must outlive its use (clear it before it goes).
	void SetStepHooks(IDITruckStepHooks* InHooks) { Hooks = InHooks; }
	// Host: more pulls on the trucks (any number; each must be removed before it goes).
	void AddPulls(IDITruckPulls* P) { PullSources.AddUnique(P); }
	void RemovePulls(IDITruckPulls* P) { PullSources.Remove(P); }
	// Host: after-tick parts (any number; each must be removed before it goes).
	void AddAfterTick(IDITruckAfterTick* A) { AfterSources.AddUnique(A); }
	void RemoveAfterTick(IDITruckAfterTick* A) { AfterSources.Remove(A); }

	// The Ground thread's dig map (host): what the wheels press and read. May be null (no ruts).
	void SetDig(DeadIronSim::IDig* InDig) { Dig = InDig; }
	DeadIronSim::IDig* GetDig() const { return Dig; }

	// The ground her wheels read: a level's own (SetTerrain) if it has one, else traces onto the level.
	// SimY is the height (sim's m) of the truck about to read it (the traces start and end round it).
	const DeadIronSim::ITerrain& GroundAround(double SimY)
	{
		Trace.SetAround(SimY);
		return Terrain ? *Terrain : static_cast<const DeadIronSim::ITerrain&>(Trace);
	}
	// A level that knows its ground exactly (the estate's FEstateGround) hands it over on the host at
	// BeginPlay; null goes back to traces. It must outlive its use (clear it before it goes).
	void SetTerrain(const DeadIronSim::ITerrain* InTerrain) { Terrain = InTerrain; }
	FDITraceGround& Traces() { return Trace; }
	// Stands a new truck of a kind at a place (host). Yaw in Unreal's degrees, her nose along +X.
	ADITruck* Spawn(FName Kind, const FVector& At, float Yaw);
	// Whether a truck of a kind standing there (as Spawn takes it) would be clear of everything solid
	// but the ground under her wheels: a box her length and width, from a hand's breadth over the
	// ground to her roof.
	bool ClearFor(FName Kind, const FVector& At, float Yaw);

	// The fixed tick (Dead Iron CONFIG.tick: 60 Hz, 4 small steps each).
	int32 TickRate() const { return Tuning.TickRate > 0 ? Tuning.TickRate : 60; }
	int32 Substeps() const { return Tuning.Substeps > 0 ? Tuning.Substeps : 4; }
	int64 Ticks() const { return TickCount; }

private:
	void StepAll();

	// The hitches' view of every truck, in the stepping order (rebuilt each tick).
	void HitchMembers();

	struct FKind
	{
		DeadIronSim::VehicleSpec Spec;
		DeadIronSim::HitchSpec Hitch;
		TUniquePtr<DeadIronSim::TruckSim> Sim;
	};
	TMap<FName, TUniquePtr<FKind>> Kinds;
	TSet<FName> Missing;
	DeadIronSim::SimWorld Tuning;
	bool bWorldLoaded = false;
	// Dead Iron UE's water model for every kind (Data/Sim/Vehicles/_water.json, Sim/Vehicle/Wading.h).
	DeadIronSim::WaterTuning WaterTune;
	bool bWaterLoaded = false;
	bool bSaidWater = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADITruck>> Trucks;

	FDITraceGround Trace;
	const DeadIronSim::ITerrain* Terrain = nullptr;
	DeadIronSim::IDig* Dig = nullptr;
	IDITruckStepHooks* Hooks = nullptr;
	TArray<IDITruckPulls*> PullSources;
	TArray<IDITruckAfterTick*> AfterSources;
	double Accum = 0;
	int64 TickCount = 0;
	std::vector<DeadIronSim::Obstacle> Others;
	std::vector<DeadIronSim::HitchMember> Members;
	TArray<ADITruck*> MemberTrucks;
};
