// The box trailer in the world (Docs/Trailer.md). The host gives every trailer (a truck whose kind is
// one: Data/Sim/Vehicles/boxtrailer.json) her trailer's side (UDITrailerComponent: her coupling shown,
// her load) and every player on foot their hands at a trailer (UDITrailerHands: the J key), as they
// arrive. The box trailer is ordered at the shed's noticeboard (Shed/DIShedSubsystem); she stands on her
// jockey wheel for a truck to back up to. Her coupling is stepped with the trucks (UDITruckSubsystem,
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
	// bBehindOnly: no standing her beside the truck if behind it is taken (a trailer to couple: beside, it can't).
	ADITruck* StandBehind(ADITruck* Truck, FName Kind = TEXT("boxtrailer"), float Gap = 1.5f, bool bBehindOnly = false);
	// Host: stands a trailer (the car transporter by default) with its coupling at Tug's tow ball and couples it
	// there as soon as both are in the hitches (a tick or two). Null if there is no room behind it, the kind
	// isn't a trailer or Tug has no tow ball. (Commissions: a customer's tug arrives with its trailer.)
	ADITruck* HostStandHitched(ADITruck* Tug, FName Kind = TEXT("cartrailer"));
	// Whether Trailer is coupled to a tug now (host).
	bool IsHitched(const ADITruck* Trailer) const;

private:
	TMap<FName, TOptional<FDILoadFloor>> Floors;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	bool bStood = false;
	void FitOut(AActor* A);
	// Trailers stood to be coupled once the hitches have them (HostStandHitched), with the seconds left to try.
	struct FToCouple
	{
		TWeakObjectPtr<ADITruck> Trailer, Tug;
		float Left = 5.f;
	};
	TArray<FToCouple> ToCouple;
	void TickCouple(float Dt);
};
