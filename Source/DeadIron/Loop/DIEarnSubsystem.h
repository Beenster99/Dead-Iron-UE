// CLOSING THE GAME LOOP, stage L1 (Docs/Loop.md "Stage L1"): restored trucks earn their keep, in the world.
//
//   - The team's fleet: every truck whose history says it is the team's (Loop/UDITruckLoop, replicated), with
//     what it can do and whether it is the yard's own restoration. Every machine reads it, so a friend's board
//     shows the same "needs a crane (1.5 t)" as the host's.
//   - Capability jobs: the host tells the contracts' book what the fleet can do (Book::SetCanDo: a card no
//     truck of the team's can do can't be taken, and says what is missing), and the job director what to
//     lean to (Director::SetFleetCan) and whether snow lies (snow jobs, winter cover).
//   - The own-restoration bonus: when a job's goals all hold, the team's truck near its truck (or its place)
//     is the one it was done with (Sim/Loop/Jobs.h CreditPick); the yard's own restoration pays the bonus.
//   - Standing work (Sim/Loop/Standing.h): arrangements offered on the board, agreed when a card is taken
//     (the truck that holds it picked), runs dealt through the job director as they come round, paid per run,
//     lapsing after missed runs, ended when the truck is sold or sent away (UDIShedSubsystem tells it).
//   - The sale's offer says what selling would lose: the standing work it holds, and the work on the board
//     only it can do (SaleWords).
//   - Saved: section "earn" (the arrangements).
//
// Checks: SimTest/Loop/earn_test.cpp (the rules); -DIEarnTest=host|guest (Tools/earn_test.ps1).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Loop/Jobs.h"
#include "Sim/Loop/Standing.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIEarnSubsystem.generated.h"

class ADITruck;

UCLASS()
class UDIEarnSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIEarnSubsystem* Get(const UObject* WorldContext);
	// Data/Loop/loop.json "bonus" and "standing", read once.
	static const DeadIronLoop::BonusTuning& BonusTune();
	static const DeadIronLoop::StandingTuning& StandingTune();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- Every machine ----
	// The team's trucks (Trucks: each one's actor, the same order).
	DeadIronLoop::Fleet Fleet(TArray<ADITruck*>* Trucks = nullptr) const;
	static DeadIronLoop::FleetTruck AsFleet(const ADITruck* T);
	// What is missing for a job's needs ("" when a truck of the team's can do them all).
	FString Missing(const TArray<FString>& Needs) const;
	bool FleetCan(const std::vector<std::string>& Needs) const;
	// Whether snow lies on the estate now.
	static bool SnowLies(const UObject* WorldContext);

	// ---- Host ----
	// The team's truck a job was done with, and the bonus if it is the yard's own restoration.
	DeadIronContracts::Credit HostCredit(const DeadIronContracts::Contract& C) const;
	// A run of standing work dealt by the director (For "standing:<id>"): its title, words and pay.
	void HostShapeRun(const FString& For, DeadIronContracts::Offer& O) const;
	// A truck of the team's is leaving (sold, sent away): the standing work it holds ends. Why: "you sold the Ranger".
	void HostTruckLeaving(const ADITruck* T, const FString& Why);
	// What selling T would lose, for the buyer's offer ("" for nothing): the standing work it holds, and the
	// work on the board now that no other truck of the team's could do.
	FString SaleWords(const ADITruck* T) const;
	// The arrangements (the tests read them).
	const DeadIronLoop::Standing& GetStanding() const { return Arrangements; }
	// The tests: an arrangement's card posted now whatever the clock (Kind ""), its contract's id (0: none).
	int32 HostOfferNow(const FString& Kind);

	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);

private:
	DeadIronLoop::Standing Arrangements;
	bool bTuned = false;
	float Every = 0.f;
	// Arrangement ids whose next run's deal is out but not yet posted (the director stands it first).
	void HostStep();
	void HostAgreements();
	void HostOffers();
	void HostRuns();
	uint32 Seed() const;
};
