// Vehicle upgrades in the game (Docs/VehicleUpgrades.md, plan stage V0). The rules are plain C++ in
// Sim/VehicleUpgrades; an upgrade is an add-on place in each vehicle.json that takes it, so buying it
// (the parts book's Vehicle upgrades chapter, the contract core's purse), carrying it, bolting it on
// and taking it off are the shop's and the workshop's own work. What this adds:
//
//  - Every machine: each truck's own tuning. It watches which upgrades are on each truck (her
//    teardown's replicated Gone list) and how worn each is (its part's holes and bend), and when that
//    changes builds her a TruckSim of her own from her kind's tuning with their edits, and gives it to
//    her (ADITruck::UseSim). So the host steps her with it and guests draw her with it.
//  - Host: a truck ordered in any condition but new may arrive with an old upgrade already on her
//    (fewer than one in four: HostArrival, from the shed's order path).
//  - Every machine: why a carried upgrade won't go on a truck that has no place for it (WhyNotOn: "too
//    heavy for her roof (120 kg; it takes 80 kg)"), for the hands' prompt.
//  - Host: the save's "vehicleupgrades" section: which upgrades are on each truck, by her name, put
//    back on her if she is there when the game is loaded.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "Sim/VehicleUpgrades/VehicleUpgrades.h"
#include "DIVehicleUpgradeSubsystem.generated.h"

class ADITruck;


UCLASS()
class UDIVehicleUpgradeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIVehicleUpgradeSubsystem* Get(const UObject* WorldContext);
	// Data/VehicleUpgrades/upgrades.json, read once.
	static const DeadIronVehicleUpgrades::Book& Upgrades();
	// A kind's fitting points (Data/Vehicles/<kind>/points.json), read once; null if she has none.
	static const DeadIronVehicleUpgrades::Points* PointsOf(FName Kind);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Every machine: the upgrades on a truck now, with how much of its effect each still gives (1 sound).
	DeadIronVehicleUpgrades::Fitted FittedOn(const ADITruck* Truck) const;
	// (V4) Every machine: the upgrade parts on a truck that work now ("upg_spotLamps"): on her, not worn
	// out, and with what they need on her too (air horns and the tyre pressure kit the compressor).
	TSet<FName> WorkingParts(const ADITruck* Truck) const;
	// Every machine: "" if the upgrade whose place is Part has a place on a truck of Kind, else why it
	// won't go on her ("Won't go on her: too big for her rear axle"). "" for anything not an upgrade.
	static FString WhyNotOn(FName Kind, FName Part);
	// Host: an ordered truck at Age (0 new .. 1 a wreck) may arrive with an old upgrade on her. The
	// upgrade's id, or "" for none.
	FString HostArrival(ADITruck* Truck, float Age);
	// How many trucks drive on tuning of their own now (the tests).
	int32 OwnSims() const { return Own.Num(); }

	FString SaveText() const;
	void HostLoad(const FString& Text);

private:
	struct FOwnSim
	{
		DeadIronSim::VehicleSpec Spec;
		TUniquePtr<DeadIronSim::TruckSim> Sim;
		std::string Signature;
	};
	TMap<TWeakObjectPtr<ADITruck>, TUniquePtr<FOwnSim>> Own;
	// (V4) What each truck's cab was last made with (ADITruck::SetUpgradeCab), by signature.
	TMap<TWeakObjectPtr<ADITruck>, std::string> CabSigs;
	void Recab(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F);
	// Each kind's tuning as read (the edits are made on a copy), and what didn't read.
	TMap<FName, DeadIronSim::Json> Base;
	TSet<FName> NoBase;
	// Loaded but not yet put on (her teardown not started): truck name -> places.
	TMap<FString, TArray<FName>> PendingLoad;

	void Retune(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, const std::string& Signature);
	const DeadIronSim::Json* BaseOf(FName Kind);
	void ReleaseAll();
};
