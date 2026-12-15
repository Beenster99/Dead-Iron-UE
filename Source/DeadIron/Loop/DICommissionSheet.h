// CLOSING THE GAME LOOP, stage L2 (Docs/Loop.md "Stage L2"): a commission's job sheet, on the truck it is for.
//
// The plan: "The commission's brief hangs with the truck in the bay as a tick list that fills in as you work, so
// you always know what is left." The host (Loop/UDICommissionSubsystem) puts one on the team's truck that comes
// closest to a taken commission's brief and writes its lines (Sim/Loop/Commission Sheet: a tick or not for
// each must-have and extra, and what is still wrong). It replicates, so a friend reads the same sheet.
//
// Every machine draws it as a sheet of paper (the shed's own note_sheet model) lying on the dash on the
// passenger's side, its writing facing the cab, readable from the seat and through the windscreen. Its place is
// worked out from the kind's cab seat (Sim/Vehicle/Cab.h: the passenger's eye), so it goes in every cab.
//
// When the truck is at the customer's place and meets every must-have, the sheet says so (bReady) and a left
// click on the truck hands it over (Loop/UDICommissionHands).
#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "DICommissionSheet.generated.h"

class ADITruck;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS(ClassGroup = (DeadIron))
class UDICommissionSheet : public UActorComponent
{
	GENERATED_BODY()

public:
	UDICommissionSheet();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// A truck's (or null).
	static UDICommissionSheet* Of(const AActor* Truck);

	// Every machine.
	const FString& Title() const { return SheetTitle; }
	const FString& Lines() const { return SheetLines; }
	int32 Contract() const { return ContractId; }
	// At the customer's place with every must-have met: a click hands it over for Price.
	bool Ready() const { return bReady; }
	const FString& ReadyTo() const { return Customer; }
	int32 Price() const { return ReadyPrice; }
	// Whether the drawn sheet is up (the tests).
	bool IsDrawn() const;

	// Host.
	void HostSet(int32 InContract, const FString& InTitle, const FString& InLines);
	void HostReady(bool bOn, const FString& To = FString(), int32 InPrice = 0);
	// Host: the sheet taken off (its commission over, or another truck is closer to the brief).
	void HostClear();

private:
	UPROPERTY(ReplicatedUsing = OnRep_Sheet)
	int32 ContractId = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Sheet)
	FString SheetTitle;
	UPROPERTY(ReplicatedUsing = OnRep_Sheet)
	FString SheetLines;
	UPROPERTY(Replicated)
	bool bReady = false;
	UPROPERTY(Replicated)
	FString Customer;
	UPROPERTY(Replicated)
	int32 ReadyPrice = 0;
	UFUNCTION()
	void OnRep_Sheet();

	// Drawn on every machine.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Paper;
	UPROPERTY(Transient)
	TObjectPtr<UTextRenderComponent> Writing;
	bool bTriedMake = false;
	void Draw();
	void Make();
	// Where the sheet lies on her (her actor's frame): on the dash before the passenger's seat, tilted up to them.
	bool Spot(FTransform& Out) const;
};
