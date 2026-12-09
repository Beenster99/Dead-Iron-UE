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
//  - Host (V5): a crane on a truck while a crane upgrade is on her (ADITruckCrane), gone when it comes off.
//  - (V5) Host: the dozer blade and recovery spade on a truck that has them, worked from her cab: their
//    pulls on her before each of her small steps (an IDITruckPulls source), the blade's levelling on the
//    dig map. Every machine: each drawn let down while its switch is down.
//  - (V5) Host: a field press (ADIFieldPress) riding in each trailer whose workshop fit-out works.
//  - (V5) Every machine: how high a load may stack on her floor (a tilt or a body over her bed) and the
//    room her fittings take on it (the parts store's racks, the fit-out's bench), for the cargo.
//  - Host: the save's "vehicleupgrades" section: which upgrades are on each truck, by her name, put
//    back on her if she is there when the game is loaded (and the engine in her when it isn't her own).
//  - (Docs/DieselConversion.md) Every machine: the engine in her bay decides her tuning as her upgrades do:
//    another engine she takes (the Scout's diesel, `engineDiesel`) builds her own TruckSim from her kind's
//    tuning with that engine's (Sim/Vehicle/EngineSwap), before her upgrades' edits. Host: whether she has
//    run on it, and the contracts' custom goal "dieselConverted" (Data/Director: the Scout conversion).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Haul/Deck.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Recovery/RecoveryTuning.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "Sim/VehicleUpgrades/GroundKit.h"
#include "Sim/VehicleUpgrades/BuildSheet.h"
#include "Sim/VehicleUpgrades/VehicleUpgrades.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DIVehicleUpgradeSubsystem.generated.h"

class ADITruck;
class ADITruckCrane;


UCLASS()
class UDIVehicleUpgradeSubsystem : public UTickableWorldSubsystem, public IDITruckPulls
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
	// (Game loop L0, Docs/Loop.md) Her tuning as Retune builds it: her kind's, the engine in her bay (Engine; None
	// her own), then her working upgrades' edits (F). False if her kind has no tuning.
	bool TuningFor(const ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, FName Engine, DeadIronSim::Json& Out);
	// (V6) Every machine: her build sheet (Sim/VehicleUpgrades/BuildSheet), what is on her and what each
	// changed, weighed against her allowance: the pause menu's Your trucks page.
	DeadIronVehicleUpgrades::Sheet SheetOf(const ADITruck* Truck) const;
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
	// Every machine: her own winch and tow numbers (recovery gear: a heavier winch, an electric one, a
	// longer line, the kit her mounts carry), made with her own tuning; null if she has no upgrades on
	// (her kind's, UDIRecoverySubsystem::SpecOf). Kept alive a while after she is retuned again, so
	// whoever still holds it this frame never reads a freed one.
	const DeadIronSim::RecoverySpec* RecoveryOf(const ADITruck* Truck) const;
	// (V5) Every machine: her own deck numbers (the hauling kits: longer powered ramps, a tilt bed, deck
	// extensions, lashing points), made with her own tuning; null if she has no upgrades on (her kind's,
	// UDIHaulSubsystem). Kept alive as RecoveryOf's is.
	const DeadIronSim::HaulSpec* HaulOf(const ADITruck* Truck) const;
	// (V5) Every machine: her own coupling numbers (the towing kits: underlift, winch bar, tow pack, heavy
	// drawbar, trailer air brakes), made with her own tuning; null if she has no upgrades on (her kind's,
	// UDITruckSubsystem::HitchOf).
	const DeadIronSim::HitchSpec* HitchOf(const ADITruck* Truck) const;
	// Host: a knock At her (design frame), pushed Into her, Depth deep: the share of it a guard on her
	// takes (0 none: Sim/VehicleUpgrades/RecoveryGear), the guard bent by it. Guard: that guard's place.
	double HostGuard(ADITruck* Truck, const DeadIronSim::V3& At, const DeadIronSim::V3& Into, double Depth, FName& Guard);

	// (V5) Every machine: the crane on a truck (VehicleUpgrades/DITruckCrane), or null.
	ADITruckCrane* CraneOn(const ADITruck* Truck) const;
	// (V5) Host: the blade's and spade's pulls on a truck that has them, before each of her small steps.
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;
	virtual void PrepareStep() override;
	// (V5) Every machine: how high (m) a stack may stand on her load floor with what is over it (0: the
	// cargo's own rule), and the rooms on it (design frame: x0, x1, z0, z1) her fittings take.
	double FloorHigh(const ADITruck* Truck) const;
	std::vector<std::array<double, 4>> FloorTakes(const ADITruck* Truck) const;
	// (V5) Host: the field press riding in her (null: none), and what her blade and spade have done (the
	// tests; null if she has neither).
	AActor* FieldPressOn(const ADITruck* Truck) const;
	AActor* GeneratorOn(const ADITruck* Truck) const;
	// (V5) Every machine: the upgrades on trucks that do something when Interact is pressed at them (the tea
	// stove: "morning"), working now, and where each is (its part's middle). Host: Interact at one by By.
	struct FUsable
	{
		TWeakObjectPtr<ADITruck> Truck;
		FName Part;
		FString Use;
		FVector Mid = FVector::ZeroVector;
	};
	TArray<FUsable> Usables() const;
	bool HostUse(ADITruck* Truck, FName Part, APawn* By, FString& Say);
	const DeadIronVehicleUpgrades::GroundKitState* GroundKitStateOf(const ADITruck* Truck) const;

	FString SaveText() const;
	void HostLoad(const FString& Text);

	// (Docs/DieselConversion.md) Every machine: the engine in her when it isn't her own (NAME_None: hers),
	// and its fuel ("petrol", "diesel"; "" if she has no engine place).
	static FName EngineIn(const ADITruck* Truck);
	FString FuelOf(const ADITruck* Truck);
	// Host: converted to diesel and proved: a diesel in her bay in place of her own petrol engine, every part
	// for it on her and done up and none of her petrol ones left, and she has run on it since it went in.
	bool HostConverted(const ADITruck* Truck);
	// The custom goal's key (Goal.Kind "custom", Goal.Arg this; Goal.Who the truck's contract tag).
	static const TCHAR* ConvertedKey() { return TEXT("dieselConverted"); }

