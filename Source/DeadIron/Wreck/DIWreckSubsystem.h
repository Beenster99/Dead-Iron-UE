// Rumoured wrecks that are hard to find, and surveying them (Docs/Wreck.md; the plain rules in Sim/Wreck).
//
// The director (Director/DIDirectorSubsystem) deals a rumoured wreck over the CB with a lie (Data/Director
// director.json rumouredWreck "lies") and stands it; HostMake then does the lie to it here, on the host:
//   - every wreck is old (its teardown's Age) before it starts;
//   - a barn: FredDibnah's open-fronted lean-to stood over it, its front to the track, the walls solid to the
//     trucks (an obstacle source on the estate's ground) and to people (the mesh's collision);
//   - once its teardown has started: parts stripped (in sections: some put down round about, some gone; a
//     fire: the glass, rubber and canvas gone), every part's finish burnt, silted or buried, its wheels sunk.
// How near someone must come to find it is the lie's FoundWithin (the director's "found" goal).
//
// Surveying: with the clipboard in hand, a left click on one of a truck's parts (Wreck/DISurveyHands) asks
// HostSurvey, which grades it (Sim/Wreck/Survey.h), keeps it and says the part's grade and worth, and the
// whole wreck's range so far. The contract's "surveyed" goal (custom:surveyed) is met once enough of it is
// surveyed. The surveys of the director's trucks are kept in the save (section "wreck"), by their deal.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "CoreMinimal.h"
#include "Sim/Wreck/Survey.h"
#include "Sim/Wreck/Wreck.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWreckSubsystem.generated.h"

class ADITruck;
class APawn;
class AActor;

UCLASS()
class UDIWreckSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWreckSubsystem* Get(const UObject* WorldContext);
	// (Out of line: FWalls is only declared here.)
	virtual ~UDIWreckSubsystem() override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	const DeadIronWreck::Tuning& Tuning() const { return Tu; }
	const DeadIronSurvey::Tuning& SurveyTuning() const { return St; }
	// How near (m) someone must come to find a wreck that lies so.
	double FoundWithin(const FString& Lie) const;
	static const FName SurveyedKey;   // the contracts' custom goal: "surveyed"

	// ---- host ----
	// A wreck just stood for deal Deal (its contract tag "dir-<Deal>"), lying so, from Seed. OutX, OutZ: the way to
	// the track from it (sim m, a unit vector). Before her teardown starts (her age is set now).
	void HostMake(ADITruck* Truck, int32 Deal, const FString& Lie, uint32 Seed, double OutX, double OutZ);
	// Whether the lie has been done to her yet (her teardown had to start first).
	bool HostIsDone(const ADITruck* Truck) const;
	// The barn stood over deal Deal's wreck (null: none).
	AActor* BarnOf(int32 Deal) const;
	// A deal's wreck is over and gone: its barn and walls stay (it's a building), its survey is forgotten.
	void HostForget(int32 Deal);

	// Surveys one of her parts for By (who must hold the clipboard and be by her). Said: what the surveyor
	// writes down (the part, and the whole wreck so far). False if it can't be surveyed (Said: why).
	// (bHandsOff: the hands-off check's, without a clipboard or walking up to each part.)
	bool HostSurvey(APawn* By, ADITruck* Truck, FName Part, FString& Said, bool bHandsOff = false);
	// Her parts the survey counts (the hands-off check walks them).
	TArray<FName> HostSurveyParts(ADITruck* Truck) const;
	// The survey of her so far, as the plain rules sum it (every machine asks the host's; empty on clients).
	DeadIronSurvey::Summary HostSummary(ADITruck* Truck) const;
	// A short line for the CB's job list ("" while nothing is surveyed).
	FString HostShortLine(ADITruck* Truck) const;
	// Whether enough of her is surveyed for the contract (Survey::Tuning EnoughShare).
	bool HostSurveyed(const ADITruck* Truck) const;
	// The part's grade, if surveyed (for the hands' prompt on the host's own player, and the tests).
	bool HostGradeOf(const ADITruck* Truck, FName Part, DeadIronSurvey::Grade& Out) const;
	// Whether a part of hers is one the survey counts (heavy enough, on her).
	bool Counts(const ADITruck* Truck, FName Part) const;

private:
	DeadIronWreck::Tuning Tu;
	DeadIronSurvey::Tuning St;

	struct FMade
	{
		TWeakObjectPtr<ADITruck> Truck;
		int32 Deal = 0;
		DeadIronWreck::Lie Lie = DeadIronWreck::Lie::None;
		uint32 Seed = 0;
		bool bDone = false;
		int32 Off = 0;   // parts stripped off it
	};
	TArray<FMade> Made;
	void HostApply(FMade& M);

	// Barns: their actors, and the walls the trucks hit (an obstacle source on the estate's ground).
	struct FBarn
	{
		int32 Deal = 0;
		TWeakObjectPtr<AActor> Actor;
		std::vector<DeadIronWreck::Circle> Walls;
	};
	TArray<FBarn> Barns;
	class FWalls;
	TUniquePtr<FWalls> Walls;
	bool bWallsHooked = false;
	void HookWalls();

	// Surveys, by key (the deal's tag "dir-<n>", or the truck's own name).
	std::map<std::string, std::map<std::string, DeadIronSurvey::Grade>> Surveys;
	std::string KeyOf(const ADITruck* Truck) const;
	void LooksOf(ADITruck* Truck, std::vector<DeadIronSurvey::PartLook>& Out) const;
	bool LookOf(ADITruck* Truck, FName Part, DeadIronSurvey::PartLook& Out) const;
	int32 OffOf(const ADITruck* Truck) const;

	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	void FitOut(AActor* A);
	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);
};
