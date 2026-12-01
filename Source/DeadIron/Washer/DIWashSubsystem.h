// Washing the mud off a truck with the wash bay's pressure washer (Docs/Washer.md). The host spawns a washer
// (Washer/ADIPressureWasher) for each machine in the level (the "wash_bay" upgrade's prop, shown once it's
// owned) and gives every player on foot their hands at it (Washer/UDIWasherHands). Every machine reads
// Data/Washer/washer.json (Tune).
//
// The host keeps a wash map for each truck being washed (Sim/Wash/Wash.h): her sides in cells, each with how
// much of its mud is left. Each word from the hands with the trigger held washes the cells round where the jet
// meets her, and her wetness bands (Wet/, sent to everyone, which her drawn dirt follows) are set from the map.
// At AutoDone (80%) clean the rest comes off by itself: she is hosed down (UDIWetSubsystem::HostHoseDown) and
// every machine clears her mud coat.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Wash/Wash.h"
#include "DIWashSubsystem.generated.h"

class ADIPressureWasher;
class ADITruck;

UCLASS()
class UDIWashSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWashSubsystem* Get(const UObject* WorldContext);
	// Data/Washer/washer.json, read once (its defaults, with a warning, if it doesn't read).
	static const DeadIronWash::WashTuning& Tune();

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Host: the washers standing with the machines.
	TArray<ADIPressureWasher*> Washers() const;

	// Host: the trigger held on W for Held seconds more: the jet runs, and washes the truck it meets.
	// Returns the truck washed (null: it meets none).
	ADITruck* HostSprayed(ADIPressureWasher* W, float Held);
	// Host: a truck's wash map (null: none begun), for the tests.
	const DeadIronWash::WashMap* MapOf(const ADITruck* Truck) const;
	// Her length (design frame z, m) and half width, from her parts as drawn.
	static void Extent(const ADITruck* Truck, double& Z0, double& Z1, double& HalfX);

private:
	struct FTruckWash
	{
		DeadIronWash::WashMap Map;
		std::array<double, DeadIronSim::WetBands> Seen{};   // her bands' dirt when last sprayed
		bool bSaidClean = false;
	};
	TArray<TWeakObjectPtr<AActor>> Arrived;
	TArray<TWeakObjectPtr<ADIPressureWasher>> Made;
	TMap<TWeakObjectPtr<ADITruck>, FTruckWash> Maps;
	FDelegateHandle SpawnedHandle;
	double LookedAt = -100.0;
	// Host: a washer for every machine that hasn't one (looked for every few seconds: the shed's props come in late).
	void FindMachines(UWorld& W);
};
