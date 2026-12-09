// The trucks in a saved game (Docs/Menus.md "Saved games", section "trucks"). The person, 0.13.0 playtest:
// "continuing an existing game deletes my trucks": until this no truck was saved, so a lonely shed's yard
// came back empty.
//
// Saved: every truck the players own (ADITruck::OwnedTag: ordered at the shed, or the start's), by its actor
// name (the other sections, vehicle upgrades, leaks, diagnosis, key theirs by it), kind, variant, where it
// stands and which way, how it was found (its fixing's condition), its age, its sim's lasting state, its
// teardown, every part's finish and its fixing's caps and taps (Sim/Front/TruckSave), and what it's hitched to.
// Not saved: the jobs' and wrecks' trucks (their own systems stand them again), loose kit, and anything
// that moves step by step (where its wheels are spinning, its engine running: it comes back stopped).
//
// Loaded first of the sections (UDISaveGames::ApplyPending): each truck stood again under its own name,
// fitted out as the shed fits one out, and, once its fixing has dealt and its teardown started (a tick or
// two), its saved state put back over what was dealt. Owned trucks the level stood that the save hasn't got
// (a yard's start Ranger) are taken away: the save's yard is the yard.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DITruckSaves.generated.h"

class ADITruck;

UCLASS()
class UDITruckSaves : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDITruckSaves* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);
	// The trucks stood from a save whose state is still to go back on (the checks wait for 0).
	int32 Waiting() const { return Pending.Num(); }
	// How many trucks the last load stood and put back (the checks).
	int32 Restored() const { return RestoredCount; }

private:
	struct FSaved
	{
		FString Name, Kind, Variant, Condition, Tug;
		FVector At = FVector::ZeroVector;
		float Yaw = 0.f, Age = 0.5f;
		bool bOrdered = false;
		FString Sim, Fix, Teardown;
		TMap<FName, FString> Finishes;
	};
	struct FPending
	{
		TWeakObjectPtr<ADITruck> Truck;
		FSaved Saved;
		float Waited = 0.f;
	};
	TArray<FPending> Pending;
	TArray<TPair<FString, FString>> Hitches;   // (trailer, tug) by name, once both are back
	int32 RestoredCount = 0;
	bool Apply(FPending& P);
	void HitchUp();
};
