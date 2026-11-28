// Her parts' condition in the world (Docs/Condition.md). On the host: as each truck comes, her parts'
// own rust and rust-through and an old wreck's dents (DealStart, called by her teardown as it starts her
// finishes); and every one of her 60 Hz ticks, her damage skin against the ground, trees and rocks
// (Sim/Condition StepDamage), each new or deeper knock put onto the parts it reaches (DentOn, AddDent)
// in her teardown's finishes, which replicate. On every machine: the dented twins kept wearing what
// their parts wear (DIConditionLook::SyncTwins).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Condition/Damage.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIConditionSubsystem.generated.h"

class ADITruck;

namespace DeadIronWorkshop
{
struct PartFinish;
}

UCLASS()
class UDIConditionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIConditionSubsystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	// Host: a truck's parts as she comes, each its age give or take, and an old wreck's dents (Age 0..1).
	static void DealStart(FName Kind, float Age, int32 Seed, TMap<FName, DeadIronWorkshop::PartFinish>& Finishes);
	// Host: a knock (her design frame) put onto her parts. Whether any part took it.
	static bool PutKnock(ADITruck* T, const DeadIronCondition::Knock& K);

	// The knocks she has taken (host; the tests).
	int32 KnocksOn(const ADITruck* T) const;

private:
	struct FWatched
	{
		TWeakObjectPtr<ADITruck> Truck;
		FDelegateHandle Handle;
		DeadIronCondition::SkinMemory Memory;
		std::vector<DeadIronCondition::Knock> Knocks;
		DeadIronSim::V3 Vel, AngVel;
		bool bSeen = false;
	};
	TArray<TSharedPtr<FWatched>> Watched;
	void OnTicked(ADITruck* T);
};
