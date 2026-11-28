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
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITraceGround.h"
#include "DITruckSubsystem.generated.h"

class ADITruck;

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
	// (tracked kinds, trailers). Clients load it too, to draw her.
	const DeadIronSim::TruckSim* SimOf(FName Kind);

	void Register(ADITruck* Truck);
	void Unregister(ADITruck* Truck);

	// The Ground thread's dig map (host): what the wheels press and read. May be null (no ruts).
	void SetDig(DeadIronSim::IDig* InDig) { Dig = InDig; }

	FDITraceGround& Ground() { return Trace; }
	// Stands a new truck of a kind at a place (host). Yaw in Unreal's degrees, her nose along +X.
	ADITruck* Spawn(FName Kind, const FVector& At, float Yaw);

	// The fixed tick (Dead Iron CONFIG.tick: 60 Hz, 4 small steps each).
	int32 TickRate() const { return Tuning.TickRate > 0 ? Tuning.TickRate : 60; }
	int32 Substeps() const { return Tuning.Substeps > 0 ? Tuning.Substeps : 4; }
	int64 Ticks() const { return TickCount; }

private:
	void StepAll();

	struct FKind
	{
		DeadIronSim::VehicleSpec Spec;
		TUniquePtr<DeadIronSim::TruckSim> Sim;
	};
	TMap<FName, TUniquePtr<FKind>> Kinds;
	TSet<FName> Missing;
	DeadIronSim::SimWorld Tuning;
	bool bWorldLoaded = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADITruck>> Trucks;

	FDITraceGround Trace;
	DeadIronSim::IDig* Dig = nullptr;
	double Accum = 0;
	int64 TickCount = 0;
	std::vector<DeadIronSim::Obstacle> Others;
};
