// Pushing vehicles by hand in the world (Docs/Push.md). Every machine: every player on foot gets their
// pushing hands (UDIPushHands: the Push key) from the host as they arrive. The host: each frame it finds who
// leans on which vehicle, where their hands meet her and how hard they walk into her, and where she stands
// (the shed's floor, firm ground outside such as the yard, or soft ground); then before each of her small truck-sim steps
// adds their shoves to her (IDITruckPulls) by the rules in Sim/Push, and tells each pusher how it goes.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Push/Push.h"
#include "Subsystems/WorldSubsystem.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DIPushSubsystem.generated.h"

class ADITruck;
class UDIPushHands;

UCLASS()
class UDIPushSubsystem : public UTickableWorldSubsystem, public IDITruckPulls
{
	GENERATED_BODY()

public:
	static UDIPushSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// IDITruckPulls (host): the shoves of those pushing her.
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;

	// Host: someone leant on a vehicle or let go.
	void HostChanged(UDIPushHands* Hands);
	// Host: where a vehicle stands, for the prompt (the shed's floor, firm ground outside, soft ground).
	DeadIronPush::EPlace PlaceOf(const ADITruck* Truck) const;
	// Host: how many lean on her now (touching her), and why she last didn't go (Ok: pushed).
	int32 TeamOn(const ADITruck* Truck) const;
	DeadIronPush::EWhy WhyOf(const ADITruck* Truck) const;

private:
	struct FTeam
	{
		std::vector<DeadIronPush::Pusher> Ps;
		TArray<TWeakObjectPtr<UDIPushHands>> Hands;
		DeadIronPush::EPlace Place = DeadIronPush::EPlace::Yard;
		DeadIronPush::EWhy Why = DeadIronPush::EWhy::Ok;
	};
	TMap<TWeakObjectPtr<ADITruck>, FTeam> Teams;
	TArray<TWeakObjectPtr<UDIPushHands>> All;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	bool bPulls = false;
	void FitOut(AActor* A);
};
