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
#include "Diagnosis/DIFlowSheet.h"
#include "Sim/Diagnosis/Board.h"
#include "Sim/Diagnosis/Chart.h"
#include "Sim/Diagnosis/Recorder.h"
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
	// Her card as the board draws it: the flow chart, the words round it, her manual's page for the fault
	// found. bBoard: the whiteboard's (its bay in the header), else the clipboard's.
	FDIFlowSheet SheetOf(const ADITruck* Truck, bool bBoard) const;
	// The page for a fault in her workshop manual (Data/Manuals/<kind>/pages.json "faults", Docs/Manuals.md);
	// Page -1 when her book isn't on the shelf or hasn't it.
	static DeadIronDiagnosis::ManualRef ManualPage(const ADITruck* Truck, const std::string& Fault);
	// The nearest truck within Cm of a place (the clipboard's truck in the field), or null.
	ADITruck* TruckNear(const FVector& At, float Cm) const;

	// ---- host ----
	// One command from a player (Sim/Diagnosis/Board.h Apply). Who: their name, written on what they
	// answer. False (and why) if it was refused; nothing changes then.
	bool HostApply(const FString& Line, const FString& Who, FString* Why = nullptr);
	// A test done on a truck (D2: the meter on her batteries, the dipstick...): its answer written on her
	// card by the test itself, if she has a card open and the check is on it. Whether it was written.
	bool HostTestAnswer(const ADITruck* Truck, const FString& CheckId, const FString& AnswerId, const FString& Who);
	// D2, tests fill themselves in (Sim/Diagnosis/Recorder): a look or a measurement a player made at a place
	// on a truck ("terminals" with the meter, "bowl", "starter", "tank" with her cap off, "tyre<n>" with the
	// pump), read from her as she is at that moment and written on her card under their name. The tyres
	// answer once every wheel of hers has had the gauge on it.
	void HostLookedAt(ADITruck* Truck, const FString& Place, const FString& Who);
	// Host: the spark her spark tester shows (Sim/Diagnosis/Observe.h SparkSeen): -1 no petrol engine, 0 none, 1 weak, 2 strong.
	int32 HostSparkSeen(ADITruck* Truck);
	// A stroke of her primer with the bleed screw open: what came out (DeadIronFix::EBleed).
	void HostBled(ADITruck* Truck, uint8 Bleed, const FString& Who);
	// A part out of her (Workshop: her spark and glow plugs show what's wrong with them in the hand).
	void HostPartOut(ADITruck* Truck, const FString& Slot, bool bFouled, bool bBurnt, const FString& Who);
	// A part of her engine out in your hand (D3, Docs/EngineFaults.md "The tests"): its faults, by name, travel
	// with it and show (the air filter's element, the gauze, the carburettor stripped, a lead, an injector...).
	void HostEnginePartOut(ADITruck* Truck, const FString& Slot, const TMap<FString, float>& Faults, const FString& Who);
	// D6, the "find what's wrong" contracts (Data/Director "diagnose", goal custom:diagnosed): her card has
	// found a fault, and it's one she really has (the contract's check; the board itself never reads her faults).
	static const TCHAR* DiagnosedKey() { return TEXT("diagnosed"); }
	bool HostDiagnosed(const ADITruck* Truck) const;
	// A player's meter on her terminals now: while she cranks, the meter shows how far the volts fall.
	void HostMeterOn(ADITruck* Truck);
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
	void HostWatchCranks(float Dt);
	void HostWrite(ADITruck* Truck, const std::vector<DeadIronDiagnosis::Recorded>& R, const FString& Who);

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
	// (host) Per truck: her starter watched, when a meter was last on her terminals; her plugs as they come
	// out; the wheels the gauge has been on.
	struct FTruckTests
	{
		DeadIronDiagnosis::CrankWatch Crank;
		DeadIronDiagnosis::PlugWatch Plugs;
		DeadIronDiagnosis::EnginePartWatch EngineParts;
		DeadIronDiagnosis::DriveWatch Drive;
		double MeterAt = -100.0;
		TSet<int32> Tyres;
	};
	TMap<TWeakObjectPtr<ADITruck>, FTruckTests> Tests;
};
