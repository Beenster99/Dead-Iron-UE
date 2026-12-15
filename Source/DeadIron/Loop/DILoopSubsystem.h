// CLOSING THE GAME LOOP, stage L0 (Docs/Loop.md): every truck's history and what it can do, in the world.
//
//   - Gives every truck its UDITruckLoop as it arrives (host; it replicates, so every machine has it).
//   - Where a truck came from: the shed's order board says bought (or the start's own), the director says a
//     wreck the team moved off its place is theirs for good (HostBecame). Any other truck the team owns
//     that has no origin yet (a level's start truck, a save from before L0) is the start's, or a wreck if its
//     teardown is a wreck's age.
//   - What each truck can do, worked out again whenever its kit changes (Sim/Loop/Capability.h on the tuning
//     the vehicle upgrades build for it).
//   - Parts off and on (Workshop/UDITeardownComponent calls HostPartOff and HostPartOn): the tag a part
//     carries, and the history of the truck it goes on.
//   - Saved: section "loop", each owned truck's history by its actor name (the trucks section stands the
//     trucks again under their own names first).
//
// Checks: SimTest/Loop (the rules); -DILoopTest=host|guest (Tools/loop_test.ps1): the history survives a
// save, the list changes as kit goes on and off, and a friend reads both the same as the host.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Loop/Capability.h"
#include "Sim/Loop/History.h"
#include "Subsystems/WorldSubsystem.h"
#include "DILoopSubsystem.generated.h"

class ADILoosePart;
class ADITruck;

UCLASS()
class UDILoopSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDILoopSubsystem* Get(const UObject* WorldContext);
	// Data/Loop/loop.json, read once.
	static const DeadIronLoop::HistoryTuning& HistoryTune();
	static const DeadIronLoop::CapabilityTuning& CapabilityTune();
	// The places on a truck with nothing in them now, as the rules spell them (every machine).
	static std::vector<std::string> GoneOf(const ADITruck* Truck);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Host: a truck becomes the team's (its origin is set once only). Condition: an order's ("new", "rough"...)
	// or "wreck"; Lie: a wreck's lie.
	static void HostBecame(ADITruck* Truck, DeadIronLoop::EOrigin Origin, const FString& Condition, const FString& Lie = FString());
	// Host: a part has come off Truck at Part as Loose (null: it came apart and wasn't kept): Loose's tag set,
	// the truck's history told.
	static void HostPartOff(ADITruck* Truck, FName Part, ADILoosePart* Loose);
	// Host: Loose has gone on Truck at Part.
	static void HostPartOn(ADITruck* Truck, FName Part, const ADILoosePart* Loose);
	// Every machine: what Truck can do, worked out from what this machine knows of it (a friend's check that
	// it reads the same as the host's). False if it can't be yet (its teardown not there).
	bool Work(const ADITruck* Truck, DeadIronLoop::Capabilities& Out) const;
	// Host: what Truck can do, worked out now and sent to everyone (the tick does it when its kit changes).
	void HostRecheck(ADITruck* Truck);
	// Hours of play now.
	double PlayedHours() const;

	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);
	// Saved histories still to go on their trucks (the checks wait for 0).
	int32 Waiting() const { return PendingHistories.Num(); }

private:
	FDelegateHandle SpawnedHandle;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	// What each truck's list was last worked out from (its upgrades, places gone, engine).
	TMap<TWeakObjectPtr<ADITruck>, FString> Signatures;
	// Saved histories by truck name, until the trucks section has stood them again.
	TMap<FString, FString> PendingHistories;
	float PendingWaited = 0.f;
	float Every = 0.f;
	void FitOut(AActor* A);
	FString SignatureOf(const ADITruck* Truck) const;
};
