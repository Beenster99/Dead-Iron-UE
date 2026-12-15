// Carrying parts on load floors (Docs/Cargo.md). Every machine gives every truck whose kind has a
// `loadFloor` (Data/Sim/Vehicles/<kind>.json) her UDICargoComponent, and every player on foot their
// UDICargoHands (J with a part in your hands at a truck's bed, a deck or the trailer's open doors), as
// they arrive; and keeps each kind's floor and the packing's numbers (Data/Cargo/cargo.json).
#pragma once

#include "CoreMinimal.h"
#include "Cargo/DICargoComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICargoSubsystem.generated.h"

// A kind's roof that takes a load (her JSON's `roofLoad`, design frame metres): Gear/DILoadSpace measures her
// roof's own model where it has one and uses these where not; Word is what the prompt calls it ("her roof").
struct FDIRoofLoad
{
	double X = 0, Z0 = 0, Z1 = 0, Y = 0;
	FString Word;
};

// (15 Dec 2026, the Drover's side lockers) A locker bay that takes things while its door (a hinged part) is open:
// its floor in her sim's frame (x her right, z back, m), Data/Sim/Vehicles/<kind>.json `lockers`.
struct FDILocker
{
	FName Door;
	double X0 = 0, X1 = 0, Z0 = 0, Z1 = 0, Y = 0;
	FString Word;
};

UCLASS()
class UDICargoSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDICargoSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// A kind's load floor (null: she has none) and what she calls it.
	const FDICargoFloor* FloorOf(FName Kind);
	FString WordOf(FName Kind);
	// A kind's roof that takes a load (null: she has none to carry things on).
	const FDIRoofLoad* RoofOf(FName Kind);
	// A kind's locker bays (none: she has no lockers that open).
	const TArray<FDILocker>& LockersOf(FName Kind);
	const DeadIronCargo::Tuning& Tuning() const { return Tu; }

private:
	struct FKindFloor
	{
		bool bHas = false;
		FDICargoFloor Floor;
		FString Word;
		bool bRoof = false;
		FDIRoofLoad Roof;
		TArray<FDILocker> Lockers;
	};
	TMap<FName, FKindFloor> Floors;
	DeadIronCargo::Tuning Tu;
	bool bTuned = false;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	const FKindFloor& Kind(FName K);
	void FitOut(AActor* A);
};
