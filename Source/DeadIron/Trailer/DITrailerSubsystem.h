// The box trailer in the world (Docs/Trailer.md). The host gives every trailer (a truck whose kind is
// one: Data/Sim/Vehicles/boxtrailer.json) her trailer's side (UDITrailerComponent: her coupling shown,
// her load) and every player on foot their hands at a trailer (UDITrailerHands: the J key), as they
// arrive, and stands one box trailer behind the first truck that comes, on her jockey wheel, for a car
// to back up to (not with -DINoTrailer, nor in a hands-off test). Her coupling is stepped with the trucks (UDITruckSubsystem,
// Sim/Vehicle/Hitch.h).
//
// Every machine keeps each trailer kind's load floor (`loadFloor` in her JSON), where her load goes.
//
// Console (host):
//   DI.SpawnTrailer [kind]   stands a trailer (boxtrailer) behind the truck you drive or look at, or
//                            8 m in front of you.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DITrailerSubsystem.generated.h"

class ADITruck;

// A trailer's load floor, design frame (m): x across (her floor is -X..X), from Z0 (front) to Z1, at
// height Y, her roof inside at Top.
struct FDILoadFloor
{
	double X = 0.69, Z0 = -1.49, Z1 = 1.49, Y = 0.645, Top = 1.94;
};

UCLASS()
class UDITrailerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDITrailerSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// A trailer kind's load floor (null if her JSON has none).
	const FDILoadFloor* FloorOf(FName Kind);

	// Host: stands a trailer of a kind behind a truck, her coupling Gap m behind its tow hook, square to
	// it, on her jockey wheel. Null if there is no room or the kind isn't a trailer.
	ADITruck* StandBehind(ADITruck* Truck, FName Kind = TEXT("boxtrailer"), float Gap = 1.5f);

private:
	TMap<FName, TOptional<FDILoadFloor>> Floors;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	bool bStood = false;
	void FitOut(AActor* A);
};