private:
	struct FOwnSim
	{
		DeadIronSim::VehicleSpec Spec;
		TUniquePtr<DeadIronSim::TruckSim> Sim;
		std::string Signature;
		DeadIronSim::RecoverySpec Recovery;
		bool bRecovery = false;
		DeadIronSim::HaulSpec Haul;
		DeadIronSim::HitchSpec Hitch;
		bool bHitch = false;
		// (V5) Her blade and spade, and how high her load may stack (0: the cargo's own).
		DeadIronVehicleUpgrades::GroundKit Ground;
		double FloorHigh = 0;
	};
	// (V5) What each truck's blade and spade remember (host), the field presses riding in trailers (host),
	// and each lowered part's place as her model has it (every machine) with how far it is let down now.
	TMap<TWeakObjectPtr<ADITruck>, DeadIronVehicleUpgrades::GroundKitState> KitStates;
	TMap<TWeakObjectPtr<ADITruck>, TWeakObjectPtr<AActor>> FieldPresses;
	TMap<TWeakObjectPtr<ADITruck>, TWeakObjectPtr<AActor>> FitGenerators;
	struct FLowered
	{
		FVector Rest = FVector::ZeroVector;
		float Down = 0.f;
	};
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FLowered> Lowered;
	bool bPulling = false;
	void DrawGroundKit(ADITruck* Truck, const TSet<FName>& Working, float DeltaTime);
	void HostFieldPress(ADITruck* Truck, const TSet<FName>& Working);
	void HostFitGenerator(ADITruck* Truck, const TSet<FName>& Working);
	TMap<TWeakObjectPtr<ADITruck>, TUniquePtr<FOwnSim>> Own;
	// (V4) What each truck's cab was last made with (ADITruck::SetUpgradeCab), by signature.
	TMap<TWeakObjectPtr<ADITruck>, std::string> CabSigs;
	// (V5, host) Each truck's crane, made while a crane upgrade is on her.
	TMap<TWeakObjectPtr<ADITruck>, TWeakObjectPtr<ADITruckCrane>> Cranes;
	// (Her own crane, one she comes with: the Drover's. Kept apart from an upgrade's: she can have both.)
	TMap<TWeakObjectPtr<ADITruck>, TWeakObjectPtr<ADITruckCrane>> OwnCranes;
	void HostOwnCrane(ADITruck* Truck);
	void HostCrane(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F);
	void Recab(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F);
	// Ones replaced, freed a little later (the recovery world swaps to the new one on its next tick).
	TArray<TPair<double, TUniquePtr<FOwnSim>>> Retired;
	void Retire(ADITruck* Truck);
	// Each kind's tuning as read (the edits are made on a copy), and what didn't read.
	TMap<FName, DeadIronSim::Json> Base;
	TSet<FName> NoBase;
	// Loaded but not yet put on (her teardown not started): truck name -> places.
	TMap<FString, TArray<FName>> PendingLoad;

	void Retune(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, const std::string& Signature, FName Engine);
	// (Host) The engine each truck has run on since it went in.
	TMap<TWeakObjectPtr<ADITruck>, FName> RanOn;
	const DeadIronSim::Json* BaseOf(FName Kind);
	void ReleaseAll();
};
