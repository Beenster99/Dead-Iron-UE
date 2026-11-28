// Carrying parts on load floors (Docs/Cargo.md). Every machine gives every truck whose kind has a
// `loadFloor` (Data/Sim/Vehicles/<kind>.json) her UDICargoComponent, and every player on foot their
// UDICargoHands (J with a part in your hands at a truck's bed, a deck or the trailer's open doors), as
// they arrive; and keeps each kind's floor and the packing's numbers (Data/Cargo/cargo.json).
#pragma once

#include "CoreMinimal.h"
#include "Cargo/DICargoComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "DICargoSubsystem.generated.h"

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
	const DeadIronCargo::Tuning& Tuning() const { return Tu; }

private:
	struct FKindFloor
	{
		bool bHas = false;
		FDICargoFloor Floor;
		FString Word;
	};
	TMap<FName, FKindFloor> Floors;
	DeadIronCargo::Tuning Tu;
	bool bTuned = false;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	const FKindFloor& Kind(FName K);
	void FitOut(AActor* A);
};
