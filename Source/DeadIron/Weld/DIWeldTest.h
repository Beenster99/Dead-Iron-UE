// The welder's hands-off check (Docs/Weld.md), for Tools/weld/weld_test.ps1 on the PC: the game alone on a map
// with a shed, -DIWeldTest. Each step logs "DI TEST PASS weld:<step>" or "DI TEST FAILED weld:<step>: why"; it
// ends "DI TEST PASS weld" and quits.
//
//   welder     the welder, small generator and field generator upgrades granted: a welder stands with the cart,
//              its plug coiled, its torch hung on it; the cart carried (picked up and put down, the gear's way)
//              to beside a ranger
//   door       her left door rusted through (Holes 0.9) and blasted back to bare metal: its open spots found
//   small      the small generator carried over, filled with petrol and engine oil and started; the welder's plug taken and
//              put into it: power. The torch taken; a run of weld tried: the arc trips the small generator, the
//              welder has no power, and no run is laid
//   stick      a steel plate bought (in hand) and stuck over the door's biggest hole: on the door, cut to it (no
//              more steel than a 30 cm plate), out of the hands; primer won't go on until it's welded
//   field      the welder's plug moved to the field generator, filled and started: power, and it holds the arc
//   weld       the plate welded all round, run by run: the hole it was cut for closed
//   sound      plate after plate over the holes left, each welded, until the door is sound (Holes 0), in no more
//              than its most plates; primer will go on now
//   drawn      the plates are drawn on the door, one box each, and their welds
//   lead       walked 10 m off with the torch: its lead won't reach, it hangs back on the welder
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWeldTest.generated.h"

class ADICharacter;
class ADITruck;
class ADIWelder;
class UDIWeldHands;
class UDITeardownComponent;

UCLASS(NotPlaceable, Transient)
class ADIWeldTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWeldTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	// (A door whose last holes no look from outside meets is opened, and the plates go on with it open.)
	bool bDoorOpening = false;
	double DoorWaitUntil = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<ADIWelder> Welder;
	TWeakObjectPtr<AActor> Small, Field;
	int32 Stuck = 0;
	int32 HandRuns = 0;       // (runs the last WeldAll laid by hand: the rest ran in at 90%)
	bool bHeardDue = false;   // (the arc's sound is listened for at the next step's start)

	ADICharacter* Player() const;
	UDIWeldHands* Hands() const;
	UDITeardownComponent* Teardown() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void StandPlayer(const FVector& At, float Yaw);
	// The player's hands emptied, as key 1 would: the torch hung back, a plug let go, a tool put away.
	void EmptyHands();
	// Carry a piece of shed equipment to beside At (the gear's take and put-down). False and why if not.
	bool CarryTo(AActor* A, const FVector& At, FString& Why);
	// A generator filled and started (false and why if it won't).
	bool FillAndStart(AActor* Gen, FString& Why);
	// The welder's plug taken and put into Gen. False and why if not.
	bool PlugInto(AActor* Gen, FString& Why);
	// The door's biggest hole not under a plate: a world point on it and its face's way out. False if none.
	bool BiggestHole(FVector& At, FVector& Out) const;
	// Places to stick a plate from, biggest hole first: a few spots of each hole still open, on her outside.
	TArray<TPair<FVector, FVector>> HoleSpots() const;
	// A plate in hand stuck from the first of those it will go on from (tried from two distances). False and why if none.
	bool StickNext(FString& Why);
	// The welder's cart carried to plate Ix if its first run is past the torch's lead from where the cart stands
	// (a later plate can be round the door from it). False, with Why, if it can't be brought in reach.
	bool CartInReach(int32 Ix, FString& Why);
	// Every run of plate Ix welded through the hands (as held left mouse sends them). False and why if not.
	bool WeldAll(int32 Ix, FString& Why);
};
