// Trucks carried on a lorry's deck in the world (Docs/Haul.md): the Carrier's ramps, her winch taking a
// dead truck up them, and the hauling kits that change it (Docs/VehicleUpgrades.md "Hauling and towing").
// The rules are plain C++ (Sim/Haul/Deck.h, SimTest/Haul/deck_test); this is the game's side of them.
//
// The host gives every truck whose kind has a deck (`deck` in Data/Sim/Vehicles/<kind>.json) her ramps
// (UDITruckRamps: drawn on every machine), and every player on foot their hands at a lorry's ramps
// (UDIHaulHands: one click of the Work key at her tail lets them down or folds them up). It steps the deck
// with the trucks (UDITruckSubsystem): the weight of what she carries pressed on her before each of her
// small steps (IDITruckPulls), and after every truck and Recovery's winches have stepped, the ramps
// moved, a truck at the foot taken by the rails when her winch winds in with its hook on her tow point,
// a carried one moved up or down them and placed on them (IDITruckAfterTick). A carried truck and her
// lorry are no posts to each other.
//
// Her winch is her own recovery winch (her fairlead behind the cab, at the headboard), worked as any
// winch is: the hook taken to the dead truck's front tow point, the lever wound in.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Haul/Deck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "DIHaulSubsystem.generated.h"

class ADITruck;
class UDITruckRamps;

UCLASS()
class UDIHaulSubsystem : public UTickableWorldSubsystem, public IDITruckPulls, public IDITruckAfterTick
{
	GENERATED_BODY()

public:
	static UDIHaulSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- every machine ----
	// A kind's deck numbers as her tuning has them (loaded on first asking); null if she has no deck.
	const DeadIronSim::HaulSpec* KindHaul(FName Kind);
	// A truck's own: her kind's, or hers with hauling kits on (UDIVehicleUpgradeSubsystem::HaulOf).
	const DeadIronSim::HaulSpec* HaulFor(const ADITruck* Truck);

	// ---- host ----
	// Her ramps let down or folded up (by hand at her tail): "" when done, else why not.
	FString HostToggleRamps(ADITruck* Lorry);
	// The lorry a truck is carried on (null: none), and whether she is home at the headboard.
	ADITruck* CarriedOn(const ADITruck* Truck) const;
	bool IsHome(const ADITruck* Truck) const;
	// Her ramps now (0 folded up .. 1 down), -1 if she has none.
	double RampsOpen(const ADITruck* Lorry) const;
	// Why Lorry's rails aren't taking the truck her winch's hook is on (the haul test's log).
	FString WhyNotTaken(ADITruck* Lorry);
	// Ratchet straps over a carried truck's wheels to her deck's lashing rings (a car transporter's bed):
	// "" when done, else why not. Wheel is her wheel's index in her spec.
	FString HostStrap(ADITruck* Truck, int32 Wheel, bool bOn);
	// Straps on a carried truck's wheels and how many hold her down; false if she isn't carried.
	bool StrapsOn(const ADITruck* Truck, int32& Done, int32& Need) const;
	bool IsStrapped(const ADITruck* Truck, int32 Wheel) const;
	// Held down on her deck (home and lashed, or strapped down) so she rides whatever the lean.
	bool IsLashed(const ADITruck* Truck) const;
	// What the deck did since the last call (the test reads it).
	std::vector<DeadIronSim::DeckEvent> TakeEvents();

	// IDITruckPulls, IDITruckAfterTick (host).
	virtual void AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out) override;
	virtual void PrepareStep() override;
	virtual void AfterTick(double TickDt) override;
	virtual bool Apart(const ADITruck* A, const ADITruck* B) const override;

private:
	struct FHaulTruck
	{
		DeadIronSim::DeckState Deck;
		DeadIronSim::CarriedState C;
	};
	TMap<TWeakObjectPtr<ADITruck>, TUniquePtr<FHaulTruck>> States;
	// The decks' view of every truck (rebuilt once a tick, or when the hands need it).
	std::vector<DeadIronSim::DeckMember> Members;
	TArray<ADITruck*> MemberTrucks;
	// Trucks held kinematic on a deck (ADITruck::HoldOnDeck), to give back to Chaos once let go.
	TArray<TWeakObjectPtr<ADITruck>> OnDecks;
	int64 MembersTick = -1;
	// (Game thread, PrepareStep) a copy of Members and the lorries with ramps by their index in it, for
	// AddPulls on the physics thread: the game thread may rebuild Members (HostToggleRamps) mid-step.
	std::vector<DeadIronSim::DeckMember> PhysMembers;
	TMap<const ADITruck*, int32> DeckLorries;
	void BuildMembers(bool bForce = false);
	const FHaulTruck* StateOf(const ADITruck* T) const;

	TMap<FName, TOptional<DeadIronSim::HaulSpec>> Kinds;
	std::vector<DeadIronSim::DeckEvent> Events; // (std: a DeckEvent holds a std::string)
	bool bHooked = false;

	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	void FitOut(AActor* A);
	// Her ramps' replicated look brought up to what the deck has.
	void ShowRamps(ADITruck* T, const DeadIronSim::DeckMember& M);
	void Tell(ADITruck* Lorry, const FString& Line);
};
