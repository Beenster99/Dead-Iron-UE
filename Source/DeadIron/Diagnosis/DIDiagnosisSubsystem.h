// The fault-finding board in the game (Docs/Diagnosis.md "The fault-finding board"): one whiteboard on the
// shed's west wall (the prop tagged DIDiagnosisBoard, Data/Shed/layout.json) with a drop-down at its top
// for the bay it points at (bays 1-4, west to east; 3 is the truck bay over the pit), a job card kept for
// every truck, and the clipboard on its hook that takes a truck's card out into the field.
//
//  - The charts (Data/Diagnosis/*.json) and a card's logic are plain C++ (Sim/Diagnosis: Chart, Board),
//    the same the solver test works (SimTest/Diagnosis).
//  - Host: holds the board (Sim/Diagnosis/Board), changes it only by commands from players' hands
//    (Diagnosis/DIDiagnosisHands: the panel's buttons) and from the tests done on a truck (HostTestAnswer,
//    D2), saves it (save section "diagnosis") and sends it to everyone as text (ADIDiagnosisState).
//  - Every machine: reads the board from that text, writes the card for the bay's truck on the whiteboard
//    (ADIDiagnosisBoardView), gives every player hands for it, and hangs the clipboard on its hook.
// The board never reads a truck's hidden faults: only what players and their tests say.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Diagnosis/Board.h"
#include "Sim/Diagnosis/Chart.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIDiagnosisSubsystem.generated.h"

class ADIDiagnosisState;
class ADITruck;
class APawn;

UCLASS()
class UDIDiagnosisSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIDiagnosisSubsystem* Get(const UObject* WorldContext);
	// The charts, read once from Data/Diagnosis.
	static const DeadIronDiagnosis::Charts& Charts();
	// The board's prop's tag, and the clipboard's kit kind.
	static const FName BoardTag;
	static const FName ClipboardKind;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- every machine ----
	// The boards in the level (one in the shed; looked for again now and then while there are none).
	const TArray<TWeakObjectPtr<AActor>>& Boards();
	// The board as the host last sent it, and a count that moves whenever it changes.
	const DeadIronDiagnosis::Board& Board() const { return Shown; }
	uint32 Revision() const { return ShownRevision; }
	// A bay's middle on the floor and the way along it (bays 1-4); false if the level has no truck bay.
	bool BayCentre(int32 Bay, FVector& At, FVector& Along) const;
	// The truck standing in a bay (her middle in its painted lines), or null.
	ADITruck* TruckInBay(int32 Bay) const;
	// The bay a truck stands in (1-4), or 0.
	int32 BayOf(const ADITruck* Truck) const;
	// The name a truck's card is kept under, and the truck by it (null if she isn't in the world).
	FString KeyOf(const ADITruck* Truck) const;
	ADITruck* TruckOf(const FString& Key) const;
	// What the charts need to know of a truck: her kind, her tuning, her vehicle upgrades.
	static DeadIronDiagnosis::Vehicle VehicleOf(const ADITruck* Truck);
	// Her name to show ("the Ranger").
	static FString TitleOf(const ADITruck* Truck);
	// A truck's card (null if she has none yet).
	const DeadIronDiagnosis::BoardCard* CardOf(const ADITruck* Truck) const;
	// The nearest truck within Cm of a place (the clipboard's truck in the field), or null.
	ADITruck* TruckNear(const FVector& At, float Cm) const;

	// ---- host ----
	// One command from a player (Sim/Diagnosis/Board.h Apply). Who: their name, written on what they
	// answer. False (and why) if it was refused; nothing changes then.
	bool HostApply(const FString& Line, const FString& Who, FString* Why = nullptr);
	// A test done on a truck (D2: the meter on her batteries, the dipstick...): its answer written on her
	// card by the test itself, if she has a card open and the check is on it. Whether it was written.
	bool HostTestAnswer(const ADITruck* Truck, const FString& CheckId, const FString& AnswerId, const FString& Who);
	FString HostSaveText() const;
	void HostLoad(const FString& Text);
	// Host: the clipboard (null if it isn't in the world yet).
	AActor* Clipboard() const { return ClipboardActor.Get(); }

private:
	bool IsHost() const;
	void FindState();
	void HostPublish();
	void HostHangClipboard();
	void ReadShown();

	UPROPERTY() TObjectPtr<ADIDiagnosisState> State;
	DeadIronDiagnosis::Board Hosted;    // (host)
	DeadIronDiagnosis::Board Shown;     // (every machine: as last sent)
	uint32 ShownRevision = 0, ReadRevision = ~0u;
	bool bDirty = true;
	TArray<TWeakObjectPtr<AActor>> BoardList;
	double BoardsLookedAt = -1.0;
	TWeakObjectPtr<AActor> ClipboardActor;
	TArray<TWeakObjectPtr<AActor>> Arrived;   // (host) characters to give hands to
	FDelegateHandle SpawnedHandle;
	float SinceTrucks = 0.f, SinceViews = 0.f;
};
