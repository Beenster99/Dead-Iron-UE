// Recce and job classes (Docs/Severity.md): Dead Iron's four classes of job (Sim/Severity) in the world.
//
// Every machine gives every truck (not a trailer) her UDISeverityComponent and every player their
// UDISeverityHands as they arrive, and keeps the classes' words (Data/Severity/severity.json) for the
// board. The host makes trucks jobs and keeps their classes:
//
//   - HostMakeJob: a truck in trouble becomes a job of a class (1..4, or 0 as she is), from a seed: a
//     fault of that class is dealt on top of how she was found, once the fixing has dealt that (her
//     first tick). The contract poster (CB call-ins, chance encounters, the director) calls it.
//   - HostReport: a scout's report (through UDISeverityHands::ServerReport, from the board's Reports
//     page): the class of job the team judges her. It stands once she has been moved 25 m.
//   - A good report (the class she was when found) is paid once, Data/Severity's `scouted` pounds, when
//     she has been put right or her contract is done (HostPayIfGood), through the contract purse.
//
// Nothing anywhere shows a truck's class: the board says what each REPORTED class needs brought out.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Severity/Severity.h"
#include "Subsystems/WorldSubsystem.h"
#include "DISeveritySubsystem.generated.h"

class ADITruck;
class APawn;

UCLASS()
class UDISeveritySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDISeveritySubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	const DeadIronSeverity::Tuning& Tuning() const { return Tu; }
	// A class's words (null for anything but 1..4).
	const DeadIronSeverity::ClassInfo* Class(int32 Cls) const { return DeadIronSeverity::ClassOf(Tu, Cls); }

	// ---- every machine ----
	// The trucks that are jobs now, in the order they were made jobs.
	TArray<ADITruck*> Jobs() const;

	// ---- host ----
	// Makes her a job of class Cls (0: as she is) from Seed, called Name on the board. False if she
	// can't be (a trailer, a kind the fixing doesn't know). Dealt at once if she is ready, else on her
	// first tick.
	bool HostMakeJob(ADITruck* Truck, int32 Cls, double Seed, const FString& Name);
	// The class of job she is now (0: nothing wrong, or not a job). For the host's checks and the tests.
	int32 HostClassNow(ADITruck* Truck) const;
	// The class she was when found (0: not a job).
	int32 HostClassFound(ADITruck* Truck) const;
	// A scout's report on her (0 takes it back). False and Why if not taken.
	bool HostReport(ADITruck* Truck, int32 Cls, APawn* By, FString* Why = nullptr);
	// Whether the report on her is right.
	bool HostGoodReport(ADITruck* Truck) const;
	// Pays a good report, once (the contract system calls this when her contract is done). True if paid now.
	bool HostPayIfGood(ADITruck* Truck);
	// She is no longer a job (towed home, gone).
	void HostForget(ADITruck* Truck);

	// Anything a page shows changed (every machine: polled from the replicated components).
	int32 Revision() const { return Rev; }

	// The save's "severity" section (Game/DISaveGames): the jobs, where and what they were found, the
	// reports. Loaded back onto the trucks by name, or the one nearest where each was found.
	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);

private:
	DeadIronSeverity::Tuning Tu;
	DeadIronSeverity::Reports Book;
	struct FPending
	{
		TWeakObjectPtr<ADITruck> Truck;
		int32 Cls = 0;
		double Seed = 0;
		FString Name;
	};
	TArray<FPending> Pending;
	TArray<TWeakObjectPtr<ADITruck>> Order;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	float PayClock = 0.f;
	int32 Rev = 0;
	uint32 Seen = 0;
	void FitOut(AActor* A);
	bool Deal(const FPending& P);
	bool SubjectOf(ADITruck* Truck, DeadIronSeverity::Subject& Out) const;
	static std::string KeyOf(const ADITruck* Truck);
};
