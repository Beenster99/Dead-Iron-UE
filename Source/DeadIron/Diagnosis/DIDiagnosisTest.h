// The fault-finding board's hands-off co-op check (Docs/Diagnosis.md "The fault-finding board", stage D1),
// for Tools/diagnosis/diagnosis_test.ps1 on the PC: one copy hosts the estate (-DIDiagnosisTest=host), a
// second joins it (-DIDiagnosisTest=guest), and the two work a flat-battery card on the Ranger in the truck
// bay together, each answering a question in turn through their own hands (the panel's commands). Each step
// logs "DI TEST PASS diag:<step>" or "DI TEST FAILED diag:<step>: why"; each copy quits when it's done.
//
// Host:
//   board          the whiteboard hangs in the shed with its writing up, the charts read, the clipboard on its hook
//   truck          a Ranger stands in bay 2 (the one the yard starts with, or one ordered at the board)
//   joined         a second player is in the game; both are stood at the board
//   panel          the board's panel opens and closes on the host's screen
//   card           the drop-down points at bay 2 and the card is "flat batteries"
//   host-answered  the host answered a question the board asked
//   found          the card found the flat batteries, with answers from both players, and the board says so
//   casebook       "fixed it, try her again": the casebook has the card, the card is cleared for another round
//   saved          the board's save gives the same board back
//   field          with the clipboard in hand by the Ranger (away from the board), her card is worked from it
//   clipboard-back put down by its hook, the clipboard hangs itself back on it
//   tests-wrote    (D2) her batteries really flat, a new card: the meter on her terminals, a hand on her
//                  starter and a crank of her write every answer on it, nothing typed
//   found-by-tests and the card finds the flat batteries from them
//   diagnosed      (D6) a "find what's wrong" contract's goal holds for her (custom:diagnosed)
//   host-done
// Guest:
//   have-board     the board's text has arrived and the writing is on the guest's whiteboard
//   guest-answered the guest answered a question the board asked
//   guest-sees-found the guest's board found the flat batteries too, both players' names on it, its panel opens
//   guest-done
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDiagnosisTest.generated.h"

class ADICharacter;
class ADITruck;
class UDIDiagnosisHands;

UCLASS(NotPlaceable, Transient)
class ADIDiagnosisTest : public AActor
{
	GENERATED_BODY()

public:
	ADIDiagnosisTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	FString Role;
	int32 Step = 0;
	double Age = 0.0, StepAge = 0.0;
	double FoundAt = -1.0;   // when the host first saw the card found (the board's writing then has 2 s to catch up)
	bool bDone = false, bAll = true, bOrdered = false, bGuestAnswered = false;
	int32 AnsweredAt = -1;   // the number of answers on the card when this copy last answered
	TWeakObjectPtr<ADITruck> Truck;

	ADICharacter* Me() const;
	UDIDiagnosisHands* Hands() const;
	ADICharacter* Other() const;
	void HostTick();
	void GuestTick();
	// Answers the card's question if it's this copy's turn (the host on even counts, the guest on odd).
	bool AnswerIfMine(bool bEven);
	void StandAtBoard(ADICharacter* C, float Across);
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
};
