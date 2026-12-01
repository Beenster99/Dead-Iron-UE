// What the host sends of the fault-finding board (Docs/Diagnosis.md "The fault-finding board"): the whole
// board as its text (Sim/Diagnosis/Board.h Save: the bay the drop-down points at, guided or whole chart,
// every truck's card with who answered what, the casebook). One per game, spawned by UDIDiagnosisSubsystem
// on the host, always relevant; every machine reads its board from it, so everyone sees the same card.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDiagnosisState.generated.h"

class ADITruck;

// A truck and the name her card is kept under (the host's name for her: a guest's copy of her has its own).
USTRUCT()
struct FDIDiagnosisTruckNet
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() FString Key;

	bool operator==(const FDIDiagnosisTruckNet& O) const { return Truck == O.Truck && Key == O.Key; }
};

UCLASS(NotPlaceable)
class ADIDiagnosisState : public AActor
{
	GENERATED_BODY()

public:
	ADIDiagnosisState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Text) FString Text;
	UPROPERTY(Replicated) TArray<FDIDiagnosisTruckNet> Trucks;

	// Counts each new board (on the host as it writes one, on a guest as it arrives): the panel and the
	// writing on the whiteboard redraw when it moves.
	uint32 Revision = 0;

	UFUNCTION()
	void OnRep_Text() { ++Revision; }
};
