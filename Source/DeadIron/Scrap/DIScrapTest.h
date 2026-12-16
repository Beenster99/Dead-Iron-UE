// The scrap skip's hands-off check (Docs/Scrap.md), for Tools/scrap/scrap_test.ps1 on the PC: the game alone on a map
// with a shed, -DIScrapTest. The player's own keys are pressed (simulated), as a person would. Each step logs
// "DI TEST PASS scrap:<step>" or "DI TEST FAILED scrap:<step>: why"; it ends "DI TEST PASS scrap" and quits.
//
//   skip      the skip stands on its spot from the start (no upgrade bought), on the ground, level, drawn with its model,
//             empty, and every player has their scrap hands
//   lying     a heavy part (too heavy to lift) lying 4 m off the skip, looked at: the prompt offers to scrap it with its
//             price; one right click doesn't scrap it (it asks), a second does
//   landed    it lands inside the skip's walls and settles there as a real body (simulating, then at rest, not through
//             the floor), and the skip counts its weight and pence
//   carried   a light part picked up with one left click; right click twice: out of the hands and into the skip, on
//             top of the first or beside it
//   takeout   a part in the skip taken out again: it lies on the ground beside the skip, not counted
//   refuse    a part heavier than the skip takes (its most kg) is refused, and stays where it was
//   call      the skip looked at from beside it: one left click lists it, the second calls Mr Hughes: it takes no
//             more scrap
//   lorry     his lorry comes into the yard, backs up to the skip (no stop: the player stood out of its way), hooks
//             the skip (its parts locked, can't be picked up), lifts it onto its bed and drives off
//   paid      at Mr Hughes's yard the purse goes up by what the skip's weight fetched, in pounds, with the odd pence
//             on his slate, and the parts are gone
//   back      the lorry brings it back (the yard's time off skipped), sets it down on its spot, empty, and leaves:
//             it takes scrap again
#pragma once

#include "CoreMinimal.h"
#include "Game/DIKeys.h"
#include "GameFramework/Actor.h"
#include "DIScrapTest.generated.h"

class ADICharacter;
class ADILoosePart;
class ADIScrapSkip;
class UDIScrapHands;
class UDIWorkshopHands;

UCLASS(NotPlaceable, Transient)
class ADIScrapTest : public AActor
{
	GENERATED_BODY()

public:
	ADIScrapTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	int32 Sub = 0;
	TWeakObjectPtr<ADIScrapSkip> Skip;
	TWeakObjectPtr<ADILoosePart> Heavy, Light, TooBig;
	TArray<TWeakObjectPtr<ADILoosePart>> Sent;
	FVector TooBigAt = FVector::ZeroVector;
	FVector HomeAt = FVector::ZeroVector;
	int32 PurseAtCall = 0, PenceAtCall = 0, OwedAtCall = 0, PaidAtCall = 0;
	bool bSawLorry = false, bSawBack = false, bSawHung = false, bSawBed = false, bSawLocked = false;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	ADICharacter* Player() const;
	UDIWorkshopHands* Hands() const;
	UDIScrapHands* ScrapHands() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	// A loose part of a Ranger's (its mesh), weighing Kg, lying on the ground at At.
	ADILoosePart* SpawnPart(FName Part, float Kg, const FVector& At, FString& Why);
	// Stood Dist from A's middle (on open ground), looking at it.
	bool LookAt(const AActor* A, float Dist);
	// Stood at a point in the skip's frame (cm), looking at a point in it.
	void StandInSkipFrame(const FVector& At, const FVector& LookAtPt);
	FVector SkipPoint(double X, double Y, double Z) const;
	int32 Purse() const;
};
